#include "dbusnotify.h"
#include <QDBusConnection>
#include <QPointer>
#include <QSettings>
#include <QTimer>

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
    return {"body", "persistence", "icon-static"};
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

QStringList DbusNotificationServer::seenApps()
{
    return QSettings("Arento", "ArentoOS").value("notifications/seenApps").toStringList();
}

void DbusNotificationServer::rememberApp(const QString &appName)
{
    // Any program can send any name: keep the list and its lines short
    const QString name = appName.simplified().left(64);
    QStringList apps = seenApps();
    if (name.isEmpty() || apps.contains(name, Qt::CaseInsensitive))
        return;
    apps << name;
    while (apps.size() > 50)
        apps.removeFirst();
    QSettings("Arento", "ArentoOS").setValue("notifications/seenApps", apps);
}

uint DbusNotificationServer::Notify(const QString &appName, uint replacesId, const QString &,
                                    const QString &summary, const QString &body, const QStringList &actions,
                                    const QVariantMap &, int expireTimeout)
{
    const QString resolvedApp = appName.isEmpty() ? "Systeem" : appName;
    const QString title = summary.isEmpty() ? resolvedApp : summary;
    rememberApp(resolvedApp);

    uint id = 0;
    if (replacesId > 0 && m_active.contains(replacesId)) {
        id = replacesId;
    } else {
        id = m_nextId++;
    }

    // Bound m_active to prevent unbounded memory growth
    constexpr int kMaxActive = 200;
    while (m_active.size() >= kMaxActive && !m_active.contains(id)) {
        const uint oldest = m_active.firstKey();
        m_active.remove(oldest);
        emit NotificationClosed(oldest, 1);
    }

    const quint64 gen = m_nextGen++;
    m_active.insert(id, {id, gen, resolvedApp, title, body, actions});

    // Honor expireTimeout (ms; -1 = server default 10s, 0 = never expire)
    const int effectiveMs = (expireTimeout < 0) ? 10000 : expireTimeout;
    if (effectiveMs > 0) {
        const int clampedMs = qBound(500, effectiveMs, 300000);
        QPointer<DbusNotificationServer> self(this);
        QTimer::singleShot(clampedMs, this, [self, id, gen] {
            if (!self) return;
            auto it = self->m_active.find(id);
            if (it != self->m_active.end() && it->generation == gen) {
                self->m_active.erase(it);
                emit self->NotificationClosed(id, 1); // 1 = expired
            }
        });
    }

    QSettings cfg("Arento", "ArentoOS");
    const bool enabled = cfg.value("notifications/enabled", true).toBool();
    const bool dnd = cfg.value("notifications/dnd", false).toBool()
                  || isDndScheduleActive();
    if (enabled && !dnd && !isAppMuted(resolvedApp)) {
        emit notificationReceived(resolvedApp, title, body);
        emit notificationPresented(id, resolvedApp, title, body, effectiveMs);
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
    if (startH >= endH)
        return (h >= startH || h < endH);
    return (h >= startH && h < endH);
}

void DbusNotificationServer::CloseNotification(uint id)
{
    if (m_active.remove(id) > 0)
        emit NotificationClosed(id, 3);
}

void DbusNotificationServer::dismissNotification(uint id)
{
    if (m_active.remove(id) > 0)
        emit NotificationClosed(id, 2); // 2 = dismissed by user
}

void DbusNotificationServer::clearAll()
{
    const QList<uint> ids = m_active.keys();
    m_active.clear();
    for (uint id : ids)
        emit NotificationClosed(id, 2);
}

void DbusNotificationServer::invokeAction(uint id, const QString &actionKey)
{
    if (m_active.contains(id))
        emit ActionInvoked(id, actionKey);
}
