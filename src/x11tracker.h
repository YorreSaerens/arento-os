#pragma once
#include <QObject>
#include <QList>
#include <QString>
#include <QPixmap>
#include <QRect>

struct ExternalWindow
{
    unsigned long xid = 0;
    QString title;
    QString wmClass;
    QString mappedAppId; // "browser", "terminal", or empty for other/Wine apps
    QRect geometry;      // Global screen-space geometry (used for per-monitor taskbar filtering)
    bool minimized = false;
    bool demandsAttention = false;

    bool operator==(const ExternalWindow &o) const
    {
        return xid == o.xid && title == o.title && wmClass == o.wmClass
            && geometry == o.geometry
            && minimized == o.minimized && demandsAttention == o.demandsAttention;
    }
};

class X11WindowTracker : public QObject
{
    Q_OBJECT
public:
    explicit X11WindowTracker(QObject *parent = nullptr);
    ~X11WindowTracker() override;

    void toggleWindow(unsigned long xid);
    void activateWindow(unsigned long xid);
    void minimizeWindow(unsigned long xid);
    void closeWindow(unsigned long xid) const;
    void minimizeAll();
    void snapWindow(unsigned long xid, const QRect &targetRect) const;
    QPixmap captureWindowThumbnail(unsigned long xid, const QSize &maxSize = QSize(220, 130)) const;
    unsigned long activeWindowXid() const { return m_lastActive; }
    QList<ExternalWindow> windows() const { return m_lastWindows; }
    // True when xid is a tracked (taskbar-eligible) external client window
    bool isTrackedWindow(unsigned long xid) const;

signals:
    void windowsChanged(const QList<ExternalWindow> &windows, unsigned long activeXid);

private:
    void poll();

    struct Impl;
    Impl *d;
    QList<ExternalWindow> m_lastWindows;
    unsigned long m_lastActive = 0;
};
