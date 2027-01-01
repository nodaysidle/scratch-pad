#include "notestore.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

bool writeRawFile(const QString &path, const QByteArray &data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return f.write(data) == data.size();
}

QByteArray readRawFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

bool setMtimeSec(const QString &path, time_t sec) {
    struct timespec times[2];
    times[0].tv_sec = sec;
    times[0].tv_nsec = 0;
    times[1].tv_sec = sec;
    times[1].tv_nsec = 0;
    const QByteArray encoded = QFile::encodeName(path);
    return ::utimensat(AT_FDCWD, encoded.constData(), times, AT_SYMLINK_NOFOLLOW) == 0;
}

} // namespace

class NoteStoreTests : public QObject {
    Q_OBJECT

private slots:
    void slugFromTextVariants() {
        const QDate d(2026, 3, 5);

        QCOMPARE(NoteStore::slugFromText(QStringLiteral("Hello World"), d),
                 QStringLiteral("05-03-2026-hello-world.md"));

        // Markdown headings, blockquotes, task items, bullets, ordered lists.
        QCOMPARE(NoteStore::slugFromText(QStringLiteral("## Architecture Notes"), d),
                 QStringLiteral("05-03-2026-architecture-notes.md"));
        QCOMPARE(NoteStore::slugFromText(QStringLiteral("> - [x] Ship Release"), d),
                 QStringLiteral("05-03-2026-ship-release.md"));
        QCOMPARE(NoteStore::slugFromText(QStringLiteral("- Bullet item"), d),
                 QStringLiteral("05-03-2026-bullet-item.md"));
        QCOMPARE(NoteStore::slugFromText(QStringLiteral("* Star item"), d),
                 QStringLiteral("05-03-2026-star-item.md"));
        QCOMPARE(NoteStore::slugFromText(QStringLiteral("+ Plus item"), d),
                 QStringLiteral("05-03-2026-plus-item.md"));
        QCOMPARE(NoteStore::slugFromText(QStringLiteral("12. Ordered item"), d),
                 QStringLiteral("05-03-2026-ordered-item.md"));

        // Leading blank lines skipped.
        QCOMPARE(NoteStore::slugFromText(QStringLiteral("\n  \n# Real Title\nbody"), d),
                 QStringLiteral("05-03-2026-real-title.md"));

        // NFKD / ASCII transliteration.
        QCOMPARE(NoteStore::slugFromText(QString::fromUtf8("Café naïve Über"), d),
                 QStringLiteral("05-03-2026-cafe-naive-uber.md"));

        // 80-char stem cap (stem excludes ".md") and no trailing hyphen.
        const QString longText = QStringLiteral("word ").repeated(30);
        const QString longFile = NoteStore::slugFromText(longText, d);
        QVERIFY(longFile.endsWith(QStringLiteral(".md")));
        const QString stem = longFile.left(longFile.size() - 3);
        QVERIFY2(stem.size() <= 80, qPrintable(QString::number(stem.size())));
        QVERIFY(!stem.endsWith(QLatin1Char('-')));

        // Empty / punctuation-only / non-Latin fallback -> scratchpad.
        QCOMPARE(NoteStore::slugFromText(QString{}, d),
                 QStringLiteral("05-03-2026-scratchpad.md"));
        QCOMPARE(NoteStore::slugFromText(QStringLiteral("   \n\t\n  "), d),
                 QStringLiteral("05-03-2026-scratchpad.md"));
        QCOMPARE(NoteStore::slugFromText(QStringLiteral("!!! ??? --- ..."), d),
                 QStringLiteral("05-03-2026-scratchpad.md"));

        // Never starts with '.' or '-'.
        const QString dotted = NoteStore::slugFromText(QStringLiteral("...---hidden"), d);
        QCOMPARE(dotted, QStringLiteral("05-03-2026-hidden.md"));
        QVERIFY(!dotted.startsWith(QLatin1Char('.')));
        QVERIFY(!dotted.startsWith(QLatin1Char('-')));
    }

    void emptyFreshNoteCreatesNoFileAndAtomic0600() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString scratchDir = dir.filePath(QStringLiteral("SCRATCHPAD"));
        NoteStore store(scratchDir);

        const QDate today(2026, 4, 10);
        const auto emptyRes = store.saveNote(QString{}, QString{}, today);
        QVERIFY(emptyRes.ok);
        QVERIFY(emptyRes.fileName.isEmpty());
        QVERIFY(!QFileInfo::exists(scratchDir));

