#include "waylandidle.h"

#include <QElapsedTimer>
#include <QGuiApplication>

#if defined(ARENTO_HAS_WAYLAND_CLIENT)
#include <cstring>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <qpa/qplatformnativeinterface.h>
#endif

namespace {

qint64 steadyMs()
{
    QElapsedTimer t;
    t.start();
    return t.msecsSinceReference();
}

} // namespace

#if defined(ARENTO_HAS_WAYLAND_CLIENT)
namespace {
// Self-contained ext-idle-notify-v1 (version 1) wire protocol binding, as for wlr-layer-shell
// in displaybackend.cpp: no dependency on wayland-scanner or wayland-protocols.
const struct wl_message ext_idle_notification_v1_requests[] = {
    { "destroy", "", nullptr },
};
const struct wl_message ext_idle_notification_v1_events[] = {
    { "idled", "", nullptr },
    { "resumed", "", nullptr },
};
const struct wl_interface ext_idle_notification_v1_interface = {
    "ext_idle_notification_v1", 1,
    1, ext_idle_notification_v1_requests,
    2, ext_idle_notification_v1_events,
};

const struct wl_interface *ext_idle_get_notification_types[] = {
    &ext_idle_notification_v1_interface,
    nullptr,
    &wl_seat_interface,
};
const struct wl_message ext_idle_notifier_v1_requests[] = {
    { "destroy", "", nullptr },
    { "get_idle_notification", "nuo", ext_idle_get_notification_types },
};
const struct wl_interface ext_idle_notifier_v1_interface = {
    "ext_idle_notifier_v1", 1,
    2, ext_idle_notifier_v1_requests,
    0, nullptr,
};

struct IdleNotificationListener {
    void (*idled)(void *data, void *notification);
    void (*resumed)(void *data, void *notification);
};

// Both interfaces have their destructor request at opcode 0
void destroyIdleProxy(void *proxy)
{
    auto *p = static_cast<wl_proxy *>(proxy);
    wl_proxy_marshal_flags(p, 0, nullptr, wl_proxy_get_version(p), WL_MARSHAL_FLAG_DESTROY);
}
} // namespace

struct WaylandIdleNotifier::Events {
    static void global(void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t)
    {
        auto *self = static_cast<WaylandIdleNotifier *>(data);
        if (!self->m_notifier && std::strcmp(iface, ext_idle_notifier_v1_interface.name) == 0)
            self->m_notifier = wl_registry_bind(reg, name, &ext_idle_notifier_v1_interface, 1);
        else if (!self->m_seat && std::strcmp(iface, wl_seat_interface.name) == 0)
            self->m_seat = wl_registry_bind(reg, name, &wl_seat_interface, 1);
    }
    static void globalRemove(void *, wl_registry *, uint32_t) {}
    static void idled(void *data, void *)
    {
        static_cast<WaylandIdleNotifier *>(data)->m_state.idled(steadyMs());
    }
    static void resumed(void *data, void *)
    {
        auto *self = static_cast<WaylandIdleNotifier *>(data);
        self->m_state.resumed();
        emit self->resumed();
    }
};
#endif

WaylandIdleNotifier::WaylandIdleNotifier(QObject *parent)
    : QObject(parent)
{
#if defined(ARENTO_HAS_WAYLAND_CLIENT)
    if (!QGuiApplication::platformName().contains(QLatin1String("wayland"), Qt::CaseInsensitive))
        return;
    auto *pni = QGuiApplication::platformNativeInterface();
    auto *display = pni ? static_cast<wl_display *>(pni->nativeResourceForIntegration("wl_display")) : nullptr;
    if (!display)
        return;
    auto *registry = wl_display_get_registry(display);
    if (!registry)
        return;
    m_registry = registry;
    static const wl_registry_listener registryListener = { Events::global, Events::globalRemove };
    wl_registry_add_listener(registry, &registryListener, this);
    wl_display_roundtrip(display);
    if (!m_notifier || !m_seat)
        return;
    m_notification = wl_proxy_marshal_flags(static_cast<wl_proxy *>(m_notifier), 1,
                                            &ext_idle_notification_v1_interface, 1, 0, nullptr,
                                            IdleNotifyState::kTimeoutMs, m_seat);
    if (!m_notification)
        return;
    static const IdleNotificationListener listener = { Events::idled, Events::resumed };
    wl_proxy_add_listener(static_cast<wl_proxy *>(m_notification),
                          reinterpret_cast<void (**)(void)>(const_cast<IdleNotificationListener *>(&listener)),
                          this);
    wl_display_flush(display);
#endif
}

WaylandIdleNotifier::~WaylandIdleNotifier()
{
#if defined(ARENTO_HAS_WAYLAND_CLIENT)
    // Once Qt is gone the display connection (and with it every proxy) is gone too
    if (!QGuiApplication::instance())
        return;
    if (m_notification)
        destroyIdleProxy(m_notification);
    if (m_notifier)
        destroyIdleProxy(m_notifier);
    if (m_seat)
        wl_seat_destroy(static_cast<wl_seat *>(m_seat));
    if (m_registry)
        wl_registry_destroy(static_cast<wl_registry *>(m_registry));
#endif
}

qint64 WaylandIdleNotifier::idleMs() const
{
    return isAvailable() ? m_state.idleMs(steadyMs()) : -1;
}
