#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonValue>
#include <QLocale>
#include <QReadWriteLock>
#include <QTimer>
#include <QTranslator>

// Follows the language picked under Omarchy's Setup > Region > Language.
// Catalogs are flat JSON objects from English source text to translation, one
// per Omarchy language code (i18n/da.json, i18n/pt-BR.json), so QML keeps plain
// qsTr("Save") and C++ keeps tr("Save").
class Translator : public QTranslator {
    Q_OBJECT
    Q_PROPERTY(QString language READ language NOTIFY changed)
    Q_PROPERTY(bool rtl READ rtl NOTIFY changed)
    Q_PROPERTY(Qt::LayoutDirection layoutDirection READ layoutDirection NOTIFY changed)

public:
    explicit Translator(const QString &languageFile = {},
                        const QString &catalogDirectory = QStringLiteral(":/i18n"),
                        QObject *parent = nullptr);
    ~Translator() override;

    QString language() const;
    bool rtl() const;
    Qt::LayoutDirection layoutDirection() const;
    bool isEmpty() const override;
    QString translate(const char *context, const char *sourceText, const char *disambiguation = nullptr,
                      int n = -1) const override;

    static QString readLanguage(const QString &path);
    static QString pluralCategory(const QString &language, long long count);
    static QLocale formatLocale(const QString &language);

signals:
    void changed();

private:
    void reload();

    QString m_languageFile;
    QString m_catalogDirectory;
    struct Entry {
        QJsonValue value;
        QString language;
    };

    mutable QReadWriteLock m_lock;
    QString m_language;
    Qt::LayoutDirection m_layoutDirection = Qt::LeftToRight;
    QHash<QString, Entry> m_strings;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};
