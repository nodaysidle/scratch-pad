#include "singleinstance.h"

#include <QDir>
#include <QGuiApplication>
#include <QLocalSocket>
#include <QStandardPaths>

namespace {

QString defaultServerName() {
    const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!runtimeDir.isEmpty() && QDir(runtimeDir).exists())
        return runtimeDir + QStringLiteral("/scratch-pad.sock");
    const QString user = qEnvironmentVariable("USER", QStringLiteral("default"));
    return QStringLiteral("scratch-pad-%1").arg(user);
}

} // namespace

SingleInstance::SingleInstance(const QString &serverName, QObject *parent)
    : QObject(parent),
      m_serverName(serverName.isEmpty() ? defaultServerName() : serverName) {
    connect(&m_server, &QLocalServer::newConnection, this, &SingleInstance::onNewConnection);
}

SingleInstance::~SingleInstance() {
    if (m_server.isListening())
        m_server.close();
}

bool SingleInstance::isDisabledByEnvironment() {
    if (!qEnvironmentVariableIsEmpty("OMARCHY_LOOK_SCREENSHOT"))
        return true;
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen"))
        return true;
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        return true;
    return false;
}

bool SingleInstance::notifyExisting(const QString &filePath) {
    QLocalSocket socket;
    socket.connectToServer(m_serverName, QIODevice::WriteOnly);
    if (!socket.waitForConnected(250))
        return false;

    QString cleanPath = filePath;
    cleanPath.replace(QLatin1Char('\r'), QString());
    cleanPath.replace(QLatin1Char('\n'), QString());

    QByteArray payload = "ACTIVATE";
    if (!cleanPath.isEmpty()) {
        payload.append('\t');
        payload.append(cleanPath.toUtf8());
    }
    payload.append('\n');

    socket.write(payload);
    socket.flush();
    socket.waitForBytesWritten(250);
    socket.disconnectFromServer();
    return true;
}

bool SingleInstance::listen() {
    if (m_server.isListening())
        return true;
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    if (m_server.listen(m_serverName))
        return true;

    if (m_server.serverError() == QAbstractSocket::AddressInUseError) {
        // Only remove the socket if no live instance answers on it.
        QLocalSocket probe;
        probe.connectToServer(m_serverName, QIODevice::WriteOnly);
        if (probe.waitForConnected(150)) {
            probe.disconnectFromServer();
            return false;
        }
        QLocalServer::removeServer(m_serverName);
        return m_server.listen(m_serverName);
    }
    return false;
}

void SingleInstance::onNewConnection() {
    while (QLocalSocket *client = m_server.nextPendingConnection()) {
        auto *buffer = new QByteArray();
        connect(client, &QLocalSocket::readyRead, this, [this, client, buffer] {
            if (buffer->size() < 8192)
                buffer->append(client->read(8192 - buffer->size()));
            const qsizetype newline = buffer->indexOf('\n');
            if (newline < 0)
                return;
            const QByteArray line = buffer->left(newline);
            if (line.startsWith("ACTIVATE")) {
                QString filePath;
                const qsizetype tab = line.indexOf('\t');
                if (tab >= 0)
                    filePath = QString::fromUtf8(line.mid(tab + 1));
                emit activationRequested(filePath);
            }
            client->disconnectFromServer();
        });
        connect(client, &QLocalSocket::disconnected, client, [client, buffer] {
            delete buffer;
            client->deleteLater();
        });
    }
}
