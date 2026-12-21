#include "idlelock.h"
#include "appindex.h"
#include "settingsextra.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QScreen>
#include <QLibrary>
#include <QProcess>
#include "asyncproc.h"
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QtGlobal>

#include "waylandidle.h"

#include <unistd.h>

// X11 last: its macros (None, Bool, Status, ...) clash with Qt headers.
#include <X11/Xlib.h>
#include <X11/Xatom.h>

namespace {

qint64 monotonicMs()
{
    static QElapsedTimer clock;
    if (!clock.isValid())
        clock.start();
    return clock.elapsed();
}

const char *kLogin1 = "org.freedesktop.login1";
const char *kLogin1Path = "/org/freedesktop/login1";
const char *kLogin1Manager = "org.freedesktop.login1.Manager";
const char *kLogin1Session = "org.freedesktop.login1.Session";

// Layout of XScreenSaverInfo from <X11/extensions/scrnsaver.h>. libXss is
// loaded at runtime so building does not need libxss-dev.
struct XssInfo {
    Window window;
    int state;
    int kind;
    unsigned long tilOrSince;
    unsigned long idle;
    unsigned long eventMask;
};
using XssQueryExtensionFn = int (*)(Display *, int *, int *);
using XssAllocInfoFn = XssInfo *(*)();
using XssQueryInfoFn = int (*)(Display *, Drawable, XssInfo *);

} // namespace

struct IdleWatcher::X11State {
    Display *dpy = nullptr;
    Window root = 0;
    Atom netActiveWindow = 0;
    Atom netWmState = 0;
    Atom netWmStateFullscreen = 0;
    Atom netWmPid = 0;
    QLibrary xss;
    XssQueryInfoFn queryInfo = nullptr;
    XssInfo *info = nullptr;

    bool hasXss() const { return queryInfo && info; }
};

// ---------------------------------------------------------------------------
// org.freedesktop.ScreenSaver
// ---------------------------------------------------------------------------

ScreenSaverService::ScreenSaverService(IdleWatcher *watcher)
    : QObject(watcher)
    , m_watcher(watcher)
{
    connect(watcher, &IdleWatcher::lockedChanged, this, &ScreenSaverService::ActiveChanged);
}

bool ScreenSaverService::registerOnBus()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    if (!bus.registerService("org.freedesktop.ScreenSaver")) {
        qWarning("Arento: org.freedesktop.ScreenSaver is already owned by another process");
        return false;
    }
    const auto opts = QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals;
    bus.registerObject("/ScreenSaver", this, opts);
    bus.registerObject("/org/freedesktop/ScreenSaver", this, opts);

    m_ownerWatcher = new QDBusServiceWatcher(this);
    m_ownerWatcher->setConnection(bus);
    m_ownerWatcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_ownerWatcher, &QDBusServiceWatcher::serviceUnregistered,
            this, &ScreenSaverService::ownerVanished);
    return true;
}

uint ScreenSaverService::addInhibitor(const QString &owner, const QString &app, const QString &reason)
{
    uint cookie = m_nextCookie++;
    if (m_nextCookie == 0)
        m_nextCookie = 1;
    m_inhibitors.insert(cookie, {owner, app, reason});
    if (m_ownerWatcher && !owner.isEmpty() && !m_ownerWatcher->watchedServices().contains(owner))
        m_ownerWatcher->addWatchedService(owner);
    return cookie;
}

void ScreenSaverService::removeInhibitor(uint cookie)
{
    const Inhibitor inh = m_inhibitors.take(cookie);
    if (!m_ownerWatcher || inh.owner.isEmpty())
        return;
    for (const Inhibitor &other : std::as_const(m_inhibitors)) {
        if (other.owner == inh.owner)
            return;
    }
    m_ownerWatcher->removeWatchedService(inh.owner);
}

void ScreenSaverService::ownerVanished(const QString &service)
{
    // A browser that crashed or quit without UnInhibit must not block locking.
    for (auto it = m_inhibitors.begin(); it != m_inhibitors.end();) {
        if (it->owner == service)
            it = m_inhibitors.erase(it);
        else
            ++it;
    }
    if (m_ownerWatcher)
        m_ownerWatcher->removeWatchedService(service);
}

