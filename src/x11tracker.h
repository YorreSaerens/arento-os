#pragma once
#include <QObject>
#include <QList>
#include <QString>

struct ExternalWindow
{
    unsigned long xid = 0;
    QString title;
    QString wmClass;
    QString mappedAppId; // "browser", "terminal", or empty for other/Wine apps
    bool minimized = false;

    bool operator==(const ExternalWindow &o) const
    {
        return xid == o.xid && title == o.title && wmClass == o.wmClass && minimized == o.minimized;
    }
};

class X11WindowTracker : public QObject
{
    Q_OBJECT
public:
    explicit X11WindowTracker(QObject *parent = nullptr);
    ~X11WindowTracker() override;

    void toggleWindow(unsigned long xid);
    void minimizeAll();

signals:
    void windowsChanged(const QList<ExternalWindow> &windows, unsigned long activeXid);

private:
    void poll();

    struct Impl;
    Impl *d;
    QList<ExternalWindow> m_lastWindows;
    unsigned long m_lastActive = 0;
};
