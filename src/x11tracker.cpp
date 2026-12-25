#include "x11tracker.h"
#include "appprocess.h"
#include <QTimer>
#include <QGuiApplication>
#include <QScreen>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <cstring>
#include <unistd.h>

struct X11WindowTracker::Impl
{
    Display *display = nullptr;
    Window root = 0;
    Atom netClientList = None;
    Atom netActiveWindow = None;
    Atom netWmName = None;
    Atom utf8String = None;
    Atom netWmState = None;
    Atom netWmStateHidden = None;
    Atom netWmStateDemandsAttention = None;
    Atom netWmWindowType = None;
    Atom typeDesktop = None;
    Atom typeDock = None;
    Atom netWmStateSkipTaskbar = None;
    Atom netWmPid = None;
    QList<Atom> skipTypes; // toolbar/menu/utility/splash/notification/... never get a taskbar button
};

namespace {
Display *g_guardedDisplay = nullptr;
XErrorHandler g_prevX11Handler = nullptr;
int g_guardDepth = 0;

int scopedX11ErrorHandler(Display *dpy, XErrorEvent *ev)
{
    if (dpy == g_guardedDisplay && ev && (ev->error_code == BadWindow || ev->error_code == BadDrawable
                                               || ev->error_code == BadMatch))
        return 0; // Ignore transient BadWindow/BadDrawable when an external app closes mid-poll
    if (g_prevX11Handler && g_prevX11Handler != scopedX11ErrorHandler)
        return g_prevX11Handler(dpy, ev);
    return 0;
}

class ScopedX11ErrorGuard
{
public:
    explicit ScopedX11ErrorGuard(Display *dpy) : m_dpy(dpy), m_prevDisplay(g_guardedDisplay)
    {
        if (m_dpy) {
            g_guardedDisplay = m_dpy;
            if (g_guardDepth++ == 0)
                g_prevX11Handler = XSetErrorHandler(scopedX11ErrorHandler);
        }
    }
    ~ScopedX11ErrorGuard()
    {
        if (m_dpy) {
            XSync(m_dpy, False);
            g_guardedDisplay = m_prevDisplay;
            if (--g_guardDepth == 0) {
                XSetErrorHandler(g_prevX11Handler);
                g_prevX11Handler = nullptr;
            }
        }
    }
private:
    Display *m_dpy;
    Display *m_prevDisplay;
};

QString readWindowTitle(Display *dpy, Window w, Atom netWmName, Atom utf8String)
{
    Atom actualType = None;
    int actualFormat = 0;
    unsigned long nitems = 0, bytesAfter = 0;
    unsigned char *prop = nullptr;

    if (XGetWindowProperty(dpy, w, netWmName, 0, 1024, False, utf8String,
                           &actualType, &actualFormat, &nitems, &bytesAfter, &prop) == Success && prop) {
        QString s = QString::fromUtf8(reinterpret_cast<const char *>(prop), int(nitems));
        XFree(prop);
        if (!s.isEmpty())
            return s;
    }

    char *name = nullptr;
    if (XFetchName(dpy, w, &name) && name) {
        QString s = QString::fromLocal8Bit(name);
        XFree(name);
        return s;
    }
    return QString();
}

QString readWmClass(Display *dpy, Window w)
{
    XClassHint hint;
    if (XGetClassHint(dpy, w, &hint)) {
        QString cls;
        if (hint.res_class) cls = QString::fromLocal8Bit(hint.res_class);
        else if (hint.res_name) cls = QString::fromLocal8Bit(hint.res_name);
        if (hint.res_name) XFree(hint.res_name);
        if (hint.res_class) XFree(hint.res_class);
        return cls.toLower();
    }
    return QString();
}

bool hasAtom(Display *dpy, Window w, Atom propAtom, Atom targetAtom)
{
    Atom actualType = None;
    int actualFormat = 0;
    unsigned long nitems = 0, bytesAfter = 0;
    unsigned char *prop = nullptr;
    bool found = false;
    if (XGetWindowProperty(dpy, w, propAtom, 0, 64, False, XA_ATOM,
                           &actualType, &actualFormat, &nitems, &bytesAfter, &prop) == Success && prop) {
        auto *atoms = reinterpret_cast<Atom *>(prop);
        for (unsigned long i = 0; i < nitems; ++i) {
            if (atoms[i] == targetAtom) { found = true; break; }
        }
        XFree(prop);
    }
    return found;
}

long readWindowPid(Display *dpy, Window w, Atom netWmPid)
{
    Atom actualType = None;
    int actualFormat = 0;
    unsigned long nitems = 0, bytesAfter = 0;
    unsigned char *prop = nullptr;
    long pid = -1;
    if (XGetWindowProperty(dpy, w, netWmPid, 0, 1, False, XA_CARDINAL,
                           &actualType, &actualFormat, &nitems, &bytesAfter, &prop) == Success && prop) {
        if (nitems >= 1 && actualFormat == 32)
            pid = static_cast<long>(*reinterpret_cast<unsigned long *>(prop));
        XFree(prop);
    }
    return pid;
}

// 0xFFFFFFFF ("every desktop") comes back as -1
int readCardinal(Display *dpy, Window w, const char *name, int fallback)
{
    Atom actualType = None;
    int actualFormat = 0;
    unsigned long nitems = 0, bytesAfter = 0;
    unsigned char *prop = nullptr;
    int value = fallback;
    if (XGetWindowProperty(dpy, w, XInternAtom(dpy, name, False), 0, 1, False, XA_CARDINAL,
                           &actualType, &actualFormat, &nitems, &bytesAfter, &prop) == Success && prop) {
        if (nitems >= 1 && actualFormat == 32)
            value = static_cast<int>(static_cast<quint32>(*reinterpret_cast<unsigned long *>(prop)));
        XFree(prop);
    }
    return value;
}

void sendRootMessage(Display *dpy, Window root, Window w, const char *type, long l0, long l1 = 0)
{
    XEvent ev;
    std::memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = w;
    ev.xclient.message_type = XInternAtom(dpy, type, False);
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = l0;
    ev.xclient.data.l[1] = l1;
    XSendEvent(dpy, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
}

QString mapClassToAppId(const QString &cls)
{
    // Built-in apps in their own process (`arento --app=<id>`): WM_CLASS "arento-<id>"
    const QString builtin = AppProcess::appIdFromWindowClass(cls);
    if (!builtin.isEmpty())
        return builtin;
    if (cls == "zen" || cls.startsWith("zen-") || cls.contains("zen-browser")
        || cls.contains("firefox") || cls.contains("chrom") || cls.contains("brave") || cls.contains("opera"))
        return "browser";
    if (cls.contains("terminal") || cls.contains("xterm") || cls.contains("konsole") || cls.contains("alacritty"))
        return "terminal";
    return QString();
}
} // namespace

QString X11WindowTracker::appIdForClass(const QString &windowClass)
{
    return mapClassToAppId(windowClass.toLower());
}

static bool queryGeometry(Display *dpy, Window root, Window w, QRect *native, QRect *logical)
{
    Window rootRet = 0, childRet = 0;
    int x = 0, y = 0, rx = 0, ry = 0;
    unsigned int ww = 0, wh = 0, bw = 0, depth = 0;
    if (!XGetGeometry(dpy, w, &rootRet, &x, &y, &ww, &wh, &bw, &depth)
        || !XTranslateCoordinates(dpy, w, root, 0, 0, &rx, &ry, &childRet))
        return false;
    // Qt keeps each QScreen's origin in native pixels and only scales
    // the screen's logical size by its per-monitor DPR.
    const QPoint nativeCenter(rx + static_cast<int>(ww) / 2, ry + static_cast<int>(wh) / 2);
    QScreen *matchScr = nullptr;
    for (QScreen *scr : QGuiApplication::screens()) {
        if (!scr) continue;
        const QRect sg = scr->geometry();
        const qreal sdpr = qMax<qreal>(1.0, scr->devicePixelRatio());
        const QRect nativeBounds(sg.topLeft(), QSize(qRound(sg.width() * sdpr), qRound(sg.height() * sdpr)));
        if (nativeBounds.contains(nativeCenter)) {
            matchScr = scr;
            break;
        }
    }
    if (!matchScr)
        matchScr = QGuiApplication::primaryScreen();
    const qreal dpr = matchScr ? qMax<qreal>(1.0, matchScr->devicePixelRatio()) : 1.0;
    const QPoint scrOrigin = matchScr ? matchScr->geometry().topLeft() : QPoint(0, 0);
    if (native)
        *native = QRect(rx, ry, static_cast<int>(ww), static_cast<int>(wh));
    *logical = QRect(scrOrigin.x() + qRound((rx - scrOrigin.x()) / dpr),
                     scrOrigin.y() + qRound((ry - scrOrigin.y()) / dpr), qRound(ww / dpr), qRound(wh / dpr));
    return true;
}

X11WindowTracker::X11WindowTracker(QObject *parent)
    : QObject(parent)
    , d(new Impl)
{
    d->display = XOpenDisplay(nullptr);
    if (!d->display)
        return;

    d->root = DefaultRootWindow(d->display);
    d->netClientList = XInternAtom(d->display, "_NET_CLIENT_LIST", False);
    d->netActiveWindow = XInternAtom(d->display, "_NET_ACTIVE_WINDOW", False);
    d->netWmName = XInternAtom(d->display, "_NET_WM_NAME", False);
    d->utf8String = XInternAtom(d->display, "UTF8_STRING", False);
    d->netWmState = XInternAtom(d->display, "_NET_WM_STATE", False);
    d->netWmStateHidden = XInternAtom(d->display, "_NET_WM_STATE_HIDDEN", False);
    d->netWmStateDemandsAttention = XInternAtom(d->display, "_NET_WM_STATE_DEMANDS_ATTENTION", False);
    d->netWmWindowType = XInternAtom(d->display, "_NET_WM_WINDOW_TYPE", False);
    d->typeDesktop = XInternAtom(d->display, "_NET_WM_WINDOW_TYPE_DESKTOP", False);
    d->typeDock = XInternAtom(d->display, "_NET_WM_WINDOW_TYPE_DOCK", False);
    d->netWmStateSkipTaskbar = XInternAtom(d->display, "_NET_WM_STATE_SKIP_TASKBAR", False);
    d->netWmPid = XInternAtom(d->display, "_NET_WM_PID", False);
    for (const char *t : {"_NET_WM_WINDOW_TYPE_TOOLBAR", "_NET_WM_WINDOW_TYPE_MENU",
                          "_NET_WM_WINDOW_TYPE_UTILITY", "_NET_WM_WINDOW_TYPE_SPLASH",
                          "_NET_WM_WINDOW_TYPE_NOTIFICATION", "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU",
                          "_NET_WM_WINDOW_TYPE_POPUP_MENU", "_NET_WM_WINDOW_TYPE_TOOLTIP"})
        d->skipTypes << XInternAtom(d->display, t, False);

    m_currentDesktop = readCardinal(d->display, d->root, "_NET_CURRENT_DESKTOP", 0);

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &X11WindowTracker::poll);
    timer->start(500);
    // First poll after the event loop starts: the owner connects windowsChanged only after
    // construction, so polling here would swallow the windows that already exist (e.g. apps
    // in their own process that survived a shell restart).
    QTimer::singleShot(0, this, &X11WindowTracker::poll);
}