uint ScreenSaverService::Inhibit(const QString &applicationName, const QString &reason)
{
    const QString owner = calledFromDBus() ? message().service() : QString();
    return addInhibitor(owner, applicationName, reason);
}

void ScreenSaverService::UnInhibit(uint cookie)
{
    removeInhibitor(cookie);
}

void ScreenSaverService::Lock()
{
    emit m_watcher->lockRequested();
}

bool ScreenSaverService::GetActive()
{
    return m_watcher->isLocked();
}

bool ScreenSaverService::SetActive(bool active)
{
    if (active)
        emit m_watcher->lockRequested();
    else
        m_watcher->simulateActivity();
    return m_watcher->isLocked();
}

uint ScreenSaverService::GetActiveTime()
{
    return uint(m_watcher->lockedSeconds());
}

uint ScreenSaverService::GetSessionIdleTime()
{
    const qint64 ms = m_watcher->idleMs();
    return ms < 0 ? 0u : uint(ms / 1000);
}

void ScreenSaverService::SimulateUserActivity()
{
    m_watcher->simulateActivity();
}

// ---------------------------------------------------------------------------
// IdleWatcher
// ---------------------------------------------------------------------------

IdleWatcher::Decision IdleWatcher::evaluate(qint64 idleMs, int screenOffMinutes, int lockAfterMinutes,
                                            bool inhibited, bool locked)
{
    Decision d;
    if (idleMs < 0)
        return d;
    const qint64 minute = 60 * 1000;
    if (locked) {
        // Like Windows: an idle lock screen turns the display off after a minute.
        if (screenOffMinutes > 0)
            d.screenOff = idleMs >= qMin(screenOffMinutes, 1) * minute;
        return d;
    }
    if (inhibited)
        return d;
    d.screenOff = screenOffMinutes > 0 && idleMs >= screenOffMinutes * minute;
    d.lock = lockAfterMinutes > 0 && idleMs >= lockAfterMinutes * minute;
    return d;
}

QStringList IdleWatcher::wlrRandrPowerArgs(const QStringList &outputs, bool off,
                                           const QHash<QString, QPoint> &positions)
{
    QStringList args;
    for (const QString &name : outputs) {
        if (!name.isEmpty())
            args << QStringLiteral("--output") << name
                 << (off ? QStringLiteral("--off") : QStringLiteral("--on"));
        // Without --pos a re-enabled output lands on 0,0, on top of the primary one
        if (!name.isEmpty() && !off && positions.contains(name)) {
            const QPoint p = positions.value(name);
            args << QStringLiteral("--pos") << QStringLiteral("%1,%2").arg(p.x()).arg(p.y());
        }
    }
    return args;
}

IdleWatcher::IdleWatcher(QObject *parent)
    : QObject(parent)
    , x(new X11State)
{
    m_lastActivityMs = monotonicMs();
    readSettings();

    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("xcb"))
        x->dpy = XOpenDisplay(nullptr);
    else if (platform.contains(QLatin1String("wayland"), Qt::CaseInsensitive)) {
        m_waylandMode = true;
        m_waylandIdle = new WaylandIdleNotifier(this);
        connect(m_waylandIdle, &WaylandIdleNotifier::resumed, this, &IdleWatcher::simulateActivity);
        if (!m_waylandIdle->isAvailable())
            qWarning("Arento: compositor lacks ext-idle-notify-v1; idle lock needs another session-wide idle source");
    }
    if (x->dpy) {
        x->root = DefaultRootWindow(x->dpy);
        x->netActiveWindow = XInternAtom(x->dpy, "_NET_ACTIVE_WINDOW", False);
        x->netWmState = XInternAtom(x->dpy, "_NET_WM_STATE", False);
        x->netWmStateFullscreen = XInternAtom(x->dpy, "_NET_WM_STATE_FULLSCREEN", False);
        x->netWmPid = XInternAtom(x->dpy, "_NET_WM_PID", False);

        x->xss.setFileNameAndVersion("Xss", 1);
        if (x->xss.load()) {
            auto queryExt = reinterpret_cast<XssQueryExtensionFn>(x->xss.resolve("XScreenSaverQueryExtension"));
            auto alloc = reinterpret_cast<XssAllocInfoFn>(x->xss.resolve("XScreenSaverAllocInfo"));
            auto query = reinterpret_cast<XssQueryInfoFn>(x->xss.resolve("XScreenSaverQueryInfo"));
            int ev = 0, err = 0;
            if (queryExt && alloc && query && queryExt(x->dpy, &ev, &err)) {
                x->info = alloc();
                x->queryInfo = query;
            }
        }
        if (!x->hasXss()) {
            qWarning("Arento: libXss unavailable, falling back to xprintidle for idle detection");
            m_xprintidle = new QProcess(this);
            connect(m_xprintidle, &QProcess::finished, this, [this](int code, QProcess::ExitStatus st) {
                bool ok = false;
                const qint64 v = m_xprintidle->readAllStandardOutput().trimmed().toLongLong(&ok);
                m_xprintidleMs = (st == QProcess::NormalExit && code == 0 && ok) ? v : -1;
            });
            connect(m_xprintidle, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
                if (e == QProcess::FailedToStart) {
                    m_xprintidleMs = -1;
                    m_xprintidle->deleteLater();
                    m_xprintidle = nullptr;
                }
            });
        }
        applyServerTimeouts();
    }

    m_saver = new ScreenSaverService(this);
    m_saver->registerOnBus();

    QDBusConnection sys = QDBusConnection::systemBus();
    if (sys.isConnected()) {
        sys.connect(kLogin1, kLogin1Path, kLogin1Manager, "PrepareForSleep",
                    this, SLOT(onPrepareForSleep(bool)));
        takeSleepDelayLock();
        resolveSession();
    }

    m_timer = new QTimer(this);
    m_timer->setInterval(5000);
    connect(m_timer, &QTimer::timeout, this, &IdleWatcher::tick);
    m_timer->start();
}

