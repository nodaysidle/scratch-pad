#include "backend.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QUrl>
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <utility>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQuickTextDocument>

#include <cerrno>
#include <cstring>
#include <sys/stat.h>

namespace {

constexpr int kIdleAutosaveMs = 10000;
constexpr int kToastDurationMs = 2000;

QString expandUserPath(const QString &raw) {
    if (raw == QStringLiteral("~")) {
        return QDir::homePath();
    }
    if (raw.startsWith(QStringLiteral("~/"))) {
        return QDir::homePath() + raw.mid(1);
    }
    return raw;
}

} // namespace

Backend::Backend(NoteStore *store, FilePicker *picker, QObject *parent)
    : QObject(parent),
      m_store(store),
      m_picker(picker) {
    m_idleTimer.setSingleShot(true);
    m_idleTimer.setInterval(kIdleAutosaveMs);
    connect(&m_idleTimer, &QTimer::timeout, this, [this]() {
        if (m_dirty && !m_autosavePaused) {
            saveNow();
        }
    });

    m_toastTimer.setSingleShot(true);
    m_toastTimer.setInterval(kToastDurationMs);
    connect(&m_toastTimer, &QTimer::timeout, this, [this]() {
        if (!m_toastMessage.isEmpty()) {
            m_toastMessage.clear();
            emit toastMessageChanged();
        }
    });

    if (m_store)
        refreshRecentNotes();
    if (m_picker) {
        connect(m_picker, &FilePicker::cancelled, this, [this] { m_pick = Pick::None; });
        connect(m_picker, &FilePicker::fileSelected, this, &Backend::handleFileSelected);
        connect(m_picker, &FilePicker::failed, this, [this](const QString &errorMsg) {
            m_pick = Pick::None;
            setError(errorMsg.isEmpty() ? tr("Failed to open file picker") : errorMsg, false);
        });
    }
}

QString Backend::currentFileName() const {
    if (!m_externalFilePath.isEmpty()) {
        return QFileInfo(m_externalFilePath).fileName();
    }
    return m_currentFileName;
}

QString Backend::currentFilePath() const {
    if (!m_externalFilePath.isEmpty()) {
        return m_externalFilePath;
    }
    return m_currentFilePath;
}

void Backend::setAutosavePaused(bool paused) {
    if (m_autosavePaused == paused) {
        return;
    }
    m_autosavePaused = paused;
    emit autosavePausedChanged();

    if (m_autosavePaused || m_conflict) {
        m_idleTimer.stop();
    } else if (m_dirty) {
        m_idleTimer.start();
    }
}

void Backend::onTextEdited(const QString &text) {
    m_currentText = text;
    recomputeState();

    if (!m_dirty && !m_errorMessage.isEmpty() && m_retryAction == RetryAction::Save)
        dismissError();
    if (m_dirty) {
        if (m_currentText.size() > NoteStore::MaxBytes / 3 && !m_conflict
            && m_currentText.toUtf8().size() > NoteStore::MaxBytes) {
            m_idleTimer.stop();
            setError(tr("Over 10 MiB. Shorten the note or save a separate copy."), false, RetryAction::Save);
            return;
        }
        if (!m_autosavePaused && !m_conflict) {
            m_idleTimer.start();
        } else {
            m_idleTimer.stop();
        }
    } else {
        m_idleTimer.stop();
    }
}

