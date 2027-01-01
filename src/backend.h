#pragma once

#include "editorhelper.h"
#include "filepicker.h"
#include "notestore.h"

#include <QObject>
#include <memory>
#include <QSettings>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class Backend : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool conflict READ conflict NOTIFY conflictChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY recentNotesChanged)
    Q_PROPERTY(bool hasNotes READ hasNotes NOTIFY recentNotesChanged)
    Q_PROPERTY(QString notesFolder READ notesFolder NOTIFY folderChanged)
    Q_PROPERTY(bool external READ external NOTIFY currentFilePathChanged)
    Q_PROPERTY(QString currentFileName READ currentFileName NOTIFY currentFileNameChanged)
    Q_PROPERTY(QString currentFilePath READ currentFilePath NOTIFY currentFilePathChanged)
    Q_PROPERTY(QString saveState READ saveState NOTIFY saveStateChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(bool hasRetry READ hasRetry NOTIFY hasRetryChanged)
    Q_PROPERTY(QString toastMessage READ toastMessage NOTIFY toastMessageChanged)
    Q_PROPERTY(QVariantList recentNotes READ recentNotes NOTIFY recentNotesChanged)
    Q_PROPERTY(bool autosavePaused READ autosavePaused WRITE setAutosavePaused NOTIFY autosavePausedChanged)

public:
    explicit Backend(NoteStore *store, FilePicker *picker, QObject *parent = nullptr);
    ~Backend() override;
    bool conflict() const { return m_conflict; }
    bool searching() const { return m_searching; }
    bool hasNotes() const { return m_hasNotes; }
    QString notesFolder() const { return m_store ? m_store->scratchDir() : QString(); }
    bool external() const { return !m_externalFilePath.isEmpty(); }
    Q_INVOKABLE void requestImport();
    Q_INVOKABLE void requestReplacement();
    Q_INVOKABLE void requestCopy();
    Q_INVOKABLE void requestFolder();
    Q_INVOKABLE void resetFolder();
    Q_INVOKABLE void showFolder();
    Q_INVOKABLE void reloadConflict();
    Q_INVOKABLE void overwriteConflict();
    Q_INVOKABLE void searchNotes(const QString &query);
    Q_INVOKABLE void cancelSearch();
    Q_INVOKABLE void togglePin(const QString &fileName);
    Q_INVOKABLE void rememberPosition(int pos, double scroll);
    Q_INVOKABLE QVariantMap position() const;
    Q_INVOKABLE QVariantMap lineEdit(const QString &command, int start, int end) const;
    Q_INVOKABLE QString timestamp() const;

    QString currentFileName() const;
    QString currentFilePath() const;
    QString saveState() const { return m_saveState; }
    bool dirty() const { return m_dirty; }
    QString errorMessage() const { return m_errorMessage; }
    bool hasRetry() const { return m_hasRetry; }
    QString toastMessage() const { return m_toastMessage; }
    QVariantList recentNotes() const { return m_recentNotes; }
    bool autosavePaused() const { return m_autosavePaused; }
    void setAutosavePaused(bool paused);

    Q_INVOKABLE void onTextEdited(const QString &text);
    Q_INVOKABLE bool saveNow();
    Q_INVOKABLE void newNote();
    Q_INVOKABLE void requestOpenExternal();
    Q_INVOKABLE void confirmExternalReplace(const QString &content);
    Q_INVOKABLE void openFilePath(const QString &localPath);
    Q_INVOKABLE void refreshRecentNotes();
    Q_INVOKABLE void openRecentNote(const QString &fileName);
    Q_INVOKABLE void dismissError();
    Q_INVOKABLE void retryLastAction();
    Q_INVOKABLE void copyDraft() { copyAll(m_currentText); }
    Q_INVOKABLE void copyAll(const QString &text);
    Q_INVOKABLE void copyCurrentFilePath();

    Q_INVOKABLE QVariantMap indentEdit(const QString &text, int selStart, int selEnd, bool outdent) const;
    Q_INVOKABLE QVariantMap enterEdit(const QString &text, int selStart, int selEnd) const;
    Q_INVOKABLE QVariantList findMatches(const QString &text, const QString &query, bool caseSensitive) const;
    Q_INVOKABLE QString rawText(QObject *quickDoc) const;
    Q_INVOKABLE void replaceUndoable(QObject *quickDoc, const QString &text);
    Q_INVOKABLE void applyEditUndoable(QObject *quickDoc, int from, int to, const QString &replacement);

signals:
    void leavingNote();
    void conflictChanged();
    void folderChanged();
    void currentFileNameChanged();
    void currentFilePathChanged();
    void saveStateChanged();
    void dirtyChanged();
    void errorMessageChanged();
    void hasRetryChanged();
    void toastMessageChanged();
    void recentNotesChanged();
    void autosavePausedChanged();

    void resetEditorRequested(const QString &text);
    void replaceEditorRequested(const QString &text);
    void loadExistingNoteRequested(const QString &text);
    void confirmReplaceRequested(const QString &fileName, const QString &content);

private:
    enum class RetryAction {
        None,
        Save,
        NewNote,
        OpenRecentNote,
        OpenFilePath,
        CopyCurrentFilePath,
    };

    enum class Pick { None, Open, Import, Replace, Copy, Folder };
    void pick(Pick action);
    void switchFolder(const QString &path);
    void loadRevision(const NoteStore::ReadResult &result);
    void setConflict(bool value);
    void handleFileSelected(const QString &localPath);
    void recomputeState();
    void setCurrentFile(const QString &fileName, const QString &filePath);
    void setExternalFile(const QString &filePath, bool exists);
    void setError(const QString &message, bool canRetry, RetryAction action = RetryAction::None, const QString &arg = {});
    void showToast(const QString &message);
    static QVariantMap editResultToMap(const EditorHelper::EditResult &res);
    static QString formatDateLabel(qint64 modifiedMs);

    NoteStore *m_store = nullptr;
    FilePicker *m_picker = nullptr;

    Pick m_pick = Pick::None;
    QString m_pickPath;
    bool m_conflict = false;
    bool m_searching = false;
    bool m_hasNotes = false;
    bool m_bom = false;
    QString m_newline = "\n";
    NoteStore::Revision m_revision;
    QString m_query;
    QHash<QString, QVariantMap> m_positions;
    std::shared_ptr<std::atomic_bool> m_cancel;
    QSettings m_settings{QSettings::IniFormat, QSettings::UserScope, "scratch-pad", "settings"};
    QString m_currentText;
    QString m_savedText;
    QString m_currentFileName;
    QString m_currentFilePath;
    QString m_externalFilePath;
    bool m_externalFileExists = false;
    QString m_saveState = QStringLiteral("fresh");
    bool m_dirty = false;

    QString m_errorMessage;
    bool m_hasRetry = false;
    RetryAction m_retryAction = RetryAction::None;
    QString m_retryArg;

    QString m_toastMessage;
    QVariantList m_recentNotes;
    bool m_autosavePaused = false;

    QTimer m_idleTimer;
    QTimer m_toastTimer;
};