IdleWatcher::~IdleWatcher()
{
    if (x->info)
        XFree(x->info);
    if (x->dpy)
        XCloseDisplay(x->dpy);
    delete x;
}

void IdleWatcher::readSettings()
{
    QSettings cfg("Arento", "ArentoOS");
    if (!cfg.contains("power/screenOffMinutes") && cfg.contains("power/dpms")) {
        // Older builds stored a combo index (5/10/15 min/never).
        static const int legacy[] = {5, 10, 15, 0};
        const int idx = cfg.value("power/dpms").toInt();
        m_screenOffMin = (idx >= 0 && idx < 4) ? legacy[idx] : 10;
    } else {
        m_screenOffMin = cfg.value("power/screenOffMinutes", 10).toInt();
    }
    m_lockMin = cfg.value("security/lockAfterMinutes", 15).toInt();
    const bool battery = AppIndex::isOnBatteryPower();
    if (battery)
        m_screenOffMin = cfg.value("power/screenOffMinutesBattery", m_screenOffMin).toInt();
    m_sleepMin = cfg.value(battery ? "power/sleepMinutesBattery" : "power/sleepMinutesAc", 0).toInt();
    m_screenOffMin = qMax(0, m_screenOffMin);
    m_lockMin = qMax(0, m_lockMin);
}

void IdleWatcher::applyServerTimeouts()
{
    // The X server's own blanking/DPMS timers know nothing about inhibitors
    // or fullscreen video; disable them and drive DPMS from tick() instead.
    QProcess::startDetached("xset", {"s", "off"});
    QProcess::startDetached("xset", {"+dpms"});
    QProcess::startDetached("xset", {"dpms", "0", "0", "0"});
}

qint64 IdleWatcher::serverIdleMs() const
{
    if (x->dpy && x->hasXss()) {
        if (x->queryInfo(x->dpy, x->root, x->info))
            return qint64(x->info->idle);
        return -1;
    }
    if (m_xprintidle)
        return m_xprintidleMs;
    if (m_waylandMode) {
        // Only session-wide sources: our own Qt events say nothing about typing in other apps,
        // so without one the idle time is unknown and nothing locks automatically.
        return m_waylandIdle->isAvailable() ? m_waylandIdle->idleMs() : m_waylandSessionIdleMs;
    }
    return -1;
}

qint64 IdleWatcher::idleMs() const
{
    const qint64 server = serverIdleMs();
    if (server < 0)
        return -1;
    return qMin(server, monotonicMs() - m_lastActivityMs);
}

qint64 IdleWatcher::lockedSeconds() const
{
    return m_locked ? (monotonicMs() - m_lockedSinceMs) / 1000 : 0;
}