bool Backend::saveNow() {
    m_idleTimer.stop();

    if (!m_store) {
        setError(tr("Note storage is unavailable"), false);
        return false;
    }

    if (!m_dirty) {
        return true;
    }

    if (m_conflict) {
        setError(tr("File changed on disk"), false);
        return false;
    }

    const QString previous = currentFilePath();
    const auto result = external()
        ? m_store->saveExternalFile(previous, m_currentText, m_revision, m_newline, m_bom)
        : m_store->saveNote(m_currentText, m_currentFileName, QDate::currentDate(), m_revision);
    if (!result.ok) {
        setConflict(result.conflict);
        setError(result.error.isEmpty() ? tr("Failed to save note") : result.error,
                 !result.conflict, RetryAction::Save);
        return false;
    }

    dismissError();
    if (external()) {
        setExternalFile(result.filePath, true);
    } else {
        if (!previous.isEmpty() && previous != result.filePath) {
            if (m_positions.contains(previous))
                m_positions.insert(result.filePath, m_positions.take(previous));
            auto pins = m_settings.value("notes/pins").toStringList();
            if (pins.removeAll(previous)) {
                pins.prepend(result.filePath);
                m_settings.setValue("notes/pins", pins);
            }
        }
        setCurrentFile(result.fileName, result.filePath);
        if (!m_hasNotes)
            refreshRecentNotes();
    }
    if (m_pick != Pick::None && m_pickPath == previous)
        m_pickPath = result.filePath;
    m_revision = result.revision;
    m_savedText = m_currentText;
    recomputeState();
    return true;
}

void Backend::setConflict(bool value) {
    if (value == m_conflict)
        return;
    m_conflict = value;
    emit conflictChanged();
}

void Backend::loadRevision(const NoteStore::ReadResult &result) {
    m_revision = result.revision;
    m_newline = result.newline;
    m_bom = result.bom;
    setConflict(false);
}

void Backend::reloadConflict() {
    if (!m_conflict)
        return;
    const auto disk = external() ? m_store->readExternalFile(currentFilePath())
                                 : m_store->readNoteFile(currentFileName());
    if (!disk.ok) {
        setError(disk.error, false);
        return;
    }
    loadRevision(disk);
    m_savedText = m_currentText = disk.text;
    dismissError();
    recomputeState();
    emit loadExistingNoteRequested(disk.text);
}

void Backend::overwriteConflict() {
    if (!m_conflict)
        return;
    m_revision = NoteStore::revisionOf(currentFilePath());
    setConflict(false);
    saveNow();
}

void Backend::newNote() {
    if (m_dirty) {
        if (!saveNow()) {
            if (m_conflict)
                return;
            setError(m_errorMessage.isEmpty() ? tr("Failed to save note") : m_errorMessage,
                     true,
                     RetryAction::NewNote);
            return;
        }
    }

    m_idleTimer.stop();
    dismissError();

    emit leavingNote();
    m_currentText.clear();
    m_savedText.clear();
    loadRevision({});
    setCurrentFile({}, {});
    recomputeState();

    emit resetEditorRequested(QString{});
}

void Backend::requestOpenExternal() { pick(Pick::Open); }
void Backend::requestImport() { pick(Pick::Import); }
void Backend::requestReplacement() { pick(Pick::Replace); }
void Backend::requestCopy() { pick(Pick::Copy); }
void Backend::requestFolder() { pick(Pick::Folder); }
void Backend::resetFolder() { switchFolder(NoteStore::defaultDirectory()); }

void Backend::pick(Pick action) {
    if (m_pick != Pick::None)
        return;
    if (m_conflict && action == Pick::Replace)
        return;
    if (!m_picker) {
        setError(tr("File picker is unavailable"), false);
        return;
    }
    m_pick = action;
    m_pickPath = currentFilePath();
    if (action == Pick::Copy)
        m_picker->saveCopy();
    else if (action == Pick::Folder)
        m_picker->chooseFolder();
    else
        m_picker->openTextFile();
}

void Backend::switchFolder(const QString &path) {
    if (!saveNow())
        return;
    QString error;
    if (!m_store->chooseDirectory(path, &error)) {
        setError(error, false);
        return;
    }
    newNote();
    emit folderChanged();
    refreshRecentNotes();
    showToast(tr("Notes folder changed"));
}

void Backend::showFolder() {
    const QString dir = currentFilePath().isEmpty() ? notesFolder() : QFileInfo(currentFilePath()).absolutePath();
    if (!QDir(dir).exists() || !QDesktopServices::openUrl(QUrl::fromLocalFile(dir)))
        setError(tr("Cannot open folder %1").arg(dir), false);
}

