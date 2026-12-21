#pragma once

#include <QObject>
#include <QHash>
#include <QPoint>
#include <QString>
#include <QStringList>
#include <QDBusContext>
#include <QDBusUnixFileDescriptor>

class WaylandIdleNotifier;
class QTimer;
class QProcess;
class QDBusServiceWatcher;
class IdleWatcher;

// org.freedesktop.ScreenSaver on the session bus (paths /ScreenSaver and
// /org/freedesktop/ScreenSaver). Browsers and video players call Inhibit()
// while playing video, so the session neither blanks nor locks.
class ScreenSaverService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")
public:
    explicit ScreenSaverService(IdleWatcher *watcher);
    bool registerOnBus();
    int inhibitorCount() const { return m_inhibitors.size(); }

    // In-process API with the same semantics as the D-Bus methods.
    uint addInhibitor(const QString &owner, const QString &app, const QString &reason);
    void removeInhibitor(uint cookie);

public slots:
    uint Inhibit(const QString &applicationName, const QString &reason);
    void UnInhibit(uint cookie);
    void Lock();
    bool GetActive();
    bool SetActive(bool active);
    uint GetActiveTime();
    uint GetSessionIdleTime();
    void SimulateUserActivity();

signals:
    void ActiveChanged(bool active);

private:
    struct Inhibitor { QString owner; QString app; QString reason; };
    void ownerVanished(const QString &service);

    IdleWatcher *m_watcher;
    QHash<uint, Inhibitor> m_inhibitors;
    uint m_nextCookie = 1;
    QDBusServiceWatcher *m_ownerWatcher = nullptr;
};

// Windows-like idle handling: turns the screen off after
// power/screenOffMinutes and locks after security/lockAfterMinutes of
// inactivity (0 = never), unless a fullscreen window is active or an idle
// inhibitor is held. Also locks before suspend (logind PrepareForSleep with a
// delay inhibitor) and follows logind Session.Lock/Unlock.
class IdleWatcher : public QObject
{
    Q_OBJECT
public:
    explicit IdleWatcher(QObject *parent = nullptr);
    ~IdleWatcher() override;

    struct Decision { bool screenOff = false; bool lock = false; };
    // Pure policy, unit tested: what should happen at this idle time.
    static Decision evaluate(qint64 idleMs, int screenOffMinutes, int lockAfterMinutes,
                             bool inhibited, bool locked);
    // wlr-randr takes no wildcard: one "--output NAME --on/--off" group per output.
    static QStringList wlrRandrPowerArgs(const QStringList &outputs, bool off,
                                         const QHash<QString, QPoint> &positions = {});

    void setLocked(bool locked);
    bool isLocked() const { return m_locked; }
    qint64 idleMs() const;
    qint64 lockedSeconds() const;
    void simulateActivity();
    bool isInhibited() const;
    bool activeWindowFullscreen() const;
    int screenOffMinutes() const { return m_screenOffMin; }
    int lockAfterMinutes() const { return m_lockMin; }

signals:
    void lockRequested();
    void unlockRequested();
    void lockedChanged(bool locked);
    void idleTick(qint64 idleMs, bool inhibited); // every few seconds

private slots:
    void onPrepareForSleep(bool start);
    void onSessionLock();
    void onSessionUnlock();

private:
    void tick();
    void readSettings();
    void applyServerTimeouts();
    void setScreenOff(bool off);
    void restoreOutput(const QString &program, const QStringList &args, const QString &name);
    void takeSleepDelayLock();
    void releaseSleepDelayLock();
    void resolveSession();
    void pollLogindIdleInhibit();
    void pollWaylandIdle();
    void pollXprintidle();
    qint64 serverIdleMs() const;

    struct X11State;
    X11State *x = nullptr;
    QTimer *m_timer = nullptr;
    QTimer *m_sleepReleaseTimer = nullptr;
    ScreenSaverService *m_saver = nullptr;
    QProcess *m_xprintidle = nullptr;
    qint64 m_xprintidleMs = -1;
    qint64 m_lastActivityMs = 0;
    qint64 m_lockedSinceMs = 0;
    int m_screenOffMin = 10;
    int m_lockMin = 15;
    int m_sleepMin = 0;
    bool m_sleepFired = false; // once per idle period: waking up does not reset the idle time
    bool m_locked = false;
    bool m_screenIsOff = false;
    bool m_lockFired = false;
    bool m_logindIdleInhibited = false;
    bool m_waylandMode = false;
    WaylandIdleNotifier *m_waylandIdle = nullptr; // set in Wayland mode only
    qint64 m_waylandSessionIdleMs = -1;
    // Outputs disabled through wlr-randr; they leave QGuiApplication::screens().
    QStringList m_blankedOutputs;
    QHash<QString, QPoint> m_outputPositions; // as they were before blanking
    QString m_sessionPath;
    QDBusUnixFileDescriptor m_sleepFd;
};
