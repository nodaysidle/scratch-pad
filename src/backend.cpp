#include "backend.h"

#include <QClipboard>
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

    if (m_picker) {
        connect(m_picker, &FilePicker::fileSelected, this, &Backend::handleFileSelected);
        connect(m_picker, &FilePicker::failed, this, [this](const QString &errorMsg) {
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

    if (m_autosavePaused) {
        m_idleTimer.stop();
    } else if (m_dirty) {
        m_idleTimer.start();
    }
}

void Backend::onTextEdited(const QString &text) {
    m_currentText = text;
    recomputeState();

    if (m_dirty) {
        if (!m_autosavePaused) {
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

    if (!m_externalFilePath.isEmpty()) {
        const NoteStore::SaveResult result = m_store->saveExternalFile(m_externalFilePath, m_currentText);
        if (!result.ok) {
            const QString msg = result.error.isEmpty() ? tr("Failed to save note") : result.error;
            setError(msg, true, RetryAction::Save);
            return false;
        }

        dismissError();
        setExternalFile(result.filePath, true);
        m_savedText = m_currentText;
        recomputeState();

        if (!result.fileName.isEmpty()) {
            showToast(tr("Saved %1").arg(result.fileName));
        }
        return true;
    }

    const NoteStore::SaveResult result = m_store->saveNote(m_currentText, m_currentFileName);
    if (!result.ok) {
        const QString msg = result.error.isEmpty() ? tr("Failed to save note") : result.error;
        setError(msg, true, RetryAction::Save);
        return false;
    }

    dismissError();
    setCurrentFile(result.fileName, result.filePath);
    m_savedText = m_currentText;
    recomputeState();

    if (!result.fileName.isEmpty()) {
        showToast(tr("Saved %1").arg(result.fileName));
    }
    return true;
}

void Backend::newNote() {
    if (m_dirty) {
        if (!saveNow()) {
            setError(m_errorMessage.isEmpty() ? tr("Failed to save note") : m_errorMessage,
                     true,
                     RetryAction::NewNote);
            return;
        }
    }

    m_idleTimer.stop();
    dismissError();

    m_currentText.clear();
    m_savedText.clear();
    setCurrentFile({}, {});
    recomputeState();

    emit resetEditorRequested(QString{});
}

void Backend::requestOpenExternal() {
    if (!m_picker) {
        setError(tr("File picker is unavailable"), false);
        return;
    }
    m_picker->openTextFile();
}

void Backend::confirmExternalReplace(const QString &content) {
    dismissError();
    m_currentText = content;
    recomputeState();
    emit replaceEditorRequested(content);
    saveNow();
}

void Backend::openExternalPath(const QString &localPath) {
    handleFileSelected(localPath);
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
    if (exists) {
        const NoteStore::ReadResult result = m_store->readExternalFile(absPath);
        if (!result.ok) {
            const QString msg = result.error.isEmpty() ? tr("Failed to open file") : result.error;
            setError(msg, true, RetryAction::OpenFilePath, localPath);
            return;
        }
        text = result.text;
    }

    m_idleTimer.stop();
    dismissError();

    setExternalFile(absPath, exists);
    m_currentText = text;
    m_savedText = text;
    recomputeState();

    emit loadExistingNoteRequested(text);
}

void Backend::handleFileSelected(const QString &localPath) {
    if (!m_store) {
        setError(tr("Note storage is unavailable"), false);
        return;
    }

    const NoteStore::ReadResult result = m_store->readExternalFile(localPath);
    if (!result.ok) {
        const QString msg = result.error.isEmpty() ? tr("Failed to open file") : result.error;
        setError(msg, true, RetryAction::OpenExternalPath, localPath);
        return;
    }

    dismissError();

    if (!m_currentText.isEmpty()) {
        const QString displayName = QFileInfo(localPath).fileName();
        emit confirmReplaceRequested(displayName, result.text);
        return;
    }

    m_currentText = result.text;
    recomputeState();
    emit replaceEditorRequested(result.text);
    saveNow();
}

void Backend::refreshRecentNotes() {
    if (!m_store) {
        return;
    }

    const QList<NoteStore::RecentNote> notes = m_store->listRecentNotes();
    QVariantList list;
    list.reserve(notes.size());

    for (const NoteStore::RecentNote &note : notes) {
        QVariantMap item;
        item.insert(QStringLiteral("fileName"), note.fileName);
        item.insert(QStringLiteral("filePath"), note.filePath);
        item.insert(QStringLiteral("title"), note.title);
        item.insert(QStringLiteral("snippet"), note.snippet);
        item.insert(QStringLiteral("modifiedMs"), note.modifiedMs);
        item.insert(QStringLiteral("dateLabel"), formatDateLabel(note.modifiedMs));
        list.append(item);
    }

    m_recentNotes = std::move(list);
    emit recentNotesChanged();
}

void Backend::openRecentNote(const QString &fileName) {
    if (!m_store) {
        setError(tr("Note storage is unavailable"), false);
        return;
    }

    if (m_dirty) {
        if (!saveNow()) {
            setError(m_errorMessage.isEmpty() ? tr("Failed to save note") : m_errorMessage,
                     true,
                     RetryAction::OpenRecentNote,
                     fileName);
            return;
        }
    }

    const NoteStore::ReadResult result = m_store->readNoteFile(fileName);
    if (!result.ok) {
        const QString msg = result.error.isEmpty() ? tr("Failed to open note") : result.error;
        setError(msg, true, RetryAction::OpenRecentNote, fileName);
        return;
    }

    m_idleTimer.stop();
    dismissError();

    const QString fullPath = QDir(m_store->scratchDir()).filePath(fileName);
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
    case RetryAction::OpenExternalPath:
        openExternalPath(arg);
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
    const bool newDirty = hasSavedBackingFile
                              ? (m_currentText != m_savedText)
                              : !m_currentText.isEmpty();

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
        return dt.toString(QStringLiteral("MMM d"));
    }
    return dt.toString(QStringLiteral("yyyy-MM-dd"));
}