void Backend::confirmExternalReplace(const QString &content) {
    dismissError();
    m_currentText = content;
    recomputeState();
    emit replaceEditorRequested(content);
    saveNow();
}

void Backend::openFilePath(const QString &localPath) {
    if (!m_store) {
        setError(tr("Note storage is unavailable"), false);
        return;
    }

    const QString trimmed = localPath.trimmed();
    if (trimmed.isEmpty()) {
        setError(tr("No file path provided"), false);
        return;
    }

    const QString expanded = expandUserPath(trimmed);
    if (expanded.endsWith(QLatin1Char('/')) ||
        expanded == QStringLiteral(".") ||
        expanded == QStringLiteral("..") ||
        expanded.endsWith(QStringLiteral("/.")) ||
        expanded.endsWith(QStringLiteral("/.."))) {
        setError(tr("Selected path is not a regular file"), false);
        return;
    }

    if (m_dirty) {
        if (!saveNow()) {
            if (m_conflict)
                return;
            setError(m_errorMessage.isEmpty() ? tr("Failed to save note") : m_errorMessage,
                     true,
                     RetryAction::OpenFilePath,
                     localPath);
            return;
        }
    }

    const QString absPath = QDir::cleanPath(QFileInfo(expanded).absoluteFilePath());
    const QFileInfo fi(absPath);
    const QString fileName = fi.fileName();
    if (fileName.isEmpty() || fileName == QStringLiteral(".") || fileName == QStringLiteral("..")) {
        setError(tr("Selected path is not a regular file"), false);
        return;
    }

    const QByteArray pathBytes = QFile::encodeName(absPath);
    struct stat st {};
    const bool exists = (::lstat(pathBytes.constData(), &st) == 0);
    if (!exists && errno != ENOENT) {
        const int err = errno;
        setError(tr("Cannot open file: %1").arg(QString::fromLocal8Bit(std::strerror(err))),
                 true,
                 RetryAction::OpenFilePath,
                 localPath);
        return;
    }

    const QString scratchDir = QDir::cleanPath(m_store->scratchDir());
    const QString parentDir = QDir::cleanPath(fi.absolutePath());
    if (exists && S_ISREG(st.st_mode) && parentDir == scratchDir && NoteStore::isValidNoteFileName(fileName)) {
        openRecentNote(fileName);
        return;
    }

    QString text;
    NoteStore::ReadResult revision;
    if (exists) {
        const NoteStore::ReadResult result = m_store->readExternalFile(absPath);
        if (!result.ok) {
            const QString msg = result.error.isEmpty() ? tr("Failed to open file") : result.error;
            setError(msg, true, RetryAction::OpenFilePath, localPath);
            return;
        }
        text = result.text;
        revision = result;
    }

    m_idleTimer.stop();
    dismissError();

    emit leavingNote();
    loadRevision(revision);
    setExternalFile(absPath, exists);
    m_currentText = text;
    m_savedText = text;
    recomputeState();

    emit loadExistingNoteRequested(text);
}

void Backend::handleFileSelected(const QString &localPath) {
    const auto action = std::exchange(m_pick, Pick::None);
    if (action == Pick::None)
        return;
    if (currentFilePath() != m_pickPath && action != Pick::Open) {
        setError(tr("The current file changed. Please try again."), false);
        return;
    }
    if (action == Pick::Open) {
        openFilePath(localPath);
        return;
    }
    if (action == Pick::Folder) {
        switchFolder(localPath);
        return;
    }
    if (!m_store)
        return;
    if (action == Pick::Copy) {
        // A recovery copy must never overwrite another file, even via the portal.
        const auto copy = m_store->saveExternalFile(localPath, m_currentText, NoteStore::Revision{}, "\n", false, true);
        if (!copy.ok) {
            setError(copy.conflict ? tr("Choose a new filename for the copy") : copy.error, false);
        } else {
            if (m_dirty && m_currentText.toUtf8().size() <= NoteStore::MaxBytes) {
                loadRevision({});
                m_revision = copy.revision;
                setExternalFile(copy.filePath, true);
                m_savedText = m_currentText;
                dismissError();
                recomputeState();
            }
            showToast(tr("Copy saved"));
        }
        return;
    }
    const auto result = m_store->readExternalFile(localPath);
    if (!result.ok) {
        setError(result.error, false);
        return;
    }
    if (action == Pick::Import) {
        if (!saveNow())
            return;
        newNote();
        onTextEdited(result.text);
        emit resetEditorRequested(result.text);
        saveNow();
        return;
    }
    emit confirmReplaceRequested(QFileInfo(localPath).fileName(), result.text);
}

