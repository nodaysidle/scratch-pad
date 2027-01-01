#include "notestore.h"

#include <QDir>
#include <QSettings>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStringDecoder>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr qint64 kMaxFileBytes = NoteStore::MaxBytes;

NoteStore::Revision revision(const struct stat &st) {
    return {st.st_dev, st.st_ino, st.st_ctim.tv_sec, st.st_ctim.tv_nsec, st.st_size};
}

NoteStore::Revision revisionAt(int dir, const QByteArray &name) {
    struct stat st {};
    if (::fstatat(dir, name.constData(), &st, AT_SYMLINK_NOFOLLOW) == 0)
        return revision(st);
    return {};
}

NoteStore::SaveResult changedOnDisk() {
    return {false, {}, {}, NoteStore::tr("File changed on disk"), {}, true};
}

NoteStore::SaveResult tooLarge() {
    return {false, {}, {}, NoteStore::tr("Over 10 MiB. Shorten the note or save a separate copy.")};
}

constexpr int kPreviewReadBytes = 2048;
constexpr int kMaxStemLength = 80;
constexpr int kMaxCollisionSuffix = 100000;
constexpr int kMaxSnippetChars = 120;

struct FdGuard {
    int fd = -1;
    explicit FdGuard(int f = -1) : fd(f) {}
    ~FdGuard() { reset(); }
    FdGuard(const FdGuard &) = delete;
    FdGuard &operator=(const FdGuard &) = delete;
    int release() {
        int old = fd;
        fd = -1;
        return old;
    }
    void reset(int newFd = -1) {
        if (fd >= 0) {
            ::close(fd);
        }
        fd = newFd;
    }
};

struct DirGuard {
    DIR *dir = nullptr;
    explicit DirGuard(DIR *d = nullptr) : dir(d) {}
    ~DirGuard() {
        if (dir) {
            ::closedir(dir);
        }
    }
    DirGuard(const DirGuard &) = delete;
    DirGuard &operator=(const DirGuard &) = delete;
};

QString errnoString(int err) {
    return QString::fromLocal8Bit(std::strerror(err));
}

QString normalizeLineEndings(QString text) {
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return text;
}

QString expandUserDir(const QString &raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed == QStringLiteral("~")) {
        return QDir::homePath();
    }
    if (trimmed.startsWith(QStringLiteral("~/"))) {
        return QDir::homePath() + trimmed.mid(1);
    }
    return trimmed;
}

QString resolveScratchDir(const QString &explicitDir) {
    if (!explicitDir.trimmed().isEmpty()) {
        return QDir::cleanPath(expandUserDir(explicitDir));
    }
    const QString envDir = qEnvironmentVariable("SCRATCHPAD_DIR");
    if (!envDir.trimmed().isEmpty()) {
        return QDir::cleanPath(expandUserDir(envDir));
    }
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "scratch-pad", "settings");
    return settings.value("notes/directory", NoteStore::defaultDirectory()).toString();
}

// Trims up to 3 trailing bytes if a raw buffer ended in the middle of a UTF-8 sequence.
QByteArray trimIncompleteUtf8Tail(QByteArray bytes) {
    int len = bytes.size();
    if (len == 0) {
        return bytes;
    }
    int contCount = 0;
    while (contCount < 3 && contCount < len &&
           (static_cast<unsigned char>(bytes[len - 1 - contCount]) & 0xC0) == 0x80) {
        ++contCount;
    }
    const int leadIdx = len - 1 - contCount;
    if (leadIdx < 0) {
        bytes.chop(contCount);
        return bytes;
    }
    const unsigned char lead = static_cast<unsigned char>(bytes[leadIdx]);
    int expectedLen = 1;
    if ((lead & 0x80) == 0x00) {
        expectedLen = 1;
    } else if ((lead & 0xE0) == 0xC0) {
        expectedLen = 2;
    } else if ((lead & 0xF0) == 0xE0) {
        expectedLen = 3;
    } else if ((lead & 0xF8) == 0xF0) {
        expectedLen = 4;
    } else {
        // Unexpected continuation/invalid lead at end; drop trailing partial bytes.
        bytes.chop(contCount + 1);
        return bytes;
    }
    const int actualLen = contCount + 1;
    if (actualLen < expectedLen) {
        bytes.chop(actualLen);
    }
    return bytes;
}

bool decodeStrictUtf8(const QByteArray &bytes, QString *outText, QString *outError) {
    QStringDecoder decoder(QStringDecoder::Utf8);
    QString decoded = decoder.decode(bytes);
    const auto fin = decoder.finalize();
    if (decoder.hasError() ||
        fin.error != QStringConverter::FinalizeResultError::NoError ||
        fin.invalidChars != 0) {
        if (outError) {
            *outError = QStringLiteral("File is not valid UTF-8 text");
        }
        return false;
    }
    if (outText) {
        *outText = normalizeLineEndings(std::move(decoded));
    }
    return true;
}

