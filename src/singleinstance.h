#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>

// Keeps a single interactive GUI instance per user session using a local Unix
// socket. Second launches ask the running window to raise (and optionally open
// a file argument). Disabled automatically under offscreen tests and
// OMARCHY_LOOK_SCREENSHOT.
class SingleInstance : public QObject {
    Q_OBJECT

public:
    explicit SingleInstance(const QString &serverName = {}, QObject *parent = nullptr);
    ~SingleInstance() override;

    QString serverName() const { return m_serverName; }

    bool notifyExisting(const QString &filePath = {});
    bool listen();

    static bool isDisabledByEnvironment();

signals:
    void activationRequested(const QString &filePath);

private slots:
    void onNewConnection();

private:
    QString m_serverName;
    QLocalServer m_server;
};
