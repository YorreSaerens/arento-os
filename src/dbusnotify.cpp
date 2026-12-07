#include "dbusnotify.h"
#include <QDBusConnection>
#include <QSettings>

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

#ifndef ARENTO_VERSION
#define ARENTO_VERSION "0.0.0-dev"
#endif

QStringList DbusNotificationServer::GetCapabilities() const
{
    return {"body", "actions", "persistence", "icon-static"};
}

QString DbusNotificationServer::GetServerInformation(QString &vendor, QString &version, QString &specVersion) const
{
    vendor = "Arento OS";
    version = QStringLiteral(ARENTO_VERSION);
    specVersion = "1.2";
    return "Arento Notifications";
}

void DbusNotificationServer::setAppMuted(const QString &appName, bool muted)
{
    QSettings s("Arento", "ArentoOS");
    QStringList list = s.value("notifications/mutedApps").toStringList();
    const QString key = appName.trimmed().toLower();
    if (muted && !list.contains(key)) list.append(key);
    else if (!muted) list.removeAll(key);
    s.setValue("notifications/mutedApps", list);
}

bool DbusNotificationServer::isAppMuted(const QString &appName)
{
    const QStringList list = QSettings("Arento", "ArentoOS").value("notifications/mutedApps").toStringList();
    return list.contains(appName.trimmed().toLower());
}

uint DbusNotificationServer::Notify(const QString &appName, uint replacesId, const QString &,
                                    const QString &summary, const QString &body, const QStringList &actions,
                                    const QVariantMap &, int)
{
    const QString resolvedApp = appName.isEmpty() ? "Systeem" : appName;
    const QString title = summary.isEmpty() ? resolvedApp : summary;

    uint id = 0;
    if (replacesId > 0 && m_active.contains(replacesId)) {
        id = replacesId;
    } else {
        id = m_nextId++;
    }

    m_active.insert(id, {id, resolvedApp, title, body, actions});

    const bool dnd = QSettings("Arento", "ArentoOS").value("notifications/dnd", false).toBool()
                  || isDndScheduleActive();
    if (!dnd && !isAppMuted(resolvedApp)) {
        emit notificationReceived(resolvedApp, title, body);
    }
    return id;
}

bool DbusNotificationServer::isDndScheduleActive(const QTime &now)
{
    QSettings cfg("Arento", "ArentoOS");
    if (!cfg.value("notifications/dndSchedule", false).toBool())
        return false;
    const int startH = cfg.value("notifications/dndStartHour", 23).toInt();
    const int endH   = cfg.value("notifications/dndEndHour", 7).toInt();
    const int h = now.hour();
    if (startH > endH)
        return (h >= startH || h < endH);
    return (h >= startH && h < endH);
}

void DbusNotificationServer::CloseNotification(uint id)
{
    if (m_active.remove(id) > 0)
        emit NotificationClosed(id, 3);
}

void DbusNotificationServer::invokeAction(uint id, const QString &actionKey)
{
    if (m_active.contains(id))
        emit ActionInvoked(id, actionKey);
}