        const auto saved = store.saveNote(QStringLiteral("# Secret Plan\nLine 2"), QString{}, today);
        QVERIFY2(saved.ok, qPrintable(saved.error));
        QCOMPARE(saved.fileName, QStringLiteral("10-04-2026-secret-plan.md"));
        QCOMPARE(saved.filePath, QDir(scratchDir).filePath(saved.fileName));

        struct stat st {};
        const QByteArray encoded = QFile::encodeName(saved.filePath);
        QCOMPARE(::lstat(encoded.constData(), &st), 0);
        QVERIFY(S_ISREG(st.st_mode));
        QCOMPARE(st.st_mode & 0777, mode_t(0600));
        QCOMPARE(readRawFile(saved.filePath), QByteArray("# Secret Plan\nLine 2"));

        // Ensure no leftover temporary files in scratchDir.
        const QStringList entries = QDir(scratchDir).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        QCOMPARE(entries, QStringList{saved.fileName});
    }

    void collisionNumberingAndDanglingSymlink() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString scratchDir = dir.filePath(QStringLiteral("SCRATCHPAD"));
        NoteStore store(scratchDir);
        const QDate today(2026, 5, 1);

        const auto r1 = store.saveNote(QStringLiteral("Daily Log\nOne"), QString{}, today);
        QVERIFY(r1.ok);
        QCOMPARE(r1.fileName, QStringLiteral("01-05-2026-daily-log.md"));

        const auto r2 = store.saveNote(QStringLiteral("Daily Log\nTwo"), QString{}, today);
        QVERIFY(r2.ok);
        QCOMPARE(r2.fileName, QStringLiteral("01-05-2026-daily-log-2.md"));

        const auto r3 = store.saveNote(QStringLiteral("Daily Log\nThree"), QString{}, today);
        QVERIFY(r3.ok);
        QCOMPARE(r3.fileName, QStringLiteral("01-05-2026-daily-log-3.md"));

        // Place a dangling symlink at target name: saveNote must skip to -2.md
        // and NEVER create the symlink's target outside scratchDir.
        const QString outsideTarget = dir.filePath(QStringLiteral("should-not-exist.md"));
        const QString danglingLink = QDir(scratchDir).filePath(QStringLiteral("01-05-2026-trap.md"));
        QCOMPARE(::symlink(QFile::encodeName(outsideTarget).constData(),
                           QFile::encodeName(danglingLink).constData()), 0);

        const auto trapSave = store.saveNote(QStringLiteral("Trap\nSafe"), QString{}, today);
        QVERIFY2(trapSave.ok, qPrintable(trapSave.error));
        QCOMPARE(trapSave.fileName, QStringLiteral("01-05-2026-trap-2.md"));
        QVERIFY(!QFileInfo::exists(outsideTarget));

        struct stat linkSt {};
        QCOMPARE(::lstat(QFile::encodeName(danglingLink).constData(), &linkSt), 0);
        QVERIFY(S_ISLNK(linkSt.st_mode));
    }

    void symlinkEscapeRefusal() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        // 1. Replacing currentFileName with a symlink causes saveNote to refuse.
        const QString scratchDir = dir.filePath(QStringLiteral("SCRATCHPAD"));
        NoteStore store(scratchDir);
        const QDate today(2026, 6, 2);

        const auto initial = store.saveNote(QStringLiteral("Alpha\nOriginal"), QString{}, today);
        QVERIFY(initial.ok);

        const QString victim = dir.filePath(QStringLiteral("victim.txt"));
        QVERIFY(writeRawFile(victim, "UNTOUCHED"));

        QVERIFY(QFile::remove(initial.filePath));
        QCOMPARE(::symlink(QFile::encodeName(victim).constData(),
                           QFile::encodeName(initial.filePath).constData()), 0);

        const auto poisoned = store.saveNote(QStringLiteral("Alpha\nOverwrite attempt"), initial.fileName, today);
        QVERIFY(!poisoned.ok);
        QCOMPARE(readRawFile(victim), QByteArray("UNTOUCHED"));

        // 2. Replacing scratchDir itself with a symlink causes save/list/read to refuse.
        const QString realTargetDir = dir.filePath(QStringLiteral("real_dir"));
        QVERIFY(QDir().mkpath(realTargetDir));
        const QString linkScratchDir = dir.filePath(QStringLiteral("link_scratch"));
        QCOMPARE(::symlink(QFile::encodeName(realTargetDir).constData(),
                           QFile::encodeName(linkScratchDir).constData()), 0);

        NoteStore linkStore(linkScratchDir);
        const auto dirFail = linkStore.saveNote(QStringLiteral("Blocked"), QString{}, today);
        QVERIFY(!dirFail.ok);
        QVERIFY(QDir(realTargetDir).entryList(QDir::NoDotAndDotDot | QDir::AllEntries).isEmpty());
        QVERIFY(linkStore.listRecentNotes().isEmpty());
        QVERIFY(!linkStore.readNoteFile(QStringLiteral("02-06-2026-blocked.md")).ok);
    }

    void safeRenamePreservesOriginalDate() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString scratchDir = dir.filePath(QStringLiteral("SCRATCHPAD"));
        NoteStore store(scratchDir);

        const QDate oldDate(2025, 1, 15);
        const auto first = store.saveNote(QStringLiteral("Old Heading\nBody"), QString{}, oldDate);
        QVERIFY(first.ok);
        QCOMPARE(first.fileName, QStringLiteral("15-01-2025-old-heading.md"));

        // Editing body without changing line 1 keeps same file in-place (no -2.md).
        const QDate laterDate(2026, 12, 1);
        const auto inPlace = store.saveNote(QStringLiteral("Old Heading\nUpdated body"), first.fileName, laterDate);
        QVERIFY(inPlace.ok);
        QCOMPARE(inPlace.fileName, first.fileName);
        QCOMPARE(readRawFile(inPlace.filePath), QByteArray("Old Heading\nUpdated body"));

        // Changing line 1 renames while preserving original 15-01-2025 date prefix,
        // and unlinks the old file only after the new file exists.
        const auto renamed = store.saveNote(QStringLiteral("Fresh Title\nUpdated body"), inPlace.fileName, laterDate);
        QVERIFY2(renamed.ok, qPrintable(renamed.error));
        QCOMPARE(renamed.fileName, QStringLiteral("15-01-2025-fresh-title.md"));
        QVERIFY(QFileInfo::exists(renamed.filePath));
        QCOMPARE(readRawFile(renamed.filePath), QByteArray("Fresh Title\nUpdated body"));
        QVERIFY(!QFileInfo::exists(first.filePath));
    }

    void listRecentNotesOrderingAndFiltering() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString scratchDir = dir.filePath(QStringLiteral("SCRATCHPAD"));
        QVERIFY(QDir().mkpath(scratchDir));

        const QString oldest = QDir(scratchDir).filePath(QStringLiteral("01-01-2026-oldest.md"));
        const QString middle = QDir(scratchDir).filePath(QStringLiteral("02-01-2026-middle.md"));
        const QString newest = QDir(scratchDir).filePath(QStringLiteral("03-01-2026-newest.md"));
        QVERIFY(writeRawFile(oldest, "# Oldest Title\nOld body"));
        QVERIFY(writeRawFile(middle, "Middle Title\nMiddle body"));
        QVERIFY(writeRawFile(newest, "## Newest Title\nLine one\nLine two"));

        QVERIFY(setMtimeSec(oldest, 1700000100));
        QVERIFY(setMtimeSec(middle, 1700000200));
        QVERIFY(setMtimeSec(newest, 1700000300));

        // Entries that MUST be skipped: dotfile, non-.md, directory, symlink.
        QVERIFY(writeRawFile(QDir(scratchDir).filePath(QStringLiteral(".hidden.md")), "hidden"));
        QVERIFY(writeRawFile(QDir(scratchDir).filePath(QStringLiteral("readme.txt")), "text"));
        QVERIFY(QDir().mkpath(QDir(scratchDir).filePath(QStringLiteral("subdir.md"))));
        const QString outside = dir.filePath(QStringLiteral("outside.md"));
        QVERIFY(writeRawFile(outside, "outside"));
        QCOMPARE(::symlink(QFile::encodeName(outside).constData(),
                           QFile::encodeName(QDir(scratchDir).filePath(QStringLiteral("link.md"))).constData()), 0);

        NoteStore store(scratchDir);
        const QList<NoteStore::RecentNote> notes = store.listRecentNotes();
        QCOMPARE(notes.size(), 3);
        QCOMPARE(notes[0].fileName, QStringLiteral("03-01-2026-newest.md"));
        QCOMPARE(notes[0].title, QStringLiteral("Newest Title"));
        QCOMPARE(notes[0].snippet, QStringLiteral("Line one Line two"));
        QCOMPARE(notes[1].fileName, QStringLiteral("02-01-2026-middle.md"));
        QCOMPARE(notes[2].fileName, QStringLiteral("01-01-2026-oldest.md"));
    }

    void readValidationAndNormalization() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString scratchDir = dir.filePath(QStringLiteral("SCRATCHPAD"));
        QVERIFY(QDir().mkpath(scratchDir));
        NoteStore store(scratchDir);

        // Path traversal & invalid names rejected by readNoteFile.
        QVERIFY(!store.readNoteFile(QStringLiteral("../escape.md")).ok);
        QVERIFY(!store.readNoteFile(QStringLiteral("sub/note.md")).ok);
        QVERIFY(!store.readNoteFile(QStringLiteral(".hidden.md")).ok);
        QVERIFY(!store.readNoteFile(QStringLiteral("note.txt")).ok);

        // CRLF and lone CR normalization.
        const QString crlfName = QStringLiteral("01-01-2026-crlf.md");
        const QString crlfPath = QDir(scratchDir).filePath(crlfName);
        QVERIFY(writeRawFile(crlfPath, "line1\r\nline2\rline3\n"));
        const auto crlfNote = store.readNoteFile(crlfName);
        QVERIFY(crlfNote.ok);
        QCOMPARE(crlfNote.text, QStringLiteral("line1\nline2\nline3\n"));
        const auto crlfExt = store.readExternalFile(crlfPath);
        QVERIFY(crlfExt.ok);
        QCOMPARE(crlfExt.text, QStringLiteral("line1\nline2\nline3\n"));

        // Invalid UTF-8 rejected.
        const QString badUtf8Name = QStringLiteral("01-01-2026-bad.md");
        const QString badUtf8Path = QDir(scratchDir).filePath(badUtf8Name);
        QVERIFY(writeRawFile(badUtf8Path, QByteArray("\xFF\xFE\x80\x81", 4)));
        QVERIFY(!store.readNoteFile(badUtf8Name).ok);
        QVERIFY(!store.readExternalFile(badUtf8Path).ok);

        // 10 MiB + 1 byte cap rejected (using sparse file via resize for speed).
        const QString hugeName = QStringLiteral("01-01-2026-huge.md");
        const QString hugePath = QDir(scratchDir).filePath(hugeName);
        {
            QFile f(hugePath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            QVERIFY(f.resize(10LL * 1024LL * 1024LL + 1LL));
        }
        QVERIFY(!store.readNoteFile(hugeName).ok);
        QVERIFY(!store.readExternalFile(hugePath).ok);

        // Symlink rejected by readNoteFile and readExternalFile.
        const QString symName = QStringLiteral("01-01-2026-sym.md");
        const QString symPath = QDir(scratchDir).filePath(symName);
        QCOMPARE(::symlink(QFile::encodeName(crlfPath).constData(),
                           QFile::encodeName(symPath).constData()), 0);
        QVERIFY(!store.readNoteFile(symName).ok);
        QVERIFY(!store.readExternalFile(symPath).ok);
    }

    void saveExternalFileAtomicPermissionsAndSymlinkRefusal() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString scratchDir = dir.filePath(QStringLiteral("SCRATCHPAD"));
        NoteStore store(scratchDir);

        // Reject empty and directory paths.
        QVERIFY(!store.saveExternalFile(QString{}, QStringLiteral("x")).ok);
        QVERIFY(!store.saveExternalFile(QStringLiteral("   "), QStringLiteral("x")).ok);
        QVERIFY(!store.saveExternalFile(dir.path(), QStringLiteral("x")).ok);
        QVERIFY(!store.saveExternalFile(dir.filePath(QStringLiteral("sub/")), QStringLiteral("x")).ok);

        // Creates missing nested parent directories (0700) and writes exact filename atomically (0600)
        // without touching scratchDir.
        const QString nestedParent = dir.filePath(QStringLiteral("notes/2026"));
        const QString exactTarget = QDir(nestedParent).filePath(QStringLiteral("2026-12-01-Daily_Note.md"));
        const auto saved = store.saveExternalFile(exactTarget, QStringLiteral("# Completely Different Heading\nBody"));
        QVERIFY2(saved.ok, qPrintable(saved.error));
        QCOMPARE(saved.fileName, QStringLiteral("2026-12-01-Daily_Note.md"));
        QCOMPARE(saved.filePath, exactTarget);
        QVERIFY(!QFileInfo::exists(scratchDir));

        struct stat dirSt {};
        QCOMPARE(::lstat(QFile::encodeName(nestedParent).constData(), &dirSt), 0);
        QVERIFY(S_ISDIR(dirSt.st_mode));
        QCOMPARE(dirSt.st_mode & 0777, mode_t(0700));

        struct stat fileSt {};
        QCOMPARE(::lstat(QFile::encodeName(exactTarget).constData(), &fileSt), 0);
        QVERIFY(S_ISREG(fileSt.st_mode));
        QCOMPARE(fileSt.st_mode & 0777, mode_t(0600));
        QCOMPARE(readRawFile(exactTarget), QByteArray("# Completely Different Heading\nBody"));

        // No leftover temp files in parent directory.
        const QStringList entries = QDir(nestedParent).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        QCOMPARE(entries, QStringList{QStringLiteral("2026-12-01-Daily_Note.md")});

        // Overwriting in-place preserves exact filename and allows clearing to empty text.
        const auto cleared = store.saveExternalFile(exactTarget, QString{});
        QVERIFY2(cleared.ok, qPrintable(cleared.error));
        QCOMPARE(cleared.filePath, exactTarget);
        QCOMPARE(readRawFile(exactTarget), QByteArray());

        // Refuses symlink target (both live and dangling).
        const QString victim = dir.filePath(QStringLiteral("victim.md"));
        QVERIFY(writeRawFile(victim, "KEEP"));
        const QString symTarget = dir.filePath(QStringLiteral("link-target.md"));
        QCOMPARE(::symlink(QFile::encodeName(victim).constData(),
                           QFile::encodeName(symTarget).constData()), 0);
        QVERIFY(!store.saveExternalFile(symTarget, QStringLiteral("OVERWRITE")).ok);
        QCOMPARE(readRawFile(victim), QByteArray("KEEP"));

        const QString missingVictim = dir.filePath(QStringLiteral("never-created.md"));
        const QString danglingTarget = dir.filePath(QStringLiteral("dangling-target.md"));
        QCOMPARE(::symlink(QFile::encodeName(missingVictim).constData(),
                           QFile::encodeName(danglingTarget).constData()), 0);
        QVERIFY(!store.saveExternalFile(danglingTarget, QStringLiteral("NOPE")).ok);
        QVERIFY(!QFileInfo::exists(missingVictim));

        // Refuses symlink parent directory.
        const QString realDir = dir.filePath(QStringLiteral("real-notes"));
        QVERIFY(QDir().mkpath(realDir));
        const QString symDir = dir.filePath(QStringLiteral("sym-notes"));
        QCOMPARE(::symlink(QFile::encodeName(realDir).constData(),
                           QFile::encodeName(symDir).constData()), 0);
        QVERIFY(!store.saveExternalFile(QDir(symDir).filePath(QStringLiteral("note.md")), QStringLiteral("NOPE")).ok);
        QVERIFY(QDir(realDir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty());
    }

    void sizeAndRevisionGuards() {
        QTemporaryDir tmp;
        NoteStore store(tmp.path());
        QString content = "Title\n" + QString(NoteStore::MaxBytes - 7, 'a');
        auto result = store.saveNote(content, {});
        QVERIFY(result.ok);
        result = store.saveNote(content + "b", result.fileName, QDate::currentDate(), result.revision);
        QVERIFY(result.ok);
        QCOMPARE(store.readNoteFile(result.fileName).text.size(), NoteStore::MaxBytes);
        QVERIFY(!store.saveNote(content + "é", result.fileName).ok);
        QVERIFY(!store.saveExternalFile(tmp.filePath("big"), content + "ab").ok);
        QVERIFY(writeRawFile(result.filePath, "changed"));
        const auto renamed = store.saveNote("Other title", result.fileName, QDate::currentDate(), result.revision);
        QVERIFY(!renamed.ok && renamed.conflict);
        QCOMPARE(readRawFile(result.filePath), "changed");
    }

    void externalRoundTrip() {
        QTemporaryDir tmp;
        NoteStore store(tmp.path());
        const QString path = tmp.filePath("shared.md");
        QVERIFY(writeRawFile(path, "\xef\xbb\xbfTitle\r\nHello\r\n"));
        QVERIFY(::chmod(QFile::encodeName(path).constData(), 0644) == 0);
        const auto loaded = store.readExternalFile(path);
        QVERIFY(loaded.ok);
        const auto result = store.saveExternalFile(path, loaded.text + "More\n", loaded.revision,
                                                    loaded.newline, loaded.bom);
        QVERIFY(result.ok);
        QCOMPARE(readRawFile(path), "\xef\xbb\xbfTitle\r\nHello\r\nMore\r\n");
        struct stat st {};
        QVERIFY(::stat(QFile::encodeName(path).constData(), &st) == 0);
        QCOMPARE(st.st_mode & 0777, mode_t(0644));
        QVERIFY(!store.saveExternalFile(path, "old", loaded.revision).ok);
        QVERIFY(!store.saveExternalFile(path, "new", NoteStore::Revision{}).ok);
    }

};

QTEST_GUILESS_MAIN(NoteStoreTests)
#include "notestore_tests.moc"