Backend::~Backend() {
    if (m_cancel)
        m_cancel->store(true);
}

void Backend::cancelSearch() {
    if (m_cancel)
        m_cancel->store(true);
    m_searching = false;
    emit recentNotesChanged();
}

void Backend::refreshRecentNotes() {
    searchNotes({});
}

void Backend::togglePin(const QString &fileName) {
    const auto path = QDir(notesFolder()).filePath(fileName);
    auto pins = m_settings.value("notes/pins").toStringList();
    if (!pins.removeAll(path))
        pins.prepend(path);
    m_settings.setValue("notes/pins", pins);
    searchNotes(m_query);
}

void Backend::searchNotes(const QString &query) {
    if (m_cancel)
        m_cancel->store(true);
    m_cancel = std::make_shared<std::atomic_bool>(false);
    m_query = query.trimmed();
    m_searching = true;
    m_recentNotes.clear();
    emit recentNotesChanged();
    const QStringList pins = m_settings.value("notes/pins").toStringList();
    auto *watcher = new QFutureWatcher<QVariantList>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, cancel = m_cancel] {
        watcher->deleteLater();
        if (cancel->load())
            return;
        m_searching = false;
        m_recentNotes = watcher->result();
        if (m_query.isEmpty())
            m_hasNotes = !m_recentNotes.isEmpty();
        emit recentNotesChanged();
    });
    // The worker owns its own store. Closing the window cannot invalidate it.
    watcher->setFuture(QtConcurrent::run([dir = notesFolder(), q = m_query, cancel = m_cancel, pins] {
        NoteStore store(dir);
        QVariantList pinned, other;
        const auto notes = store.listRecentNotes(cancel.get());
        for (const auto &note : notes) {
            if (cancel->load())
                return QVariantList{};
            QString snippet = note.snippet;
            if (!q.isEmpty() && !note.title.contains(q, Qt::CaseInsensitive)
                && !note.fileName.contains(q, Qt::CaseInsensitive)
                && !snippet.contains(q, Qt::CaseInsensitive)) {
                const auto body = store.readNoteFile(note.fileName);
                const auto at = body.text.indexOf(q, 0, Qt::CaseInsensitive);
                if (!body.ok || at < 0)
                    continue;
                const auto from = qMax<qsizetype>(0, at - 24);
                snippet = (from ? QStringLiteral("…") : QString()) +
                          body.text.mid(from, q.size() + 90).replace('\n', ' ');
            }
            const bool pin = pins.contains(note.filePath);
            (pin ? pinned : other).append(QVariantMap{
                {"fileName", note.fileName}, {"filePath", note.filePath},
                {"title", note.title}, {"snippet", snippet}, {"pinned", pin},
                {"modifiedMs", note.modifiedMs}, {"dateLabel", formatDateLabel(note.modifiedMs)}
            });
        }
        return pinned + other;
    }));
}

void Backend::rememberPosition(int pos, double scroll) {
    if (!currentFilePath().isEmpty())
        m_positions[currentFilePath()] = {{"cursor", pos}, {"scroll", scroll}};
}

QVariantMap Backend::position() const {
    return m_positions.value(currentFilePath());
}

