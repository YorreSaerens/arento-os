#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

// The windows of other apps in a Wayland session, as the compositor lists them
// (wlr-foreign-toplevel-management). X11WindowTracker does this for the X11 session.
class WaylandToplevels : public QObject
{
    Q_OBJECT
public:
    struct Window {
        int id = 0;
        QString title;
        QString appId; // "firefox-esr", "org.gnome.Calculator"
        bool minimized = false;
        bool active = false;
    };

    explicit WaylandToplevels(QObject *parent = nullptr);
    ~WaylandToplevels() override;

    // False when the compositor does not have the protocol (or outside a Wayland session)
    bool isAvailable() const { return m_manager != nullptr; }
    QList<Window> windows() const { return m_windows; } // last used first
    void activate(int id);
    void close(int id);

signals:
    void changed();

private:
    struct Events; // the C callbacks of the protocol

    int indexOf(void *handle) const;

    QList<Window> m_windows;
    QHash<int, void *> m_handles;
    int m_nextId = 0;
    void *m_registry = nullptr;
    void *m_seat = nullptr;
    void *m_manager = nullptr;
};
