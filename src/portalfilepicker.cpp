// Portal file chooser patterned on Omacut (MIT, David Heinemeier Hansson).
#include "portalfilepicker.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingReply>
#include <QList>
#include <QRandomGenerator>
#include <QUrl>

namespace PortalDbus {

struct FilterRule {
    quint32 type = 0; // 0 = glob pattern, 1 = MIME type
    QString pattern;
};

struct Filter {
    QString name;
    QList<FilterRule> rules;
};

QDBusArgument &operator<<(QDBusArgument &arg, const FilterRule &rule) {
    arg.beginStructure();
    arg << rule.type << rule.pattern;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, FilterRule &rule) {
    arg.beginStructure();
    arg >> rule.type >> rule.pattern;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const Filter &filter) {
    arg.beginStructure();
    arg << filter.name << filter.rules;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, Filter &filter) {
    arg.beginStructure();
    arg >> filter.name >> filter.rules;
    arg.endStructure();
    return arg;
}

} // namespace PortalDbus

Q_DECLARE_METATYPE(PortalDbus::FilterRule)
Q_DECLARE_METATYPE(QList<PortalDbus::FilterRule>)
Q_DECLARE_METATYPE(PortalDbus::Filter)
Q_DECLARE_METATYPE(QList<PortalDbus::Filter>)

namespace {

constexpr auto kPortalService = "org.freedesktop.portal.Desktop";
constexpr auto kPortalPath = "/org/freedesktop/portal/desktop";
constexpr auto kFileChooserIface = "org.freedesktop.portal.FileChooser";
constexpr auto kRequestIface = "org.freedesktop.portal.Request";

void registerPortalFilterMetaTypes() {
    static const bool registered = [] {
        qDBusRegisterMetaType<PortalDbus::FilterRule>();
        qDBusRegisterMetaType<QList<PortalDbus::FilterRule>>();
        qDBusRegisterMetaType<PortalDbus::Filter>();
        qDBusRegisterMetaType<QList<PortalDbus::Filter>>();
        return true;
    }();
    Q_UNUSED(registered);
}

} // namespace

PortalFilePicker::PortalFilePicker(QObject *parent)
    : FilePicker(parent) {
    m_portalWatcher.setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
    connect(&m_portalWatcher, &QDBusServiceWatcher::serviceOwnerChanged,
            this, &PortalFilePicker::onPortalOwnerChanged);
}

PortalFilePicker::~PortalFilePicker() {
    cleanupRequest();
}

void PortalFilePicker::openTextFile() {
    request(tr("Open text file"), false, false);
}

void PortalFilePicker::saveCopy() {
    request(tr("Save a copy"), true, false);
}

void PortalFilePicker::chooseFolder() {
    request(tr("Choose notes folder"), false, true);
}

void PortalFilePicker::request(const QString &title, bool save, bool folder) {
    if (m_inFlight)
        return;

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        emit failed(QStringLiteral("Could not connect to the desktop D-Bus session."));
        return;
    }

    registerPortalFilterMetaTypes();

    const quint64 randToken = QRandomGenerator::global()->generate64();
    const QString token = QStringLiteral("scratch_pad_%1").arg(randToken, 16, 16, QLatin1Char('0'));

    QString sender = bus.baseService();
    if (sender.startsWith(QLatin1Char(':')))
        sender.remove(0, 1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    const QString predictedPath = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);

    if (!subscribeToRequest(predictedPath)) {
        emit failed(QStringLiteral("Could not subscribe to the system file dialog response."));
        return;
    }

    m_inFlight = true;
    m_portalWatcher.setConnection(bus);
    m_portalWatcher.setWatchedServices({QLatin1String(kPortalService)});

    QList<PortalDbus::Filter> filters;
    filters.append({
        QStringLiteral("Text & Markdown"),
        {
            {0, QStringLiteral("*.md")},
            {0, QStringLiteral("*.markdown")},
            {0, QStringLiteral("*.txt")},
            {1, QStringLiteral("text/markdown")},
            {1, QStringLiteral("text/plain")},
        },
    });
    filters.append({
        QStringLiteral("All files"),
        {
            {0, QStringLiteral("*")},
        },
    });

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);
    options.insert(QStringLiteral("modal"), true);
    if (save)
        options.insert("current_name", "note.md");
    else {
        options.insert("multiple", false);
        options.insert("directory", folder);
    }
    if (!folder)
        options.insert("filters", QVariant::fromValue(filters));

    QDBusMessage call = QDBusMessage::createMethodCall(
        QLatin1String(kPortalService),
        QLatin1String(kPortalPath),
        QLatin1String(kFileChooserIface),
        save ? QStringLiteral("SaveFile") : QStringLiteral("OpenFile"));
    call << QString() << title << options;

    QDBusPendingCall pending = bus.asyncCall(call);
    m_pendingCall = new QDBusPendingCallWatcher(pending, this);
    connect(m_pendingCall, &QDBusPendingCallWatcher::finished,
            this, &PortalFilePicker::onOpenFileReply);
}