bool readFdBounded(int fd, qint64 maxBytes, QByteArray *outBytes, QString *outError) {
    struct stat st {};
    if (::fstat(fd, &st) != 0) {
        if (outError) {
            *outError = QStringLiteral("Failed to stat file: %1").arg(errnoString(errno));
        }
        return false;
    }
    if (!S_ISREG(st.st_mode)) {
        if (outError) {
            *outError = QStringLiteral("Path is not a regular file");
        }
        return false;
    }
    if (st.st_size > maxBytes) {
        if (outError) {
            *outError = QStringLiteral("File exceeds 10 MiB size limit");
        }
        return false;
    }

    QByteArray data;
    if (st.st_size > 0 && st.st_size <= maxBytes) {
        data.reserve(static_cast<qsizetype>(st.st_size));
    }

    char buf[16384];
    for (;;) {
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (outError) {
                *outError = QStringLiteral("Failed to read file: %1").arg(errnoString(errno));
            }
            return false;
        }
        if (n == 0) {
            break;
        }
        if (static_cast<qint64>(data.size()) + n > maxBytes) {
            if (outError) {
                *outError = QStringLiteral("File exceeds 10 MiB size limit");
            }
            return false;
        }
        data.append(buf, static_cast<qsizetype>(n));
    }

    if (outBytes) {
        *outBytes = std::move(data);
    }
    return true;
}

bool writeAll(int fd, const QByteArray &data, QString *outError) {
    const char *ptr = data.constData();
    qsizetype remaining = data.size();
    while (remaining > 0) {
        const ssize_t written = ::write(fd, ptr, static_cast<size_t>(remaining));
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (outError) {
                *outError = QStringLiteral("Failed to write note: %1").arg(errnoString(errno));
            }
            return false;
        }
        ptr += written;
        remaining -= written;
    }
    return true;
}

// Opens an existing scratchDir strictly as a real directory (refusing symlinks).
// Returns fd >= 0 on success, -1 on failure (with outErrno set).
int openExistingRealDir(const QString &dirPath, int *outErrno, QString *outError) {
    const QByteArray encoded = QFile::encodeName(dirPath);
    struct stat st {};
    if (::lstat(encoded.constData(), &st) != 0) {
        const int err = errno;
        if (outErrno) {
            *outErrno = err;
        }
        if (outError) {
            *outError = QStringLiteral("Cannot access scratchpad directory: %1").arg(errnoString(err));
        }
        return -1;
    }
    if (S_ISLNK(st.st_mode)) {
        if (outErrno) {
            *outErrno = ELOOP;
        }
        if (outError) {
            *outError = QStringLiteral("Refusing to use symbolic link as scratchpad directory");
        }
        return -1;
    }
    if (!S_ISDIR(st.st_mode)) {
        if (outErrno) {
            *outErrno = ENOTDIR;
        }
        if (outError) {
            *outError = NoteStore::tr("A file blocks the notes folder. Move it and retry.");
        }
        return -1;
    }

    const int fd = ::open(encoded.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) {
        const int err = errno;
        if (outErrno) {
            *outErrno = err;
        }
        if (outError) {
            if (err == ELOOP) {
                *outError = QStringLiteral("Refusing to use symbolic link as scratchpad directory");
            } else {
                *outError = QStringLiteral("Cannot open scratchpad directory: %1").arg(errnoString(err));
            }
        }
        return -1;
    }
    return fd;
}

