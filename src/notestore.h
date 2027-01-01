#pragma once

#include <QDate>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QString>
#include <atomic>
#include <optional>

class NoteStore : public QObject {
    Q_OBJECT

public:
    static constexpr qint64 MaxBytes = 10 * 1024 * 1024;
    struct Revision {
        quint64 device = 0, inode = 0;
        qint64 seconds = 0, nanos = 0, size = 0;
        bool operator==(const Revision &) const = default;
    };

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
        Revision revision{};
        bool conflict = false;
    };

    struct ReadResult {
        bool ok = false;
        QString text;
        QString error;
        Revision revision{};
        QString newline = QStringLiteral("\n");
        bool bom = false;
    };

    explicit NoteStore(const QString &scratchDir = {}, QObject *parent = nullptr);
    ~NoteStore() override = default;

    QString scratchDir() const;
    static QString defaultDirectory();
    bool chooseDirectory(const QString &path, QString *error);
    static Revision revisionOf(const QString &path);

    static QString slugFromText(const QString &text, const QDate &date = QDate::currentDate());
    static QDate datePrefixFromFileName(const QString &fileName);
    static bool isValidNoteFileName(const QString &fileName);

    SaveResult saveNote(const QString &text,
                        const QString &currentFileName,
                        const QDate &today = QDate::currentDate(),
                        std::optional<Revision> expected = std::nullopt);
    SaveResult saveExternalFile(const QString &localPath, const QString &text,
                                std::optional<Revision> expected = std::nullopt,
                                const QString &newline = QStringLiteral("\n"),
                                bool bom = false, bool exportOnly = false);

    QList<RecentNote> listRecentNotes(const std::atomic_bool *cancel = nullptr) const;
    ReadResult readNoteFile(const QString &fileName) const;
    ReadResult readExternalFile(const QString &localPath) const;

private:
    QString m_scratchDir;
    mutable QMutex m_mutex;
};