void Backend::openRecentNote(const QString &fileName) {
    // Saving a changed heading may rename the very row the user chose.
    const bool current = !external() && m_dirty && fileName == currentFileName();
    if (!m_store) {
        setError(tr("Note storage is unavailable"), false);
        return;
    }

    if (m_dirty) {
        if (!saveNow()) {
            if (m_conflict)
                return;
            setError(m_errorMessage.isEmpty() ? tr("Failed to save note") : m_errorMessage,
                     true,
                     RetryAction::OpenRecentNote,
                     fileName);
            return;
        }
    }

    if (current)
        return;
    const NoteStore::ReadResult result = m_store->readNoteFile(fileName);
    if (!result.ok) {
        const QString msg = result.error.isEmpty() ? tr("Failed to open note") : result.error;
        setError(msg, true, RetryAction::OpenRecentNote, fileName);
        return;
    }

    m_idleTimer.stop();
    dismissError();

    const QString fullPath = QDir(m_store->scratchDir()).filePath(fileName);
    emit leavingNote();
    loadRevision(result);
    setCurrentFile(fileName, fullPath);
    m_currentText = result.text;
    m_savedText = result.text;
    recomputeState();

    emit loadExistingNoteRequested(result.text);
}

void Backend::dismissError() {
    const bool hadError = !m_errorMessage.isEmpty();
    const bool hadRetry = m_hasRetry;

    m_errorMessage.clear();
    m_hasRetry = false;
    m_retryAction = RetryAction::None;
    m_retryArg.clear();

    if (hadError) {
        emit errorMessageChanged();
    }
    if (hadRetry) {
        emit hasRetryChanged();
    }
}

void Backend::retryLastAction() {
    const RetryAction action = m_retryAction;
    const QString arg = m_retryArg;

    switch (action) {
    case RetryAction::Save:
        saveNow();
        break;
    case RetryAction::NewNote:
        newNote();
        break;
    case RetryAction::OpenRecentNote:
        openRecentNote(arg);
        break;
    case RetryAction::OpenFilePath:
        openFilePath(arg);
        break;
    case RetryAction::CopyCurrentFilePath:
        copyCurrentFilePath();
        break;
    case RetryAction::None:
        dismissError();
        break;
    }
}

void Backend::copyAll(const QString &text) {
    if (text.isEmpty()) {
        showToast(tr("Nothing to copy"));
        return;
    }

    QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard) {
        setError(tr("Clipboard is unavailable"), false);
        return;
    }

    clipboard->setText(text);
    showToast(tr("Copied"));
}

void Backend::copyCurrentFilePath() {
    if (m_dirty) {
        if (!saveNow()) {
            if (m_conflict)
                return;
            setError(m_errorMessage.isEmpty() ? tr("Failed to save note") : m_errorMessage,
                     true,
                     RetryAction::CopyCurrentFilePath);
            return;
        }
    }

    const QString path = currentFilePath();
    if (path.isEmpty()) {
        showToast(tr("Nothing to save"));
        return;
    }

    QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard) {
        setError(tr("Clipboard is unavailable"), false);
        return;
    }

    clipboard->setText(path);
    showToast(tr("Path copied"));
}

QVariantMap Backend::indentEdit(const QString &text, int selStart, int selEnd, bool outdent) const {
    return editResultToMap(EditorHelper::computeIndent(text, selStart, selEnd, outdent));
}

QVariantMap Backend::enterEdit(const QString &text, int selStart, int selEnd) const {
    return editResultToMap(EditorHelper::computeEnter(text, selStart, selEnd));
}

QVariantList Backend::findMatches(const QString &text, const QString &query, bool caseSensitive) const {
    return EditorHelper::findMatches(text, query, caseSensitive);
}

QString Backend::rawText(QObject *quickDoc) const {
    auto *doc = qobject_cast<QQuickTextDocument *>(quickDoc);
    return EditorHelper::rawDocumentText(doc);
}

void Backend::replaceUndoable(QObject *quickDoc, const QString &text) {
    auto *doc = qobject_cast<QQuickTextDocument *>(quickDoc);
    EditorHelper::replaceDocumentUndoable(doc, text);
}