// Ensures scratchDir exists (creating missing components with mode 0700 while
// refusing symlinks) and returns an open O_DIRECTORY | O_NOFOLLOW file descriptor.
int ensureAndOpenRealDir(const QString &dirPath, QString *outError) {
    int err = 0;
    QString errMsg;
    int fd = openExistingRealDir(dirPath, &err, &errMsg);
    if (fd >= 0) {
        return fd;
    }
    if (err != ENOENT) {
        if (outError) {
            *outError = errMsg;
        }
        return -1;
    }

    // Collect missing directory paths walking upward until an existing ancestor is found.
    QStringList toCreate;
    QString cursor = QDir::cleanPath(dirPath);
    while (!cursor.isEmpty()) {
        const QByteArray curBytes = QFile::encodeName(cursor);
        struct stat st {};
        if (::lstat(curBytes.constData(), &st) == 0) {
            if (S_ISLNK(st.st_mode)) {
                if (outError) {
                    *outError = QStringLiteral("Refusing to create scratchpad directory through a symbolic link");
                }
                return -1;
            }
            if (!S_ISDIR(st.st_mode)) {
                if (outError) {
                    *outError = QStringLiteral("Scratchpad parent path is not a directory");
                }
                return -1;
            }
            break;
        }
        if (errno != ENOENT) {
            if (outError) {
                *outError = QStringLiteral("Cannot inspect directory path: %1").arg(errnoString(errno));
            }
            return -1;
        }
        toCreate.prepend(cursor);
        const int slash = cursor.lastIndexOf(QLatin1Char('/'));
        if (slash <= 0) {
            if (slash == 0 && cursor != QStringLiteral("/")) {
                cursor = QStringLiteral("/");
            } else {
                break;
            }
        } else {
            cursor = cursor.left(slash);
        }
    }

    for (const QString &seg : toCreate) {
        const QByteArray segBytes = QFile::encodeName(seg);
        if (::mkdir(segBytes.constData(), 0700) != 0) {
            if (errno != EEXIST) {
                if (outError) {
                    *outError = QStringLiteral("Failed to create scratchpad directory: %1").arg(errnoString(errno));
                }
                return -1;
            }
            struct stat st {};
            if (::lstat(segBytes.constData(), &st) != 0 || S_ISLNK(st.st_mode) || !S_ISDIR(st.st_mode)) {
                if (outError) {
                    *outError = QStringLiteral("Refusing to use non-directory or symbolic link in scratchpad path");
                }
                return -1;
            }
        } else {
            ::chmod(segBytes.constData(), 0700);
        }
    }

    return openExistingRealDir(dirPath, &err, outError);
}

QString stripMarkdownPrefixes(QString line) {
    static const QRegularExpression kHeadingRe(QStringLiteral(R"(^#+\s*)"));
    static const QRegularExpression kQuoteRe(QStringLiteral(R"(^>+\s*)"));
    static const QRegularExpression kTaskRe(QStringLiteral(R"(^[-*+]\s+\[[ xX]\]\s+)"));
    static const QRegularExpression kBulletRe(QStringLiteral(R"(^[-*+]\s+)"));
    static const QRegularExpression kOrderedRe(QStringLiteral(R"(^\d+[.)]\s+)"));

    for (int i = 0; i < 4; ++i) {
        const QString before = line;
        line = line.trimmed();
        if (const auto m = kQuoteRe.match(line); m.hasMatch()) {
            line = line.mid(m.capturedLength());
        } else if (const auto m = kHeadingRe.match(line); m.hasMatch()) {
            line = line.mid(m.capturedLength());
        } else if (const auto m = kTaskRe.match(line); m.hasMatch()) {
            line = line.mid(m.capturedLength());
        } else if (const auto m = kBulletRe.match(line); m.hasMatch()) {
            line = line.mid(m.capturedLength());
        } else if (const auto m = kOrderedRe.match(line); m.hasMatch()) {
            line = line.mid(m.capturedLength());
        }
        if (line == before) {
            break;
        }
    }
    return line.trimmed();
}

void extractTitleAndSnippet(const QString &preview,
                            const QString &fallbackFileName,
                            QString *outTitle,
                            QString *outSnippet) {
    const QString normalized = normalizeLineEndings(preview);
    const QStringList lines = normalized.split(QLatin1Char('\n'));

    int titleIdx = -1;
    QString title;
    for (int i = 0; i < lines.size(); ++i) {
        const QString trimmed = lines[i].trimmed();
        if (!trimmed.isEmpty()) {
            titleIdx = i;
            // Strip leading markdown '#' heading markers + spaces.
            int pos = 0;
            while (pos < trimmed.size() && trimmed[pos] == QLatin1Char('#')) {
                ++pos;
            }
            if (pos > 0) {
                title = trimmed.mid(pos).trimmed();
            } else {
                title = trimmed;
            }
            break;
        }
    }

    if (title.isEmpty()) {
        title = fallbackFileName;
    }

    QString snippet;
    if (titleIdx >= 0) {
        static const QRegularExpression kWsRe(QStringLiteral(R"(\s+)"));
        QStringList parts;
        int charBudget = kMaxSnippetChars + 16;
        for (int i = titleIdx + 1; i < lines.size() && charBudget > 0; ++i) {
            const QString collapsed = lines[i].trimmed().replace(kWsRe, QStringLiteral(" "));
            if (!collapsed.isEmpty()) {
                parts.append(collapsed);
                charBudget -= collapsed.size() + 1;
            }
        }
        snippet = parts.join(QLatin1Char(' ')).trimmed();
        if (snippet.size() > kMaxSnippetChars) {
            snippet = snippet.left(kMaxSnippetChars - 1).trimmed() + QChar(0x2026);
        }
    }

    if (outTitle) {
        *outTitle = title;
    }
    if (outSnippet) {
        *outSnippet = snippet;
    }
}

