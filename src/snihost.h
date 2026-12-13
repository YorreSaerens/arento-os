#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <QList>
#include <QDBusContext>

class QDBusServiceWatcher;

struct SniTrayItem {
    QString service;    // e.g. ":1.84" or "org.kde.StatusNotifierItem-1234-1"
    QString objectPath; // e.g. "/StatusNotifierItem"
    QString title;
    QString iconName;
};

// Native C++ D-Bus StatusNotifierWatcher & Host (org.kde.StatusNotifierWatcher)
// Allows external Linux apps (Discord, Steam, Nextcloud, KDE Connect, Telegram, OBS)
// to show live clickable icons in the Arento OS system tray!
class SniHost : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ registeredItems)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ isHostRegistered)
    Q_PROPERTY(int ProtocolVersion READ protocolVersion)

public:
    explicit SniHost(QObject *parent = nullptr);
    bool registerService();
    QList<SniTrayItem> items() const { return m_items; }
    void activateItem(const QString &service, const QString &path, int x, int y);
    void contextMenuItem(const QString &service, const QString &path, int x, int y);

    QStringList registeredItems() const;
    bool isHostRegistered() const { return m_registered; }
    int protocolVersion() const { return 0; }

public slots:
    void RegisterStatusNotifierItem(const QString &serviceOrPath);
    void RegisterStatusNotifierHost(const QString &service);

signals:
    void StatusNotifierItemRegistered(const QString &service);
    void StatusNotifierItemUnregistered(const QString &service);
    void StatusNotifierHostRegistered();
    void itemsChanged();

private:
    void onServiceUnregistered(const QString &service);
    void probeItemAsync(const QString &service, const QString &path);

    QList<SniTrayItem> m_items;
    QDBusServiceWatcher *m_watcher = nullptr;
    bool m_registered = false;
};