void Backend::applyEditUndoable(QObject *quickDoc, int from, int to, const QString &replacement) {
    auto *doc = qobject_cast<QQuickTextDocument *>(quickDoc);
    EditorHelper::applyEditUndoable(doc, from, to, replacement);
}

void Backend::recomputeState() {
    const bool hasSavedBackingFile = !m_externalFilePath.isEmpty()
                                         ? m_externalFileExists
                                         : !m_currentFileName.isEmpty();
    const bool newDirty = m_conflict || (hasSavedBackingFile
                              ? (m_currentText != m_savedText)
                              : !m_currentText.isEmpty());

    QString newSaveState;
    if (newDirty) {
        newSaveState = QStringLiteral("unsaved");
    } else if (!hasSavedBackingFile) {
        newSaveState = QStringLiteral("fresh");
    } else {
        newSaveState = QStringLiteral("saved");
    }

    if (m_dirty != newDirty) {
        m_dirty = newDirty;
        emit dirtyChanged();
    }
    if (m_saveState != newSaveState) {
        m_saveState = newSaveState;
        emit saveStateChanged();
    }
}

void Backend::setCurrentFile(const QString &fileName, const QString &filePath) {
    const QString oldName = currentFileName();
    const QString oldPath = currentFilePath();

    m_externalFilePath.clear();
    m_externalFileExists = false;
    m_currentFileName = fileName;
    m_currentFilePath = filePath;

    if (currentFileName() != oldName) {
        emit currentFileNameChanged();
    }
    if (currentFilePath() != oldPath) {
        emit currentFilePathChanged();
    }
}

void Backend::setExternalFile(const QString &filePath, bool exists) {
    const QString oldName = currentFileName();
    const QString oldPath = currentFilePath();

    m_currentFileName.clear();
    m_currentFilePath.clear();
    m_externalFilePath = filePath;
    m_externalFileExists = exists;

    if (currentFileName() != oldName) {
        emit currentFileNameChanged();
    }
    if (currentFilePath() != oldPath) {
        emit currentFilePathChanged();
    }
}

void Backend::setError(const QString &message, bool canRetry, RetryAction action, const QString &arg) {
    const bool msgChanged = (m_errorMessage != message);
    const bool retryChanged = (m_hasRetry != canRetry);

    m_errorMessage = message;
    m_hasRetry = canRetry;
    m_retryAction = canRetry ? action : RetryAction::None;
    m_retryArg = canRetry ? arg : QString{};

    if (msgChanged) {
        emit errorMessageChanged();
    }
    if (retryChanged) {
        emit hasRetryChanged();
    }
}

void Backend::showToast(const QString &message) {
    m_toastMessage = message;
    emit toastMessageChanged();
    m_toastTimer.start();
}

QVariantMap Backend::editResultToMap(const EditorHelper::EditResult &res) {
    QVariantMap map;
    map.insert(QStringLiteral("changed"), res.changed);
    map.insert(QStringLiteral("from"), res.from);
    map.insert(QStringLiteral("to"), res.to);
    map.insert(QStringLiteral("replacement"), res.replacement);
    map.insert(QStringLiteral("selStart"), res.selStart);
    map.insert(QStringLiteral("selEnd"), res.selEnd);
    return map;
}

QString Backend::formatDateLabel(qint64 modifiedMs) {
    if (modifiedMs <= 0) {
        return {};
    }
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(modifiedMs);
    const QDate today = QDate::currentDate();
    if (dt.date() == today) {
        return tr("Today %1").arg(dt.toString(QStringLiteral("HH:mm")));
    }
    if (dt.date() == today.addDays(-1)) {
        return tr("Yesterday");
    }
    if (dt.date().year() == today.year()) {
        return QLocale().toString(dt.date(), QStringLiteral("MMM d"));
    }
    return dt.toString(QStringLiteral("yyyy-MM-dd"));
}

QVariantMap Backend::lineEdit(const QString &command, int start, int end) const {
    return editResultToMap(EditorHelper::lineEdit(m_currentText, command, start, end));
}

QString Backend::timestamp() const {
    return QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}