void IdleWatcher::simulateActivity()
{
    m_lastActivityMs = monotonicMs();
    if (m_screenIsOff)
        setScreenOff(false);
}

namespace {
Display *g_idleGuardedDpy = nullptr;
XErrorHandler g_idlePrevHandler = nullptr;
int g_idleGuardDepth = 0;

int idleX11ErrorHandler(Display *dpy, XErrorEvent *ev)
{
    if (dpy == g_idleGuardedDpy && ev && (ev->error_code == BadWindow || ev->error_code == BadDrawable
                                           || ev->error_code == BadMatch))
        return 0;
    if (g_idlePrevHandler && g_idlePrevHandler != idleX11ErrorHandler)
        return g_idlePrevHandler(dpy, ev);
    return 0;
}

class ScopedIdleX11Guard
{
public:
    explicit ScopedIdleX11Guard(Display *dpy) : m_dpy(dpy), m_prevDpy(g_idleGuardedDpy)
    {
        if (m_dpy) {
            g_idleGuardedDpy = m_dpy;
            if (g_idleGuardDepth++ == 0)
                g_idlePrevHandler = XSetErrorHandler(idleX11ErrorHandler);
        }
    }
    ~ScopedIdleX11Guard()
    {
        if (m_dpy) {
            XSync(m_dpy, False);
            g_idleGuardedDpy = m_prevDpy;
            if (--g_idleGuardDepth == 0) {
                XSetErrorHandler(g_idlePrevHandler);
                g_idlePrevHandler = nullptr;
            }
        }
    }
private:
    Display *m_dpy;
    Display *m_prevDpy;
};
} // namespace

bool IdleWatcher::activeWindowFullscreen() const
{
    if (!x->dpy)
        return false;
    ScopedIdleX11Guard guard(x->dpy);
    auto readProp = [this](Window w, Atom prop, Atom type, unsigned long *n) -> unsigned char * {
        Atom actualType = 0;
        int actualFormat = 0;
        unsigned long after = 0;
        unsigned char *data = nullptr;
        if (XGetWindowProperty(x->dpy, w, prop, 0, 64, False, type, &actualType, &actualFormat,
                               n, &after, &data) != Success || !data || *n == 0 || actualFormat != 32) {
            if (data)
                XFree(data);
            return nullptr;
        }
        return data;
    };

    unsigned long n = 0;
    unsigned char *data = readProp(x->root, x->netActiveWindow, XA_WINDOW, &n);
    if (!data)
        return false;
    const Window active = reinterpret_cast<Window *>(data)[0];
    XFree(data);
    if (!active)
        return false;

    // The shell's own desktop window is fullscreen too: ignore our process.
    if (unsigned char *pid = readProp(active, x->netWmPid, XA_CARDINAL, &n)) {
        const unsigned long winPid = reinterpret_cast<unsigned long *>(pid)[0];
        XFree(pid);
        if (winPid == static_cast<unsigned long>(getpid()))
            return false;
    }

    bool fullscreen = false;
    if (unsigned char *state = readProp(active, x->netWmState, XA_ATOM, &n)) {
        const Atom *atoms = reinterpret_cast<Atom *>(state);
        for (unsigned long i = 0; i < n; ++i) {
            if (atoms[i] == x->netWmStateFullscreen) {
                fullscreen = true;
                break;
            }
        }
        XFree(state);
    }
    return fullscreen;
}

bool IdleWatcher::isInhibited() const
{
    return (m_saver && m_saver->inhibitorCount() > 0) || m_logindIdleInhibited || activeWindowFullscreen();
}

void IdleWatcher::pollLogindIdleInhibit()
{
    QDBusConnection sys = QDBusConnection::systemBus();
    if (!sys.isConnected())
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(kLogin1, kLogin1Path,
                                                      "org.freedesktop.DBus.Properties", "Get");
    msg << QString(kLogin1Manager) << QString("BlockInhibited");
    auto *w = new QDBusPendingCallWatcher(sys.asyncCall(msg, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        QDBusPendingReply<QDBusVariant> reply = *call;
        if (!reply.isError())
            m_logindIdleInhibited = reply.value().variant().toString().split(':').contains("idle");
        call->deleteLater();
    });
}

