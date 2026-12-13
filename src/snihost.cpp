#include "snihost.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QCoreApplication>
#include <QVariantMap>

SniHost::SniHost(QObject *parent)
    : QObject(parent)
{
}

bool SniHost::registerService()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;

    const bool ok = bus.registerService("org.kde.StatusNotifierWatcher")
                 && bus.registerObject("/StatusNotifierWatcher", this,
                        QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals);

    // Also register ourselves as a StatusNotifierHost
    const QString hostName = QString("org.kde.StatusNotifierHost-%1").arg(QCoreApplication::applicationPid());
    bus.registerService(hostName);

    if (!m_watcher) {
        m_watcher = new QDBusServiceWatcher(this);
        m_watcher->setConnection(bus);
        m_watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
        connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, &SniHost::onServiceUnregistered);
    }

    m_registered = ok;
    if (ok)
        emit StatusNotifierHostRegistered();
    return ok;
}

QStringList SniHost::registeredItems() const
{
    QStringList out;
    for (const auto &it : m_items)
        out << (it.service + it.objectPath);
    return out;
}

void SniHost::probeItemAsync(const QString &service, const QString &path)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;

    QDBusMessage msg = QDBusMessage::createMethodCall(
        service, path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
    msg << QStringLiteral("org.kde.StatusNotifierItem");

    QDBusPendingCall call = bus.asyncCall(msg, 3000);
    auto *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, service, path](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QVariantMap> reply = *w;
        if (!reply.isValid())
            return;
        const QVariantMap props = reply.value();
        const QString title = props.value(QStringLiteral("Title")).toString();
        const QString iconName = props.value(QStringLiteral("IconName")).toString();
        for (auto &it : m_items) {
            if (it.service == service && it.objectPath == path) {
                bool changed = false;
                if (!title.isEmpty() && it.title != title) {
                    it.title = title;
                    changed = true;
                }
                if (!iconName.isEmpty() && it.iconName != iconName) {
                    it.iconName = iconName;
                    changed = true;
                }
                if (changed)
                    emit itemsChanged();
                break;
            }
        }
    });
}

void SniHost::RegisterStatusNotifierItem(const QString &serviceOrPath)
{
    QString svc = serviceOrPath;
    QString path = "/StatusNotifierItem";
    if (serviceOrPath.startsWith('/')) {
        path = serviceOrPath;
        svc = calledFromDBus() ? message().service() : QString("local.item");
    }
    if (svc.isEmpty())
        return;

    for (const auto &existing : m_items) {
        if (existing.service == svc && existing.objectPath == path)
            return;
    }

    SniTrayItem item;
    item.service = svc;
    item.objectPath = path;
    item.title = svc;
    m_items.append(item);
    if (m_watcher)
        m_watcher->addWatchedService(svc);

    emit StatusNotifierItemRegistered(svc + path);
    emit itemsChanged();
    // Probe Title/IconName asynchronously after replying so synchronous D-Bus clients cannot deadlock.
    probeItemAsync(svc, path);
}

void SniHost::RegisterStatusNotifierHost(const QString &)
{
    emit StatusNotifierHostRegistered();
}

void SniHost::onServiceUnregistered(const QString &service)
{
    bool removed = false;
    for (int i = m_items.size() - 1; i >= 0; --i) {
        if (m_items[i].service == service) {
            const QString id = m_items[i].service + m_items[i].objectPath;
            m_items.removeAt(i);
            emit StatusNotifierItemUnregistered(id);
            removed = true;
        }
    }
    if (removed) {
        if (m_watcher)
            m_watcher->removeWatchedService(service);
        emit itemsChanged();
    }
}

void SniHost::activateItem(const QString &service, const QString &path, int x, int y)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(service, path, "org.kde.StatusNotifierItem", "Activate");
    msg << x << y;
    QDBusConnection::sessionBus().asyncCall(msg);
}

void SniHost::contextMenuItem(const QString &service, const QString &path, int x, int y)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(service, path, "org.kde.StatusNotifierItem", "ContextMenu");
    msg << x << y;
    QDBusConnection::sessionBus().asyncCall(msg);
}
