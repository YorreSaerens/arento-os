#include "snihost.h"
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QCoreApplication>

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

    auto *watcher = new QDBusServiceWatcher(this);
    watcher->setConnection(bus);
    watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, &SniHost::onServiceUnregistered);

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

SniTrayItem SniHost::probeItem(const QString &service, const QString &path)
{
    SniTrayItem item;
    item.service = service;
    item.objectPath = path;
    item.title = service;

    QDBusInterface iface(service, path, "org.kde.StatusNotifierItem", QDBusConnection::sessionBus());
    if (iface.isValid()) {
        const QVariant t = iface.property("Title");
        if (t.isValid() && !t.toString().isEmpty()) item.title = t.toString();
        const QVariant ic = iface.property("IconName");
        if (ic.isValid() && !ic.toString().isEmpty()) item.iconName = ic.toString();
    }
    return item;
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

    m_items.append(probeItem(svc, path));
    emit StatusNotifierItemRegistered(svc + path);
    emit itemsChanged();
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
    if (removed)
        emit itemsChanged();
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
