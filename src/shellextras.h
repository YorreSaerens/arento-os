#pragma once
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QWidget>

class QLabel;
class QTimer;
class QHBoxLayout;
class QVBoxLayout;

namespace ShellExtras {

// Folders next to the power button of Start: setting id and name, in the order of Windows
struct FooterFolder {
    QString id;
    QString name;
    QString glyph;
};
QList<FooterFolder> footerFolders();
QString footerFolderPath(const QString &id); // empty for "settings"

// Dutch group for the freedesktop categories of an app ("Network;WebBrowser;" is Internet)
QString appCategory(const QString &categories);

// Hibernation needs swap space and a kernel that offers it
bool canHibernate(const QString &powerStates, const QString &swaps);
bool canHibernate();

QWidget *screenSaverCard(QWidget *parent);
QWidget *lockScreenCards(QWidget *parent);
QWidget *startFolderCards(QWidget *parent);

} // namespace ShellExtras

// Screen saver: shown after a while without input, gone with the first key or movement
class ScreenSaverWindow : public QWidget
{
    Q_OBJECT
public:
    explicit ScreenSaverWindow(QWidget *parent = nullptr);
    // minutes 0 = never; an inhibitor (video, presentation) keeps it away
    static bool isDue(qint64 idleMs, int minutes, bool inhibited, bool locked);
    void update(qint64 idleMs, bool inhibited, bool locked);

protected:
    void paintEvent(QPaintEvent *e) override;
    bool event(QEvent *e) override;

private:
    void step();

    struct Bubble { QPointF pos; QPointF speed; double radius; QColor color; };
    QList<Bubble> m_bubbles;
    QString m_mode;
    QTimer *m_timer = nullptr;
    QPoint m_cursor;
};

// Bottom of the lock screen: what plays, with buttons, and which apps have notifications
class LockInfoPanel : public QWidget
{
    Q_OBJECT
public:
    explicit LockInfoPanel(QWidget *parent = nullptr);
    void setNotifications(const QStringList &apps); // one entry for each notification
    static QString notificationText(const QStringList &apps);
    void refresh();

private:
    void showMedia(const QString &service);

    QLabel *m_notifications = nullptr;
    QWidget *m_media = nullptr;
    QLabel *m_track = nullptr;
    QString m_service;
};