// Atomically writes payload to targetFileName inside dirFd with the chosen mode,
// refusing symlinks and non-regular files.
bool atomicWriteFileInDir(int dirFd,
                          const QByteArray &targetBytes,
                          const QByteArray &payload,
                          QString *outError, mode_t mode, NoteStore::Revision expected,
                          bool *conflict, NoteStore::Revision *written) {
    QByteArray tempNameBytes;
    FdGuard tmpFd;
    const qint64 pid = static_cast<qint64>(::getpid());
    for (int attempt = 0; attempt < 64; ++attempt) {
        const quint64 randVal = QRandomGenerator::global()->generate64();
        const QString tempName = QStringLiteral(".scratchpad-tmp-%1-%2.tmp")
                                     .arg(pid)
                                     .arg(randVal, 16, 16, QLatin1Char('0'));
        tempNameBytes = QFile::encodeName(tempName);
        const int fd = ::openat(dirFd,
                                tempNameBytes.constData(),
                                O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                                0600);
        if (fd >= 0) {
            tmpFd.reset(fd);
            break;
        }
        if (errno != EEXIST) {
            if (outError) {
                *outError = QStringLiteral("Failed to create temporary file: %1").arg(errnoString(errno));
            }
            return false;
        }
    }
    if (tmpFd.fd < 0) {
        if (outError) {
            *outError = QStringLiteral("Failed to allocate unique temporary file");
        }
        return false;
    }

    auto cleanupTemp = [&]() {
        tmpFd.reset();
        if (!tempNameBytes.isEmpty()) {
            ::unlinkat(dirFd, tempNameBytes.constData(), 0);
        }
    };

    QString writeError;
    if (!writeAll(tmpFd.fd, payload, &writeError)) {
        cleanupTemp();
        if (outError) {
            *outError = writeError;
        }
        return false;
    }

    // Only expose the intended permissions after all bytes have been written.
    if (::fchmod(tmpFd.fd, mode) != 0) {
        *outError = NoteStore::tr("Could not preserve file permissions");
        cleanupTemp();
        return false;
    }
    if (::fsync(tmpFd.fd) != 0) {
        const int err = errno;
        cleanupTemp();
        if (outError) {
            *outError = QStringLiteral("Failed to sync note to disk: %1").arg(errnoString(err));
        }
        return false;
    }

    if (::close(tmpFd.release()) != 0) {
        const int err = errno;
        cleanupTemp();
        if (outError) {
            *outError = QStringLiteral("Failed to close note file: %1").arg(errnoString(err));
        }
        return false;
    }

    // Re-verify target right before rename to defend against symlinks.
    {
        struct stat st {};
        if (::fstatat(dirFd, targetBytes.constData(), &st, AT_SYMLINK_NOFOLLOW) == 0) {
            if (S_ISLNK(st.st_mode) || !S_ISREG(st.st_mode)) {
                cleanupTemp();
                if (outError) {
                    *outError = QStringLiteral("Refusing to overwrite symbolic link or non-regular file");
                }
                return false;
            }
        } else if (errno != ENOENT) {
            const int err = errno;
            cleanupTemp();
            if (outError) {
                *outError = QStringLiteral("Failed to verify target file: %1").arg(errnoString(err));
            }
            return false;
        }
    }

    if (revisionAt(dirFd, targetBytes) != expected) {
        cleanupTemp();
        *conflict = true;
        return false;
    }
    const unsigned flags = expected.inode ? 0 : RENAME_NOREPLACE;
    if (::renameat2(dirFd, tempNameBytes.constData(), dirFd, targetBytes.constData(), flags) != 0) {
        *conflict = errno == EEXIST;
        const int err = errno;
        cleanupTemp();
        if (outError) {
            *outError = QStringLiteral("Failed to replace note file: %1").arg(errnoString(err));
        }
        return false;
    }

    *written = revisionAt(dirFd, targetBytes);
    // Best-effort parent directory fsync for durability.
    (void)::fsync(dirFd);
    return true;
}

} // namespace

NoteStore::NoteStore(const QString &scratchDir, QObject *parent)
    : QObject(parent),
      m_scratchDir(resolveScratchDir(scratchDir)) {}

QString NoteStore::defaultDirectory() {
    return QDir::home().filePath(QStringLiteral("Downloads/SCRATCHPAD"));
}

bool NoteStore::chooseDirectory(const QString &path, QString *error) {
    if (!qEnvironmentVariableIsEmpty("SCRATCHPAD_DIR")) {
        *error = tr("SCRATCHPAD_DIR overrides the notes folder");
        return false;
    }
    if (!QDir::isAbsolutePath(path)) {
        *error = tr("Choose a writable folder");
        return false;
    }
    FdGuard dir(ensureAndOpenRealDir(path, error));
    if (dir.fd < 0)
        return false;
    if (::faccessat(dir.fd, ".", R_OK | W_OK | X_OK, 0) != 0) {
        *error = tr("Choose a writable folder");
        return false;
    }
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "scratch-pad", "settings");
    settings.setValue("notes/directory", QDir::cleanPath(path));
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        *error = tr("Cannot save folder preference");
        return false;
    }
    m_scratchDir = QDir::cleanPath(path);
    return true;
}

