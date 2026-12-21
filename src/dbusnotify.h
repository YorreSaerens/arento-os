#pragma once
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <QMap>
#include <QTime>

struct ActiveNotification {
    uint id = 0;
    quint64 generation = 0;
    QString appName;
    QString summary;
    QString body;
    QStringList actions;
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