X11WindowTracker::~X11WindowTracker()
{
    if (d->display)
        XCloseDisplay(d->display);
    delete d;
}

void X11WindowTracker::poll()
{
    if (!d->display)
        return;
    ScopedX11ErrorGuard guard(d->display);

    unsigned long activeXid = 0;
    {
        Atom actualType = None;
        int actualFormat = 0;
        unsigned long nitems = 0, bytesAfter = 0;
        unsigned char *prop = nullptr;
        if (XGetWindowProperty(d->display, d->root, d->netActiveWindow, 0, 1, False, XA_WINDOW,
                               &actualType, &actualFormat, &nitems, &bytesAfter, &prop) == Success && prop) {
            if (nitems >= 1)
                activeXid = *reinterpret_cast<Window *>(prop);
            XFree(prop);
        }
    }

    QList<ExternalWindow> result;
    {
        Atom actualType = None;
        int actualFormat = 0;
        unsigned long nitems = 0, bytesAfter = 0;
        unsigned char *prop = nullptr;
        if (XGetWindowProperty(d->display, d->root, d->netClientList, 0, 256, False, XA_WINDOW,
                               &actualType, &actualFormat, &nitems, &bytesAfter, &prop) == Success && prop) {
            auto *wins = reinterpret_cast<Window *>(prop);
            for (unsigned long i = 0; i < nitems; ++i) {
                Window w = wins[i];
                if (hasAtom(d->display, w, d->netWmWindowType, d->typeDesktop) ||
                    hasAtom(d->display, w, d->netWmWindowType, d->typeDock))
                    continue;
                bool skipType = false;
                for (Atom t : d->skipTypes) {
                    if (hasAtom(d->display, w, d->netWmWindowType, t)) { skipType = true; break; }
                }
                if (skipType || hasAtom(d->display, w, d->netWmState, d->netWmStateSkipTaskbar))
                    continue;
                // Transient dialogs belong to their owner's taskbar button (like Windows)
                Window transientFor = 0;
                if (XGetTransientForHint(d->display, w, &transientFor) && transientFor != 0
                    && transientFor != d->root) {
                    bool ownerListed = false;
                    for (unsigned long j = 0; j < nitems; ++j) {
                        if (wins[j] == transientFor) { ownerListed = true; break; }
                    }
                    if (ownerListed)
                        continue;
                }
                const QString cls = readWmClass(d->display, w);
                // Skip only the shell's own windows: standalone `arento --app=...` processes are real apps
                const long pid = readWindowPid(d->display, w, d->netWmPid);
                if (pid == static_cast<long>(::getpid()))
                    continue;
                if (pid <= 0 && (cls == "arento" || cls == "winshell" || cls == "windrop"))
                    continue;
                ExternalWindow ew;
                ew.xid = static_cast<unsigned long>(w);
                ew.wmClass = cls;
                ew.title = readWindowTitle(d->display, w, d->netWmName, d->utf8String);
                if (ew.title.isEmpty())
                    ew.title = cls.isEmpty() ? "App" : cls;
                ew.mappedAppId = mapClassToAppId(cls);
                ew.minimized = hasAtom(d->display, w, d->netWmState, d->netWmStateHidden);
                ew.desktop = readCardinal(d->display, w, "_NET_WM_DESKTOP", -1);
                ew.demandsAttention = hasAtom(d->display, w, d->netWmState, d->netWmStateDemandsAttention);
                queryGeometry(d->display, d->root, w, &ew.nativeGeometry, &ew.geometry);
                result << ew;
            }
            XFree(prop);
        }
    }

    if (activeXid != m_lastActive && m_lastActive != 0) {
        for (const auto &ew : result) {
            if (ew.xid == m_lastActive && !ew.minimized) {
                captureWindowThumbnail(ew.xid, QSize(1, 1));
                break;
            }
        }
    }
    if (!m_thumbCache.isEmpty()) {
        for (auto it = m_thumbCache.begin(); it != m_thumbCache.end();) {
            bool alive = false;
            for (const auto &ew : result) {
                if (ew.xid == it.key()) { alive = true; break; }
            }
            it = alive ? std::next(it) : m_thumbCache.erase(it);
        }
    }

    const int desktop = readCardinal(d->display, d->root, "_NET_CURRENT_DESKTOP", 0);
    if (result != m_lastWindows || activeXid != m_lastActive || desktop != m_currentDesktop) {
        m_lastWindows = result;
        m_lastActive = activeXid;
        m_currentDesktop = desktop;
        emit windowsChanged(windows(), activeXid);
    }
}