NoteStore::Revision NoteStore::revisionOf(const QString &path) {
    return revisionAt(AT_FDCWD, QFile::encodeName(path));
}

QString NoteStore::scratchDir() const {
    return m_scratchDir;
}

QString NoteStore::slugFromText(const QString &text, const QDate &date) {
    const QDate effectiveDate = date.isValid() ? date : QDate::currentDate();
    const QString datePrefix = effectiveDate.toString(QStringLiteral("dd-MM-yyyy"));

    QString firstLine;
    const QString normalized = normalizeLineEndings(text);
    const QStringList lines = normalized.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (!line.trimmed().isEmpty()) {
            firstLine = stripMarkdownPrefixes(line);
            break;
        }
    }

    // NFKD decomposes accented Latin letters so "Café" becomes "cafe".
    const QString decomposed = firstLine.normalized(QString::NormalizationForm_KD).toLower();
    QString slug;
    slug.reserve(kMaxStemLength);
    for (const QChar ch : decomposed) {
        const ushort code = ch.unicode();
        const bool isAsciiLower = (code >= 'a' && code <= 'z');
        const bool isAsciiDigit = (code >= '0' && code <= '9');
        if (isAsciiLower || isAsciiDigit) {
            slug.append(ch);
        } else if (!slug.isEmpty() && !slug.endsWith(QLatin1Char('-'))) {
            // Skip Unicode combining marks so they don't split words with hyphens.
            if (ch.category() != QChar::Mark_NonSpacing &&
                ch.category() != QChar::Mark_SpacingCombining &&
                ch.category() != QChar::Mark_Enclosing) {
                slug.append(QLatin1Char('-'));
            }
        }
    }

    while (slug.startsWith(QLatin1Char('-')) || slug.startsWith(QLatin1Char('.'))) {
        slug.remove(0, 1);
    }
    while (slug.endsWith(QLatin1Char('-'))) {
        slug.chop(1);
    }

    if (slug.isEmpty()) {
        slug = QStringLiteral("scratchpad");
    }

    // Stem is "<dd-MM-yyyy>-<slug>", capped at kMaxStemLength (80) chars.
    const int maxSlugLen = kMaxStemLength - (datePrefix.size() + 1);
    if (slug.size() > maxSlugLen) {
        slug = slug.left(maxSlugLen);
        while (slug.endsWith(QLatin1Char('-'))) {
            slug.chop(1);
        }
        if (slug.isEmpty()) {
            slug = QStringLiteral("scratchpad");
        }
    }

    return datePrefix + QLatin1Char('-') + slug + QStringLiteral(".md");
}

QDate NoteStore::datePrefixFromFileName(const QString &fileName) {
    static const QRegularExpression kDatePrefixRe(QStringLiteral(R"(^(\d{2})-(\d{2})-(\d{4})(?:-|\.md$))"));
    const auto m = kDatePrefixRe.match(fileName);
    if (!m.hasMatch()) {
        return {};
    }
    const int day = m.captured(1).toInt();
    const int month = m.captured(2).toInt();
    const int year = m.captured(3).toInt();
    const QDate parsed(year, month, day);
    return parsed.isValid() ? parsed : QDate{};
}

bool NoteStore::isValidNoteFileName(const QString &fileName) {
    if (fileName.isEmpty() || fileName.size() <= 3) {
        return false;
    }
    if (fileName.startsWith(QLatin1Char('.'))) {
        return false;
    }
    if (!fileName.endsWith(QStringLiteral(".md"))) {
        return false;
    }
    if (fileName.contains(QLatin1Char('/')) ||
        fileName.contains(QLatin1Char('\\')) ||
        fileName.contains(QStringLiteral(".."))) {
        return false;
    }
    for (const QChar ch : fileName) {
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7F) {
            return false;
        }
    }
    return true;
}

