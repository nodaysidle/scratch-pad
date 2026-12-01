#pragma once

#include <QDate>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QString>

class NoteStore : public QObject {
    Q_OBJECT

public:
    struct RecentNote {
        QString fileName;
        QString filePath;
        QString title;
        QString snippet;
        qint64 modifiedMs = 0;
    };

    struct SaveResult {
        bool ok = false;
        QString fileName;
        QString filePath;
        QString error;
    };

    struct ReadResult {
        bool ok = false;
        QString text;
        QString error;
    };

    explicit NoteStore(const QString &scratchDir = {}, QObject *parent = nullptr);
    ~NoteStore() override = default;

    QString scratchDir() const;

    static QString slugFromText(const QString &text, const QDate &date = QDate::currentDate());
    static QDate datePrefixFromFileName(const QString &fileName);
    static bool isValidNoteFileName(const QString &fileName);

    SaveResult saveNote(const QString &text,
                        const QString &currentFileName,
                        const QDate &today = QDate::currentDate());
    SaveResult saveExternalFile(const QString &localPath, const QString &text);

    QList<RecentNote> listRecentNotes() const;
    ReadResult readNoteFile(const QString &fileName) const;
    ReadResult readExternalFile(const QString &localPath) const;

private:
    QString m_scratchDir;
    mutable QMutex m_mutex;
};