QList<ExternalWindow> X11WindowTracker::windows() const
{
    QList<ExternalWindow> here;
    for (const ExternalWindow &ew : m_lastWindows) {
        if (ew.desktop < 0 || ew.desktop == m_currentDesktop)
            here << ew;
    }
    return here;
}

int X11WindowTracker::desktopCount() const
{
    if (!d->display)
        return 1;
    ScopedX11ErrorGuard guard(d->display);
    return qMax(1, readCardinal(d->display, d->root, "_NET_NUMBER_OF_DESKTOPS", 1));
}

void X11WindowTracker::setDesktops(int count, int current)
{
    if (!d->display)
        return;
    // Windows of the desktop we leave are unmapped: keep a preview for Task View
    if (current != m_currentDesktop) {
        for (const ExternalWindow &ew : windows()) {
            if (!ew.minimized)
                captureWindowThumbnail(ew.xid, QSize(1, 1));
        }
    }
    {
        ScopedX11ErrorGuard guard(d->display);
        sendRootMessage(d->display, d->root, d->root, "_NET_NUMBER_OF_DESKTOPS", count);
        sendRootMessage(d->display, d->root, d->root, "_NET_CURRENT_DESKTOP", current, CurrentTime);
        XFlush(d->display);
    }
    if (current != m_currentDesktop) {
        m_currentDesktop = current; // the taskbar follows at once, not at the next poll
        emit windowsChanged(windows(), 0);
    }
}

