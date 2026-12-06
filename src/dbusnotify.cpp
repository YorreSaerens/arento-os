#include "dbusnotify.h"
#include <QDBusConnection>

DbusNotificationServer::DbusNotificationServer(QObject *parent)
    : QObject(parent)
{
}

bool DbusNotificationServer::registerService()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    bus.registerObject("/org/freedesktop/Notifications", this,
                       QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
    return bus.registerService("org.freedesktop.Notifications");
}

QStringList DbusNotificationServer::GetCapabilities() const
{
    return {"body", "persistence"};
}

QString DbusNotificationServer::GetServerInformation(QString &vendor, QString &version, QString &specVersion) const
{
    vendor = "Arento OS";
    version = "1.0";
    specVersion = "1.2";
    return "Arento Notifications";
}

uint DbusNotificationServer::Notify(const QString &appName, uint replacesId, const QString &,
                                    const QString &summary, const QString &body, const QStringList &,
                                    const QVariantMap &, int)
{
    const uint id = replacesId ? replacesId : m_nextId++;
    const QString title = summary.isEmpty() ? (appName.isEmpty() ? "Melding" : appName) : summary;
    emit notificationReceived(appName.isEmpty() ? "Systeem" : appName, title, body);
    return id;
}

void DbusNotificationServer::CloseNotification(uint id)
{
    emit NotificationClosed(id, 3);
}
