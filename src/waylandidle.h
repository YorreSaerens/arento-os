#pragma once

#include <QObject>

// Turns the idled/resumed events of ext-idle-notify-v1 into an idle time.
struct IdleNotifyState {
    // Short on purpose: every configured screen-off/lock time is derived from this one notification
    static constexpr quint32 kTimeoutMs = 1000;
    qint64 since = -1; // monotonic ms of the last input while idle, -1 while the user is active

    void idled(qint64 now) { since = now - kTimeoutMs; }
    void resumed() { since = -1; }
    qint64 idleMs(qint64 now) const { return since < 0 ? 0 : now - since; }
};

// Session-wide idle time from the Wayland compositor: it sees input for every client, unlike
// Qt events, which only arrive while one of our own windows has the focus.
class WaylandIdleNotifier : public QObject
{
    Q_OBJECT
public:
    explicit WaylandIdleNotifier(QObject *parent = nullptr);
    ~WaylandIdleNotifier() override;

    // False without ext-idle-notify-v1 (or outside a Wayland session)
    bool isAvailable() const { return m_notification != nullptr; }
    qint64 idleMs() const; // -1 when unavailable

signals:
    void resumed();

private:
    struct Events; // the C callbacks of the protocol

    IdleNotifyState m_state;
    void *m_registry = nullptr;
    void *m_seat = nullptr;
    void *m_notifier = nullptr;
    void *m_notification = nullptr;
};