void IdleWatcher::pollXprintidle()
{
    if (m_xprintidle && m_xprintidle->state() == QProcess::NotRunning)
        m_xprintidle->start("xprintidle", {});
}

void IdleWatcher::pollWaylandIdle()
{
    if (!m_waylandMode || m_waylandIdle->isAvailable())
        return;
    // Compositors without ext-idle-notify-v1: idle time via D-Bus (org.gnome.Mutter.IdleMonitor)
    QDBusConnection sess = QDBusConnection::sessionBus();
    if (!sess.isConnected()) {
        m_waylandSessionIdleMs = -1; // never keep a stale value
    } else {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("org.gnome.Mutter.IdleMonitor"),
            QStringLiteral("/org/gnome/Mutter/IdleMonitor/Core"),
            QStringLiteral("org.gnome.Mutter.IdleMonitor"),
            QStringLiteral("GetIdletime"));
        auto *w = new QDBusPendingCallWatcher(sess.asyncCall(msg, 1000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
            QDBusPendingReply<qulonglong> reply = *call;
            // On failure the idle time is unknown; never keep a stale value.
            m_waylandSessionIdleMs = reply.isError() ? -1 : static_cast<qint64>(reply.value());
            call->deleteLater();
        });
    }
}

void IdleWatcher::setScreenOff(bool off)
{
    m_screenIsOff = off;
    if (x->dpy) {
        QProcess::startDetached("xset", {"dpms", "force", off ? "off" : "on"});
    } else if (m_waylandMode) {
        // m_blankedOutputs holds what still has to be switched back on; an entry only leaves
        // the list once the command reports success, so tick() retries a failed restore.
        if (!QStandardPaths::findExecutable(QStringLiteral("wlopm")).isEmpty()) {
            if (off) {
                m_blankedOutputs = QStringList{QStringLiteral("*")};
                QProcess::startDetached(QStringLiteral("wlopm"), {QStringLiteral("--off"), QStringLiteral("*")});
            } else {
                restoreOutput(QStringLiteral("wlopm"), {QStringLiteral("--on"), QStringLiteral("*")},
                              QStringLiteral("*"));
            }
        } else if (!QStandardPaths::findExecutable(QStringLiteral("wlr-randr")).isEmpty()) {
            QStringList outputs = m_blankedOutputs;
            // Switching on only retries what is still off: an output that is back may have moved
            if (off) {
                for (QScreen *scr : QGuiApplication::screens()) {
                    if (!scr || scr->name().isEmpty())
                        continue;
                    if (!outputs.contains(scr->name()))
                        outputs << scr->name();
                    m_outputPositions.insert(scr->name(), scr->geometry().topLeft());
                }
            }
            m_blankedOutputs = outputs;
            if (off) {
                const QStringList args = wlrRandrPowerArgs(outputs, true);
                if (!args.isEmpty())
                    QProcess::startDetached(QStringLiteral("wlr-randr"), args);
            } else {
                // One command per output: wlr-randr applies nothing when any name is unknown
                for (const QString &name : std::as_const(outputs))
                    restoreOutput(QStringLiteral("wlr-randr"), wlrRandrPowerArgs({name}, false, m_outputPositions), name);
            }
        }
    }
}

void IdleWatcher::restoreOutput(const QString &program, const QStringList &args, const QString &name)
{
    AsyncProc::run(program, args, this, [this, name](int code, const QString &, const QString &err) {
        // A disconnected output cannot be restored: forget it instead of retrying forever.
        // Ignore a late answer when the screen has been blanked again in the meantime.
        if (!m_screenIsOff && (code == 0 || err.contains(QLatin1String("unknown output"))))
            m_blankedOutputs.removeAll(name);
    }, 5000);
}