void X11WindowTracker::setWindowDesktop(unsigned long xid, int desktop)
{
    if (!d->display || xid == 0)
        return;
    {
        ScopedX11ErrorGuard guard(d->display);
        sendRootMessage(d->display, d->root, static_cast<Window>(xid), "_NET_WM_DESKTOP",
                        desktop < 0 ? 0xFFFFFFFFL : desktop, 2);
        XFlush(d->display);
    }
    for (ExternalWindow &ew : m_lastWindows) {
        if (ew.xid == xid && ew.desktop != desktop) {
            ew.desktop = desktop;
            emit windowsChanged(windows(), m_lastActive);
            break;
        }
    }
}

bool X11WindowTracker::primaryButtonDown() const
{
    if (!d->display)
        return false;
    ScopedX11ErrorGuard guard(d->display);
    Window rootRet = 0, childRet = 0;
    int rx = 0, ry = 0, wx = 0, wy = 0;
    unsigned int mask = 0;
    return XQueryPointer(d->display, d->root, &rootRet, &childRet, &rx, &ry, &wx, &wy, &mask)
           && (mask & Button1Mask);
}

unsigned long X11WindowTracker::queryActiveWindow() const
{
    if (!d->display)
        return 0;
    ScopedX11ErrorGuard guard(d->display);
    Atom actualType = None;
    int actualFormat = 0;
    unsigned long nitems = 0, bytesAfter = 0, active = 0;
    unsigned char *prop = nullptr;
    if (XGetWindowProperty(d->display, d->root, d->netActiveWindow, 0, 1, False, XA_WINDOW,
                           &actualType, &actualFormat, &nitems, &bytesAfter, &prop) == Success && prop) {
        if (nitems >= 1)
            active = *reinterpret_cast<Window *>(prop);
        XFree(prop);
    }
    return active;
}