void PortalFilePicker::onOpenFileReply(QDBusPendingCallWatcher *watcher) {
    if (!watcher)
        return;
    QDBusPendingReply<QDBusObjectPath> reply = *watcher;
    watcher->deleteLater();
    if (m_pendingCall == watcher)
        m_pendingCall.clear();

    if (!m_inFlight)
        return;

    if (reply.isError()) {
        const QString msg = reply.error().message().isEmpty()
                                ? reply.error().name()
                                : reply.error().message();
        cleanupRequest();
        emit failed(QStringLiteral("Could not open the system file dialog: %1").arg(msg));
        return;
    }

    const QString actualPath = reply.value().path();
    if (!actualPath.isEmpty() && actualPath != m_requestPath) {
        if (!subscribeToRequest(actualPath)) {
            cleanupRequest();
            emit failed(QStringLiteral("Could not follow the system file dialog request."));
        }
    }
}

void PortalFilePicker::onPortalResponse(uint response, const QVariantMap &results) {
    if (!m_inFlight)
        return;
    cleanupRequest();

    if (response == 1) {
        emit cancelled();
        return;
    }
    if (response != 0) {
        emit failed(QStringLiteral("The system file dialog failed to complete."));
        return;
    }

    const QStringList uris = results.value(QStringLiteral("uris")).toStringList();
    if (uris.isEmpty()) {
        emit cancelled();
        return;
    }

    const QUrl url(uris.constFirst());
    if (!url.isLocalFile()) {
        emit failed(QStringLiteral("Only local files can be opened."));
        return;
    }
    emit fileSelected(url.toLocalFile());
}

void PortalFilePicker::onPortalOwnerChanged(const QString &serviceName, const QString &, const QString &) {
    if (!m_inFlight || serviceName != QLatin1String(kPortalService))
        return;
    cleanupRequest();
    emit failed(QStringLiteral("The system file dialog closed unexpectedly."));
}

bool PortalFilePicker::subscribeToRequest(const QString &objectPath) {
    unsubscribeFromRequest();
    QDBusConnection bus = QDBusConnection::sessionBus();
    const bool ok = bus.connect(
        QLatin1String(kPortalService),
        objectPath,
        QLatin1String(kRequestIface),
        QStringLiteral("Response"),
        this,
        SLOT(onPortalResponse(uint,QVariantMap)));
    if (ok)
        m_requestPath = objectPath;
    return ok;
}

void PortalFilePicker::unsubscribeFromRequest() {
    if (m_requestPath.isEmpty())
        return;
    QDBusConnection::sessionBus().disconnect(
        QLatin1String(kPortalService),
        m_requestPath,
        QLatin1String(kRequestIface),
        QStringLiteral("Response"),
        this,
        SLOT(onPortalResponse(uint,QVariantMap)));
    m_requestPath.clear();
}

void PortalFilePicker::cleanupRequest() {
    m_inFlight = false;
    m_portalWatcher.setWatchedServices({});
    unsubscribeFromRequest();
    if (m_pendingCall) {
        m_pendingCall->disconnect(this);
        m_pendingCall->deleteLater();
        m_pendingCall.clear();
    }
}