void IdleWatcher::tick()
{
    readSettings();
    pollLogindIdleInhibit();
    pollWaylandIdle();
    pollXprintidle();

    const qint64 idle = idleMs();
    if (idle < 0)
        return;
    emit idleTick(idle, isInhibited());
    const Decision d = evaluate(idle, m_screenOffMin, m_lockMin, !m_locked && isInhibited(), m_locked);

    if (d.screenOff && !m_screenIsOff)
        setScreenOff(true);
    else if (!d.screenOff && (m_screenIsOff || !m_blankedOutputs.isEmpty())) {
        if (m_waylandMode)
            setScreenOff(false); // wlopm/wlr-randr outputs stay off until told otherwise
        else
            m_screenIsOff = false; // input already woke the monitor
    }

    if (d.lock && !m_lockFired) {
        m_lockFired = true;
        emit lockRequested();
    } else if (!d.lock) {
        m_lockFired = false;
    }

    if (!SettingsExtra::sleepIsDue(idle, m_sleepMin, isInhibited())) {
        if (m_sleepMin <= 0 || idle < qint64(m_sleepMin) * 60000)
            m_sleepFired = false;
    } else if (!m_sleepFired) {
        m_sleepFired = true;
        QProcess::startDetached("systemctl", {"suspend"}); // locks first, see onPrepareForSleep()
    }
}

void IdleWatcher::setLocked(bool locked)
{
    if (m_locked == locked)
        return;
    m_locked = locked;
    m_lockedSinceMs = monotonicMs();
    if (!locked)
        m_lastActivityMs = monotonicMs();
    emit lockedChanged(locked);

    if (!m_sessionPath.isEmpty()) {
        QDBusMessage msg = QDBusMessage::createMethodCall(kLogin1, m_sessionPath, kLogin1Session, "SetLockedHint");
        msg << locked;
        QDBusConnection::systemBus().asyncCall(msg);
    }
}

// --- logind: lock before sleep ----------------------------------------------

void IdleWatcher::takeSleepDelayLock()
{
    if (m_sleepFd.isValid())
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(kLogin1, kLogin1Path, kLogin1Manager, "Inhibit");
    msg << QString("sleep") << QString("Arento") << QString("Lock screen") << QString("delay");
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        QDBusPendingReply<QDBusUnixFileDescriptor> reply = *call;
        if (!reply.isError() && reply.value().isValid())
            m_sleepFd = reply.value();
        call->deleteLater();
    });
}

void IdleWatcher::releaseSleepDelayLock()
{
    // Dropping the last copy closes the fd, which lets logind suspend.
    m_sleepFd = QDBusUnixFileDescriptor();
}

void IdleWatcher::onPrepareForSleep(bool start)
{
    if (!m_sleepReleaseTimer) {
        m_sleepReleaseTimer = new QTimer(this);
        m_sleepReleaseTimer->setSingleShot(true);
        m_sleepReleaseTimer->setInterval(500);
        connect(m_sleepReleaseTimer, &QTimer::timeout, this, &IdleWatcher::releaseSleepDelayLock);
    }
    if (start) {
        if (!m_locked)
            emit lockRequested();
        // Give the lock window time to map and paint before the delay lock
        // is released, so the desktop never flashes on resume.
        m_sleepReleaseTimer->start();
    } else {
        // Cancel any pending release from a fast/aborted suspend so m_sleepFd is not dropped.
        m_sleepReleaseTimer->stop();
        simulateActivity();
        takeSleepDelayLock();
    }
}

// --- logind: loginctl lock-session / unlock-session --------------------------

void IdleWatcher::resolveSession()
{
    const QString id = qEnvironmentVariable("XDG_SESSION_ID");
    QDBusMessage msg = QDBusMessage::createMethodCall(kLogin1, kLogin1Path, kLogin1Manager, "GetSession");
    msg << (id.isEmpty() ? QString("auto") : id);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        QDBusPendingReply<QDBusObjectPath> reply = *call;
        call->deleteLater();
        if (reply.isError())
            return;
        m_sessionPath = reply.value().path();
        QDBusConnection sys = QDBusConnection::systemBus();
        sys.connect(kLogin1, m_sessionPath, kLogin1Session, "Lock", this, SLOT(onSessionLock()));
        sys.connect(kLogin1, m_sessionPath, kLogin1Session, "Unlock", this, SLOT(onSessionUnlock()));
        if (m_locked) {
            QDBusMessage hint = QDBusMessage::createMethodCall(kLogin1, m_sessionPath, kLogin1Session, "SetLockedHint");
            hint << true;
            sys.asyncCall(hint);
        }
    });
}

void IdleWatcher::onSessionLock()
{
    emit lockRequested();
}

void IdleWatcher::onSessionUnlock()
{
    // Only privileged callers (polkit org.freedesktop.login1.lock-sessions)
    // can make logind emit Unlock.
    emit unlockRequested();
}