void X11WindowTracker::toggleWindow(unsigned long xid)
{
    if (!d->display || xid == 0)
        return;
    ScopedX11ErrorGuard guard(d->display);

    const Window w = static_cast<Window>(xid);
    const bool isHidden = hasAtom(d->display, w, d->netWmState, d->netWmStateHidden);
    if (xid == m_lastActive && !isHidden) {
        captureWindowThumbnail(xid, QSize(1, 1));
        XIconifyWindow(d->display, w, DefaultScreen(d->display));
        XFlush(d->display);
        return;
    }

    XEvent ev;
    std::memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = w;
    ev.xclient.message_type = d->netActiveWindow;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = 2; // pager / taskbar request
    ev.xclient.data.l[1] = CurrentTime;
    XSendEvent(d->display, d->root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XMapRaised(d->display, w);
    XFlush(d->display);
}

void X11WindowTracker::activateWindow(unsigned long xid)
{
    if (!d->display || xid == 0)
        return;
    ScopedX11ErrorGuard guard(d->display);
    const Window w = static_cast<Window>(xid);
    XEvent ev;
    std::memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = w;
    ev.xclient.message_type = d->netActiveWindow;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = 2; // pager / taskbar request
    ev.xclient.data.l[1] = CurrentTime;
    XSendEvent(d->display, d->root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XMapRaised(d->display, w);
    XFlush(d->display);
}

void X11WindowTracker::minimizeWindow(unsigned long xid)
{
    if (!d->display || xid == 0)
        return;
    captureWindowThumbnail(xid, QSize(1, 1));
    ScopedX11ErrorGuard guard(d->display);
    XIconifyWindow(d->display, static_cast<Window>(xid), DefaultScreen(d->display));
    XFlush(d->display);
}

QList<unsigned long> X11WindowTracker::stackingOrder() const
{
    QList<unsigned long> order;
    if (!d->display)
        return order;
    ScopedX11ErrorGuard guard(d->display);
    Atom actualType = None;
    int actualFormat = 0;
    unsigned long nitems = 0, bytesAfter = 0;
    unsigned char *prop = nullptr;
    if (XGetWindowProperty(d->display, d->root, XInternAtom(d->display, "_NET_CLIENT_LIST_STACKING", False),
                           0, 65536, False, XA_WINDOW, &actualType, &actualFormat, &nitems, &bytesAfter,
                           &prop) == Success && prop) {
        const auto *wins = reinterpret_cast<const Window *>(prop);
        for (unsigned long i = 0; i < nitems; ++i)
            order << static_cast<unsigned long>(wins[i]);
        XFree(prop);
    }
    return order;
}

QRect X11WindowTracker::foreignViewableGeometry(unsigned long xid) const
{
    if (!d->display || xid == 0)
        return QRect();
    ScopedX11ErrorGuard guard(d->display);
    const Window w = static_cast<Window>(xid);
    XWindowAttributes attrs;
    if (!XGetWindowAttributes(d->display, w, &attrs) || attrs.map_state != IsViewable)
        return QRect();
    if (readWindowPid(d->display, w, d->netWmPid) == static_cast<long>(::getpid())
        || hasAtom(d->display, w, d->netWmWindowType, d->typeDesktop)
        || hasAtom(d->display, w, d->netWmWindowType, d->typeDock)
        || hasAtom(d->display, w, d->netWmState, d->netWmStateHidden))
        return QRect();
    Window child = 0;
    int rx = 0, ry = 0;
    if (!XTranslateCoordinates(d->display, w, d->root, 0, 0, &rx, &ry, &child))
        return QRect();
    qreal dpr = 1.0;
    if (auto *scr = QGuiApplication::primaryScreen())
        dpr = qMax<qreal>(1.0, scr->devicePixelRatio());
    return QRect(qRound(rx / dpr), qRound(ry / dpr), qRound(attrs.width / dpr), qRound(attrs.height / dpr));
}

bool X11WindowTracker::isTrackedWindow(unsigned long xid) const
{
    if (xid == 0)
        return false;
    for (const auto &ew : m_lastWindows) {
        if (ew.xid == xid)
            return true;
    }
    return false;
}

void X11WindowTracker::closeWindow(unsigned long xid) const
{
    if (!d->display || xid == 0)
        return;
    ScopedX11ErrorGuard guard(d->display);
    Atom netClose = XInternAtom(d->display, "_NET_CLOSE_WINDOW", False);
    XEvent ev;
    std::memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = static_cast<Window>(xid);
    ev.xclient.message_type = netClose;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = CurrentTime;
    ev.xclient.data.l[1] = 2; // pager / taskbar request
    XSendEvent(d->display, d->root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XFlush(d->display);
}

void X11WindowTracker::killWindow(unsigned long xid) const
{
    if (!d->display || !isTrackedWindow(xid))
        return;
    ScopedX11ErrorGuard guard(d->display);
    XKillClient(d->display, static_cast<XID>(xid));
    XFlush(d->display);
}

void X11WindowTracker::minimizeAll()
{
    if (!d->display)
        return;
    for (const auto &ew : m_lastWindows) {
        if (!ew.minimized)
            captureWindowThumbnail(ew.xid, QSize(1, 1)); // keep a preview for Alt+Tab / Task View
    }
    ScopedX11ErrorGuard guard(d->display);
    for (const auto &ew : m_lastWindows) {
        if (!ew.minimized)
            XIconifyWindow(d->display, static_cast<Window>(ew.xid), DefaultScreen(d->display));
    }
    XFlush(d->display);
}

void X11WindowTracker::setShowingDesktop(bool show)
{
    if (!d->display)
        return;
    ScopedX11ErrorGuard guard(d->display);
    Atom netShowingDesktop = XInternAtom(d->display, "_NET_SHOWING_DESKTOP", False);
    XEvent ev;
    std::memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = d->root;
    ev.xclient.message_type = netShowingDesktop;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = show ? 1 : 0;
    XSendEvent(d->display, d->root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XFlush(d->display);
}

QMargins X11WindowTracker::frameMargins(unsigned long xid) const
{
    QMargins margins;
    if (!d->display || xid == 0)
        return margins;
    ScopedX11ErrorGuard guard(d->display);
    const Atom frameExtents = XInternAtom(d->display, "_NET_FRAME_EXTENTS", False);
    Atom actualType = None;
    int actualFormat = 0;
    unsigned long nitems = 0, bytesAfter = 0;
    unsigned char *prop = nullptr;
    if (XGetWindowProperty(d->display, static_cast<Window>(xid), frameExtents, 0, 4, False, XA_CARDINAL,
                           &actualType, &actualFormat, &nitems, &bytesAfter, &prop) == Success && prop) {
        if (actualFormat == 32 && nitems == 4) {
            const auto *v = reinterpret_cast<const unsigned long *>(prop); // left, right, top, bottom
            margins = QMargins(static_cast<int>(v[0]), static_cast<int>(v[2]),
                               static_cast<int>(v[1]), static_cast<int>(v[3]));
        }
        XFree(prop);
    }
    return margins;
}

QRect X11WindowTracker::withFrame(unsigned long xid, const QRect &client) const
{
    const QScreen *scr = QGuiApplication::screenAt(client.center());
    const qreal dpr = scr ? qMax<qreal>(1.0, scr->devicePixelRatio()) : 1.0;
    const QMargins m = frameMargins(xid);
    return client.marginsAdded(QMargins(qRound(m.left() / dpr), qRound(m.top() / dpr),
                                        qRound(m.right() / dpr), qRound(m.bottom() / dpr)));
}

QRect X11WindowTracker::frameGeometry(unsigned long xid) const
{
    for (const auto &ew : m_lastWindows) {
        if (ew.xid == xid)
            return withFrame(xid, ew.geometry);
    }
    return QRect();
}

QRect X11WindowTracker::liveFrameGeometry(unsigned long xid) const
{
    if (!d->display || xid == 0)
        return QRect();
    ScopedX11ErrorGuard guard(d->display);
    QRect client;
    if (!queryGeometry(d->display, d->root, static_cast<Window>(xid), nullptr, &client))
        return QRect();
    return withFrame(xid, client);
}

void X11WindowTracker::unmaximizeWindow(unsigned long xid) const
{
    if (!d->display || xid == 0)
        return;
    ScopedX11ErrorGuard guard(d->display);
    const Window w = static_cast<Window>(xid);
    Atom maxV = XInternAtom(d->display, "_NET_WM_STATE_MAXIMIZED_VERT", False);
    Atom maxH = XInternAtom(d->display, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
    XEvent ev;
    std::memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = w;
    ev.xclient.message_type = d->netWmState;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = 0; // _NET_WM_STATE_REMOVE
    ev.xclient.data.l[1] = static_cast<long>(maxV);
    ev.xclient.data.l[2] = static_cast<long>(maxH);
    XSendEvent(d->display, d->root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XFlush(d->display);
}

void X11WindowTracker::snapWindow(unsigned long xid, const QRect &targetRect, bool snapped) const
{
    if (!d->display || xid == 0 || !targetRect.isValid())
        return;
    unmaximizeWindow(xid); // a maximized window ignores a new size
    ScopedX11ErrorGuard guard(d->display);
    const Window w = static_cast<Window>(xid);

    // Convert logical Qt coordinates to native HiDPI screen pixels using the target screen's DPR.
    // Qt's screen geometry origin is already in native pixels; only the offset within the screen
    // and the window dimensions scale by that screen's DPR.
    QScreen *scr = QGuiApplication::screenAt(targetRect.center());
    if (!scr)
        scr = QGuiApplication::primaryScreen();
    const qreal dpr = scr ? qMax<qreal>(1.0, scr->devicePixelRatio()) : 1.0;
    const QPoint scrOrigin = scr ? scr->geometry().topLeft() : QPoint(0, 0);

    const int nx = scrOrigin.x() + qRound((targetRect.x() - scrOrigin.x()) * dpr);
    const int ny = scrOrigin.y() + qRound((targetRect.y() - scrOrigin.y()) * dpr);
    // The size is that of the window contents: leave room for the title bar and borders
    const QMargins frame = frameMargins(xid);
    const unsigned int nw = static_cast<unsigned int>(
        qMax(200, qRound(targetRect.width() * dpr) - frame.left() - frame.right()));
    const unsigned int nh = static_cast<unsigned int>(
        qMax(160, qRound(targetRect.height() * dpr) - frame.top() - frame.bottom()));

    XMoveResizeWindow(d->display, w, nx, ny, nw, nh);
    // Mark external window as snapped so picom squares its corners to 0px dynamically
    Atom snappedAtom = XInternAtom(d->display, "_ARENTO_SNAPPED", False);
    unsigned long one = 1;
    if (snapped)
        XChangeProperty(d->display, w, snappedAtom, XA_CARDINAL, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char *>(&one), 1);
    else
        XDeleteProperty(d->display, w, snappedAtom);
    XMapRaised(d->display, w);
    XFlush(d->display);
}

QPixmap X11WindowTracker::captureWindowThumbnail(unsigned long xid, const QSize &maxSize) const
{
    if (xid == 0)
        return QPixmap();
    // Minimized windows are unmapped and cannot be grabbed: use the cached preview
    bool minimized = false;
    for (const auto &ew : m_lastWindows) {
        if (ew.xid == xid) { minimized = ew.minimized; break; }
    }
    // Read the client window itself, never the screen: QScreen::grabWindow() copies
    // screen pixels for root-depth windows, so a covering overlay (Task View) would end
    // up in the preview. Without a compositor an obscured window has no own pixels, so
    // then no new picture is taken while an Arento overlay is up.
    if (!minimized && (m_liveCaptureAllowed || compositorActive())) {
        const QImage img = grabClientImage(xid);
        if (!img.isNull() && img.width() > 1 && img.height() > 1) {
            const QPixmap pm = QPixmap::fromImage(img.width() > 640 || img.height() > 400
                                                      ? img.scaled(640, 400, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                                                      : img);
            m_thumbCache.insert(xid, pm);
            return pm.scaled(maxSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
    }
    const QPixmap cached = m_thumbCache.value(xid);
    if (cached.isNull())
        return QPixmap();
    return cached.scaled(maxSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

bool X11WindowTracker::compositorActive() const
{
    if (!d->display)
        return false;
    const QByteArray sel = "_NET_WM_CM_S" + QByteArray::number(DefaultScreen(d->display));
    const Atom a = XInternAtom(d->display, sel.constData(), False);
    return a != None && XGetSelectionOwner(d->display, a) != None;
}

QImage X11WindowTracker::grabClientImage(unsigned long xid) const
{
    if (!d->display || xid == 0)
        return QImage();
    ScopedX11ErrorGuard guard(d->display);
    const Window w = static_cast<Window>(xid);
    XWindowAttributes wa;
    std::memset(&wa, 0, sizeof(wa));
    if (!XGetWindowAttributes(d->display, w, &wa) || wa.map_state != IsViewable
        || wa.width < 2 || wa.height < 2)
        return QImage();
    XImage *img = XGetImage(d->display, w, 0, 0, static_cast<unsigned>(wa.width),
                            static_cast<unsigned>(wa.height), AllPlanes, ZPixmap);
    if (!img)
        return QImage();
    QImage out;
    if (img->bits_per_pixel == 32 && img->data) {
        const QImage::Format fmt = wa.depth == 32 ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32;
        out = QImage(reinterpret_cast<const uchar *>(img->data), img->width, img->height,
                     img->bytes_per_line, fmt).copy();
    }
    XDestroyImage(img);
    return out;
}
