#pragma once
#include <QObject>
#include <QList>
#include <QString>
#include <QPixmap>
#include <QImage>
#include <QRect>
#include <QHash>

struct ExternalWindow
{
    unsigned long xid = 0;
    QString title;
    QString wmClass;
    QString mappedAppId; // "browser", "terminal", or empty for other/Wine apps
    QRect geometry;      // Global logical screen-space geometry
    QRect nativeGeometry; // Raw native X11 root-space geometry (exact mixed-DPI overlap)
    bool minimized = false;
    bool demandsAttention = false;
    int desktop = -1; // virtual desktop, counted from 0; -1 = on every desktop

    bool operator==(const ExternalWindow &o) const
    {
        return xid == o.xid && title == o.title && wmClass == o.wmClass
            && geometry == o.geometry && nativeGeometry == o.nativeGeometry
            && minimized == o.minimized && demandsAttention == o.demandsAttention && desktop == o.desktop;
    }
};

class X11WindowTracker : public QObject
{
    Q_OBJECT
public:
    explicit X11WindowTracker(QObject *parent = nullptr);
    // The built-in app ("notepad", "browser") behind a WM_CLASS or Wayland app id; empty for others
    static QString appIdForClass(const QString &windowClass);
    ~X11WindowTracker() override;

    void toggleWindow(unsigned long xid);
    void activateWindow(unsigned long xid);
    void minimizeWindow(unsigned long xid);
    void closeWindow(unsigned long xid) const;
    // Ends the connection of the program with X11, like "Taak beëindigen": unsaved work is lost
    void killWindow(unsigned long xid) const;
    void minimizeAll();
    void setShowingDesktop(bool show);
    // snapped: fills a part of the screen (square corners); false for a free position
    void snapWindow(unsigned long xid, const QRect &targetRect, bool snapped = true) const;
    // The window with its title bar and borders, in global logical pixels
    QRect frameGeometry(unsigned long xid) const;
    // Drops the maximized state: the window manager puts the earlier size back
    void unmaximizeWindow(unsigned long xid) const;
    // Live preview of an app window. A window that cannot be grabbed right now (minimized)
    // returns the last preview taken while it was visible, or an empty pixmap.
    QPixmap captureWindowThumbnail(unsigned long xid, const QSize &maxSize = QSize(220, 130)) const;
    bool hasCachedThumbnail(unsigned long xid) const { return m_thumbCache.contains(xid); }
    // Previews read the window's own contents (XGetImage on the client window), which is
    // only exact when a compositor keeps every window's pixels offscreen.
    bool compositorActive() const;
    // false: never take a new picture now (an Arento overlay covers the screen and no
    // compositor runs), only return the cached preview
    void setLiveCaptureAllowed(bool allowed) { m_liveCaptureAllowed = allowed; }
    unsigned long activeWindowXid() const { return m_lastActive; }
    // The windows of the current virtual desktop; allWindows() also has those of the others
    QList<ExternalWindow> windows() const;
    QList<ExternalWindow> allWindows() const { return m_lastWindows; }
    // Virtual desktops, kept by the window manager so that windows of every program follow them
    int currentDesktop() const { return m_currentDesktop; }
    int desktopCount() const;
    void setDesktops(int count, int current);
    void setWindowDesktop(unsigned long xid, int desktop); // -1 = on every desktop
    // For following a window that is dragged with the mouse; both ask the X server directly
    bool primaryButtonDown() const;
    unsigned long queryActiveWindow() const;
    QRect liveFrameGeometry(unsigned long xid) const;
    // Adds the title bar and borders to the position of the window contents
    QRect withFrame(unsigned long xid, const QRect &client) const;
    // True when xid is a tracked (taskbar-eligible) external client window
    bool isTrackedWindow(unsigned long xid) const;
    // Client windows from bottom to top (_NET_CLIENT_LIST_STACKING); empty when unknown
    QList<unsigned long> stackingOrder() const;
    // Global logical geometry of a mapped client of another process that is not a desktop or
    // dock (also dialogs and other windows that windows() leaves out); null when it is none
    QRect foreignViewableGeometry(unsigned long xid) const;

signals:
    void windowsChanged(const QList<ExternalWindow> &windows, unsigned long activeXid);

private:
    void poll();
    QMargins frameMargins(unsigned long xid) const; // native pixels

    struct Impl;
    Impl *d;
    QList<ExternalWindow> m_lastWindows;
    mutable QHash<unsigned long, QPixmap> m_thumbCache; // last good preview per window (max 640x400)
    bool m_liveCaptureAllowed = true;
    QImage grabClientImage(unsigned long xid) const;
    unsigned long m_lastActive = 0;
    int m_currentDesktop = 0;
};
