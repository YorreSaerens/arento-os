#pragma once
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class DbusNotificationServer : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    explicit DbusNotificationServer(QObject *parent = nullptr);
    bool registerService();

public slots:
    QStringList GetCapabilities() const;
    QString GetServerInformation(QString &vendor, QString &version, QString &specVersion) const;
    uint Notify(const QString &appName, uint replacesId, const QString &appIcon,
                const QString &summary, const QString &body, const QStringList &actions,
                const QVariantMap &hints, int expireTimeout);
    void CloseNotification(uint id);

signals:
    void notificationReceived(const QString &appName, const QString &summary, const QString &body);
    void NotificationClosed(uint id, uint reason);

private:
    uint m_nextId = 1;
};