NoteStore::SaveResult NoteStore::saveNote(const QString &text,
                                          const QString &currentFileName,
                                          const QDate &today,
                                          std::optional<Revision> expected) {
    const auto payload = text.toUtf8();
    if (payload.size() > MaxBytes)
        return tooLarge();
    if (text.isEmpty() && currentFileName.isEmpty()) {
        return {true, {}, {}, {}};
    }

    if (!currentFileName.isEmpty() && !isValidNoteFileName(currentFileName)) {
        return {false, {}, {}, QStringLiteral("Invalid current note file name")};
    }

    QMutexLocker locker(&m_mutex);

    QString dirError;
    FdGuard dirFd(ensureAndOpenRealDir(m_scratchDir, &dirError));
    if (dirFd.fd < 0) {
        return {false, {}, {}, dirError};
    }

    if (expected && !currentFileName.isEmpty()
        && revisionAt(dirFd.fd, QFile::encodeName(currentFileName)) != *expected)
        return changedOnDisk();

    QDate effectiveDate = today.isValid() ? today : QDate::currentDate();
    if (!currentFileName.isEmpty()) {
        const QDate existingDate = datePrefixFromFileName(currentFileName);
        if (existingDate.isValid()) {
            effectiveDate = existingDate;
        }
    }

    const QString baseTarget = slugFromText(text, effectiveDate);
    const QString baseStem = baseTarget.left(baseTarget.size() - 3); // strip ".md"

    QString targetFileName = baseTarget;
    int suffix = 2;
    while (targetFileName != currentFileName) {
        const QByteArray candBytes = QFile::encodeName(targetFileName);
        struct stat st {};
        if (::fstatat(dirFd.fd, candBytes.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
            if (errno == ENOENT) {
                break;
            }
            return {false, {}, {}, QStringLiteral("Failed to check target path: %1").arg(errnoString(errno))};
        }
        if (suffix > kMaxCollisionSuffix) {
            return {false, {}, {}, QStringLiteral("Too many colliding note files")};
        }
        targetFileName = baseStem + QLatin1Char('-') + QString::number(suffix++) + QStringLiteral(".md");
    }

    const QByteArray targetBytes = QFile::encodeName(targetFileName);
    if (targetFileName == currentFileName) {
        struct stat st {};
        if (::fstatat(dirFd.fd, targetBytes.constData(), &st, AT_SYMLINK_NOFOLLOW) == 0) {
            if (S_ISLNK(st.st_mode)) {
                return {false, {}, {}, QStringLiteral("Refusing to write through symbolic link")};
            }
            if (!S_ISREG(st.st_mode)) {
                return {false, {}, {}, QStringLiteral("Target note path is not a regular file")};
            }
        } else if (errno != ENOENT) {
            return {false, {}, {}, QStringLiteral("Failed to inspect target file: %1").arg(errnoString(errno))};
        }
    }

    QString writeError;
    bool conflict = false;
    Revision written;
    if (!atomicWriteFileInDir(dirFd.fd, targetBytes, payload, &writeError, 0600,
                              targetFileName == currentFileName
                                  ? expected.value_or(revisionAt(dirFd.fd, targetBytes)) : Revision{}, &conflict, &written)) {
        if (conflict)
            return changedOnDisk();
        return {false, {}, {}, writeError};
    }

    // Safe rename cleanup: remove old file only after new target is durable and
    // only after verifying the old entry is a regular file (never a symlink).
    if (!currentFileName.isEmpty() && currentFileName != targetFileName) {
        const QByteArray oldBytes = QFile::encodeName(currentFileName);
        struct stat oldSt {};
        if (::fstatat(dirFd.fd, oldBytes.constData(), &oldSt, AT_SYMLINK_NOFOLLOW) == 0 &&
            S_ISREG(oldSt.st_mode) && (!expected || revision(oldSt) == *expected)) {
            (void)::unlinkat(dirFd.fd, oldBytes.constData(), 0);
            (void)::fsync(dirFd.fd);
        }
    }

    const QString fullPath = QDir(m_scratchDir).filePath(targetFileName);
    return {true, targetFileName, fullPath, {}, written};
}

NoteStore::SaveResult NoteStore::saveExternalFile(const QString &localPath, const QString &text,
                                                   std::optional<Revision> expected, const QString &newline,
                                                   bool bom, bool exportOnly) {
    QByteArray payload = text.toUtf8();
    if (newline != "\n")
        payload.replace("\n", newline.toUtf8());
    if (bom)
        payload.prepend("\xef\xbb\xbf");
    if (payload.size() > MaxBytes && (!exportOnly || !expected || expected->inode))
        return tooLarge();
    if (localPath.trimmed().isEmpty()) {
        return {false, {}, {}, QStringLiteral("No file path provided")};
    }

    const QString expanded = expandUserDir(localPath);
    if (expanded.isEmpty() ||
        expanded.endsWith(QLatin1Char('/')) ||
        expanded == QStringLiteral(".") ||
        expanded == QStringLiteral("..") ||
        expanded.endsWith(QStringLiteral("/.")) ||
        expanded.endsWith(QStringLiteral("/.."))) {
        return {false, {}, {}, QStringLiteral("Target path is a directory")};
    }

    const QString absPath = QDir::cleanPath(QFileInfo(expanded).absoluteFilePath());
    const int slash = absPath.lastIndexOf(QLatin1Char('/'));
    if (slash < 0) {
        return {false, {}, {}, QStringLiteral("Invalid target file path")};
    }

    const QString parentDir = (slash == 0) ? QStringLiteral("/") : absPath.left(slash);
    const QString fileName = absPath.mid(slash + 1);
    if (fileName.isEmpty() || fileName == QStringLiteral(".") || fileName == QStringLiteral("..")) {
        return {false, {}, {}, QStringLiteral("Target path is a directory")};
    }

    QMutexLocker locker(&m_mutex);

    QString dirError;
    FdGuard dirFd(ensureAndOpenRealDir(parentDir, &dirError));
    if (dirFd.fd < 0) {
        return {false, {}, {}, dirError};
    }

    const QByteArray targetBytes = QFile::encodeName(fileName);
    struct stat st {};
    if (::fstatat(dirFd.fd, targetBytes.constData(), &st, AT_SYMLINK_NOFOLLOW) == 0) {
        if (S_ISLNK(st.st_mode)) {
            return {false, {}, {}, QStringLiteral("Refusing to write through symbolic link")};
        }
        if (S_ISDIR(st.st_mode)) {
            return {false, {}, {}, QStringLiteral("Target path is a directory")};
        }
        if (!S_ISREG(st.st_mode)) {
            return {false, {}, {}, QStringLiteral("Target path is not a regular file")};
        }
    } else if (errno != ENOENT) {
        return {false, {}, {}, QStringLiteral("Failed to inspect target file: %1").arg(errnoString(errno))};
    }

    QString writeError;
    bool conflict = false;
    Revision written;
    if (!atomicWriteFileInDir(dirFd.fd, targetBytes, payload, &writeError, st.st_ino ? st.st_mode & 0777 : 0600,
                              expected.value_or(revision(st)), &conflict, &written)) {
        if (conflict)
            return changedOnDisk();
        return {false, {}, {}, writeError};
    }

    return {true, fileName, absPath, {}, written};
}

QList<NoteStore::RecentNote> NoteStore::listRecentNotes(const std::atomic_bool *cancel) const {
    QMutexLocker locker(&m_mutex);

    int err = 0;
    FdGuard dirFd(openExistingRealDir(m_scratchDir, &err, nullptr));
    if (dirFd.fd < 0) {
        return {};
    }

    // Duplicate fd for fdopendir so we retain dirFd for openat/fstatat calls.
    const int scanFd = ::fcntl(dirFd.fd, F_DUPFD_CLOEXEC, 0);
    if (scanFd < 0) {
        return {};
    }
    DirGuard dir(::fdopendir(scanFd));
    if (!dir.dir) {
        ::close(scanFd);
        return {};
    }

    QList<RecentNote> results;
    const QDir baseDir(m_scratchDir);

    while (const struct dirent *ent = ::readdir(dir.dir)) {
        if (cancel && cancel->load())
            return {};
        const char *rawName = ent->d_name;
        if (!rawName || rawName[0] == '.') {
            continue;
        }
        const QString fileName = QFile::decodeName(rawName);
        if (!isValidNoteFileName(fileName)) {
            continue;
        }

        struct stat st {};
        if (::fstatat(dirFd.fd, rawName, &st, AT_SYMLINK_NOFOLLOW) != 0) {
            continue;
        }
        if (!S_ISREG(st.st_mode)) {
            continue;
        }

        const qint64 modifiedMs = static_cast<qint64>(st.st_mtim.tv_sec) * 1000LL +
                                  static_cast<qint64>(st.st_mtim.tv_nsec) / 1000000LL;

        QByteArray previewBytes;
        FdGuard fileFd(::openat(dirFd.fd, rawName, O_RDONLY | O_NOFOLLOW | O_CLOEXEC));
        if (fileFd.fd >= 0) {
            char buf[kPreviewReadBytes];
            qsizetype total = 0;
            while (total < kPreviewReadBytes) {
                const ssize_t n = ::read(fileFd.fd, buf + total, static_cast<size_t>(kPreviewReadBytes - total));
                if (n < 0) {
                    if (errno == EINTR) {
                        continue;
                    }
                    break;
                }
                if (n == 0) {
                    break;
                }
                total += n;
            }
            previewBytes = QByteArray(buf, total);
            if (total == kPreviewReadBytes && st.st_size > kPreviewReadBytes) {
                previewBytes = trimIncompleteUtf8Tail(std::move(previewBytes));
            }
        }

        QString title;
        QString snippet;
        extractTitleAndSnippet(QString::fromUtf8(previewBytes), fileName, &title, &snippet);

        RecentNote note;
        note.fileName = fileName;
        note.filePath = baseDir.filePath(fileName);
        note.title = title;
        note.snippet = snippet;
        note.modifiedMs = modifiedMs;
        results.append(std::move(note));
    }

    std::sort(results.begin(), results.end(), [](const RecentNote &a, const RecentNote &b) {
        if (a.modifiedMs != b.modifiedMs) {
            return a.modifiedMs > b.modifiedMs;
        }
        return a.fileName < b.fileName;
    });

    return results;
}

NoteStore::ReadResult NoteStore::readNoteFile(const QString &fileName) const {
    if (!isValidNoteFileName(fileName)) {
        return {false, {}, QStringLiteral("Invalid note file name")};
    }

    QMutexLocker locker(&m_mutex);

    int err = 0;
    QString dirError;
    FdGuard dirFd(openExistingRealDir(m_scratchDir, &err, &dirError));
    if (dirFd.fd < 0) {
        return {false, {}, dirError};
    }

    const QByteArray nameBytes = QFile::encodeName(fileName);
    struct stat st {};
    if (::fstatat(dirFd.fd, nameBytes.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
        return {false, {}, QStringLiteral("Cannot open note: %1").arg(errnoString(errno))};
    }
    if (S_ISLNK(st.st_mode)) {
        return {false, {}, QStringLiteral("Refusing to read symbolic link")};
    }
    if (!S_ISREG(st.st_mode)) {
        return {false, {}, QStringLiteral("Note path is not a regular file")};
    }
    if (st.st_size > kMaxFileBytes) {
        return {false, {}, QStringLiteral("File exceeds 10 MiB size limit")};
    }

    FdGuard fileFd(::openat(dirFd.fd, nameBytes.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC));
    if (fileFd.fd < 0) {
        const int openErr = errno;
        if (openErr == ELOOP) {
            return {false, {}, QStringLiteral("Refusing to read symbolic link")};
        }
        return {false, {}, QStringLiteral("Cannot open note: %1").arg(errnoString(openErr))};
    }

    QByteArray raw;
    QString readErr;
    if (!readFdBounded(fileFd.fd, kMaxFileBytes, &raw, &readErr)) {
        return {false, {}, readErr};
    }

    QString decoded;
    QString decodeErr;
    if (!decodeStrictUtf8(raw, &decoded, &decodeErr)) {
        return {false, {}, decodeErr};
    }

    struct stat after {};
    if (::fstat(fileFd.fd, &after) != 0 || revision(st) != revision(after))
        return {false, {}, tr("File changed while opening. Try again.")};
    const QString newline = raw.contains("\r\n") ? "\r\n" : raw.contains('\r') ? "\r" : "\n";
    return {true, decoded, {}, revision(after), newline, raw.startsWith("\xef\xbb\xbf")};
}

NoteStore::ReadResult NoteStore::readExternalFile(const QString &localPath) const {
    if (localPath.trimmed().isEmpty()) {
        return {false, {}, QStringLiteral("No file path provided")};
    }

    const QByteArray pathBytes = QFile::encodeName(localPath);
    struct stat st {};
    if (::lstat(pathBytes.constData(), &st) != 0) {
        return {false, {}, QStringLiteral("Cannot open file: %1").arg(errnoString(errno))};
    }
    if (S_ISLNK(st.st_mode)) {
        return {false, {}, QStringLiteral("Refusing to open symbolic link")};
    }
    if (!S_ISREG(st.st_mode)) {
        return {false, {}, QStringLiteral("Selected path is not a regular file")};
    }
    if (st.st_size > kMaxFileBytes) {
        return {false, {}, QStringLiteral("File exceeds 10 MiB size limit")};
    }

    FdGuard fileFd(::open(pathBytes.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC));
    if (fileFd.fd < 0) {
        const int openErr = errno;
        if (openErr == ELOOP) {
            return {false, {}, QStringLiteral("Refusing to open symbolic link")};
        }
        return {false, {}, QStringLiteral("Cannot open file: %1").arg(errnoString(openErr))};
    }

    QByteArray raw;
    QString readErr;
    if (!readFdBounded(fileFd.fd, kMaxFileBytes, &raw, &readErr)) {
        return {false, {}, readErr};
    }

    QString decoded;
    QString decodeErr;
    if (!decodeStrictUtf8(raw, &decoded, &decodeErr)) {
        return {false, {}, decodeErr};
    }

    struct stat after {};
    if (::fstat(fileFd.fd, &after) != 0 || revision(st) != revision(after))
        return {false, {}, tr("File changed while opening. Try again.")};
    const QString newline = raw.contains("\r\n") ? "\r\n" : raw.contains('\r') ? "\r" : "\n";
    return {true, decoded, {}, revision(after), newline, raw.startsWith("\xef\xbb\xbf")};
}
