#pragma once

#include "filepicker.h"

#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QPointer>
#include <QString>
#include <QVariantMap>

// Asynchronous xdg-desktop-portal FileChooser implementation over D-Bus
// (routing through Omarchy 4.6's Folio chooser). Patterned on Omacut's
// PortalFilePicker to handle mid-dialog portal restarts cleanly.
class PortalFilePicker : public FilePicker {
    Q_OBJECT

public:
    explicit PortalFilePicker(QObject *parent = nullptr);
    ~PortalFilePicker() override;

    void openTextFile() override;
    void saveCopy() override;
    void chooseFolder() override;

private slots:
    void onOpenFileReply(QDBusPendingCallWatcher *watcher);
    void onPortalResponse(uint response, const QVariantMap &results);
    void onPortalOwnerChanged(const QString &serviceName, const QString &oldOwner, const QString &newOwner);

private:
    void request(const QString &title, bool save, bool folder);
    void cleanupRequest();
    bool subscribeToRequest(const QString &objectPath);
    void unsubscribeFromRequest();

    bool m_inFlight = false;
    QString m_requestPath;
    QPointer<QDBusPendingCallWatcher> m_pendingCall;
    QDBusServiceWatcher m_portalWatcher;
};
