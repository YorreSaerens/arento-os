#pragma once
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <QMap>
#include <QPair>
#include <QTime>

struct ActiveNotification {
    uint id = 0;
    quint64 generation = 0;
    QString appName;
    QString summary;
    QString body;
    QStringList actions;      // key, label, key, label, ...
    QString icon;             // icon name or path
    QString desktopEntry;     // "firefox-esr" (without .desktop)
    bool resident = false;    // stays after one of its buttons was used
};

// Full Freedesktop org.freedesktop.Notifications 1.2 Server
// Supports replacesId updates, CloseNotification, ActionInvoked, Do Not Disturb & per-app mute.
class DbusNotificationServer : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    explicit DbusNotificationServer(QObject *parent = nullptr);
    bool registerService();

    int activeCount() const { return m_active.size(); }
    QStringList activeApps() const // one name for each notification
    {
        QStringList out;
        for (const ActiveNotification &n : m_active)
            out << n.appName;
        return out;
    }
    // Empty (id 0) when the notification is gone
    ActiveNotification notification(uint id) const { return m_active.value(id); }
    // The buttons of a notification: key and label, without the "default" action (a click on the text)
    static QList<QPair<QString, QString>> buttons(const ActiveNotification &n);
    void invokeAction(uint id, const QString &actionKey);
    void dismissNotification(uint id);
    void clearAll();
    static void setAppMuted(const QString &appName, bool muted);
    static bool isAppMuted(const QString &appName);
    // Apps that sent a notification before, newest last (Instellingen > Meldingen)
    static QStringList seenApps();
    // Own quiet hours; the same start and end hour means the whole day
    static bool isDndScheduleActive(const QTime &now = QTime::currentTime());

public slots:
    QStringList GetCapabilities() const;
    QString GetServerInformation(QString &vendor, QString &version, QString &specVersion) const;
    uint Notify(const QString &appName, uint replacesId, const QString &appIcon,
                const QString &summary, const QString &body, const QStringList &actions,
                const QVariantMap &hints, int expireTimeout);
    void CloseNotification(uint id);

signals:
    void notificationReceived(const QString &appName, const QString &summary, const QString &body);
    void notificationPresented(uint id, const QString &appName, const QString &summary, const QString &body, int expireMs);
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &actionKey);

private:
    static void rememberApp(const QString &appName);

    uint m_nextId = 1;
    quint64 m_nextGen = 1;
    QMap<uint, ActiveNotification> m_active;
};
