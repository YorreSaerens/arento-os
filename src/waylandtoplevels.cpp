#include "waylandtoplevels.h"

#include <QGuiApplication>

#if defined(ARENTO_HAS_WAYLAND_CLIENT)
#include <cstring>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <qpa/qplatformnativeinterface.h>

namespace {
// Self-contained wlr-foreign-toplevel-management-unstable-v1 (version 1) wire protocol binding, as
// in waylandidle.cpp: no dependency on wayland-scanner or wlr-protocols.
const struct wl_interface *seatTypes[] = { &wl_seat_interface };
const struct wl_interface *outputTypes[] = { &wl_output_interface };
const struct wl_interface *rectangleTypes[] = { &wl_surface_interface, nullptr, nullptr, nullptr, nullptr };

const struct wl_message handleRequests[] = {
    { "set_maximized", "", nullptr },
    { "unset_maximized", "", nullptr },
    { "set_minimized", "", nullptr },
    { "unset_minimized", "", nullptr },
    { "activate", "o", seatTypes },
    { "close", "", nullptr },
    { "set_rectangle", "oiiii", rectangleTypes },
    { "destroy", "", nullptr },
};
const struct wl_message handleEvents[] = {
    { "title", "s", rectangleTypes + 1 },
    { "app_id", "s", rectangleTypes + 1 },
    { "output_enter", "o", outputTypes },
    { "output_leave", "o", outputTypes },
    { "state", "a", rectangleTypes + 1 },
    { "done", "", nullptr },
    { "closed", "", nullptr },
};
const struct wl_interface handleInterface = { "zwlr_foreign_toplevel_handle_v1", 1, 8, handleRequests, 7, handleEvents };

const struct wl_interface *toplevelTypes[] = { &handleInterface };
const struct wl_message managerRequests[] = { { "stop", "", nullptr } };
const struct wl_message managerEvents[] = {
    { "toplevel", "n", toplevelTypes },
    { "finished", "", nullptr },
};
const struct wl_interface managerInterface = { "zwlr_foreign_toplevel_manager_v1", 1, 1, managerRequests, 2, managerEvents };

enum HandleRequest { UnsetMinimized = 3, Activate = 4, Close = 5, Destroy = 7 };
enum HandleState { Minimized = 1, Activated = 2 };

void send(void *proxy, uint32_t request, void *object = nullptr)
{
    auto *p = static_cast<wl_proxy *>(proxy);
    const uint32_t flags = request == Destroy ? WL_MARSHAL_FLAG_DESTROY : 0;
    if (object)
        wl_proxy_marshal_flags(p, request, nullptr, wl_proxy_get_version(p), flags, object);
    else
        wl_proxy_marshal_flags(p, request, nullptr, wl_proxy_get_version(p), flags);
}

wl_display *display()
{
    auto *pni = QGuiApplication::platformNativeInterface();
    return pni ? static_cast<wl_display *>(pni->nativeResourceForIntegration("wl_display")) : nullptr;
}
} // namespace

struct WaylandToplevels::Events {
    struct HandleListener {
        void (*title)(void *, void *, const char *);
        void (*appId)(void *, void *, const char *);
        void (*outputEnter)(void *, void *, wl_output *);
        void (*outputLeave)(void *, void *, wl_output *);
        void (*state)(void *, void *, wl_array *);
        void (*done)(void *, void *);
        void (*closed)(void *, void *);
    };
    struct ManagerListener {
        void (*toplevel)(void *, void *, void *);
        void (*finished)(void *, void *);
    };

    static Window *find(void *data, void *handle)
    {
        auto *self = static_cast<WaylandToplevels *>(data);
        const int at = self->indexOf(handle);
        return at < 0 ? nullptr : &self->m_windows[at];
    }
    static void title(void *data, void *handle, const char *text)
    {
        if (auto *w = find(data, handle))
            w->title = QString::fromUtf8(text);
    }
    static void appId(void *data, void *handle, const char *text)
    {
        if (auto *w = find(data, handle))
            w->appId = QString::fromUtf8(text);
    }
    static void output(void *, void *, wl_output *) {}
    static void state(void *data, void *handle, wl_array *states)
    {
        auto *self = static_cast<WaylandToplevels *>(data);
        const int at = self->indexOf(handle);
        if (at < 0)
            return;
        Window &w = self->m_windows[at];
        w.minimized = w.active = false;
        const auto *value = static_cast<const uint32_t *>(states->data);
        for (size_t i = 0; i < states->size / sizeof(uint32_t); ++i) {
            w.minimized = w.minimized || value[i] == Minimized;
            w.active = w.active || value[i] == Activated;
        }
        if (w.active)
            self->m_windows.move(at, 0);
    }
    static void done(void *data, void *) { emit static_cast<WaylandToplevels *>(data)->changed(); }
    static void closed(void *data, void *handle)
    {
        auto *self = static_cast<WaylandToplevels *>(data);
        const int at = self->indexOf(handle);
        if (at >= 0) {
            self->m_handles.remove(self->m_windows.at(at).id);
            self->m_windows.removeAt(at);
        }
        send(handle, Destroy);
        emit self->changed();
    }
    static void toplevel(void *data, void *, void *handle)
    {
        auto *self = static_cast<WaylandToplevels *>(data);
        Window w;
        w.id = ++self->m_nextId;
        self->m_windows.append(w);
        self->m_handles.insert(w.id, handle);
        static const HandleListener listener = { title, appId, output, output, state, done, closed };
        wl_proxy_add_listener(static_cast<wl_proxy *>(handle),
                              reinterpret_cast<void (**)(void)>(const_cast<HandleListener *>(&listener)), self);
    }
    static void finished(void *data, void *manager)
    {
        static_cast<WaylandToplevels *>(data)->m_manager = nullptr;
        wl_proxy_destroy(static_cast<wl_proxy *>(manager));
    }
    static void global(void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t)
    {
        auto *self = static_cast<WaylandToplevels *>(data);
        if (!self->m_seat && std::strcmp(iface, wl_seat_interface.name) == 0) {
            self->m_seat = wl_registry_bind(reg, name, &wl_seat_interface, 1);
        } else if (!self->m_manager && std::strcmp(iface, managerInterface.name) == 0) {
            self->m_manager = wl_registry_bind(reg, name, &managerInterface, 1);
            // Before the next event: the first windows follow the bind at once
            static const ManagerListener listener = { toplevel, finished };
            wl_proxy_add_listener(static_cast<wl_proxy *>(self->m_manager),
                                  reinterpret_cast<void (**)(void)>(const_cast<ManagerListener *>(&listener)), self);
        }
    }
    static void globalRemove(void *, wl_registry *, uint32_t) {}
};
#endif

WaylandToplevels::WaylandToplevels(QObject *parent)
    : QObject(parent)
{
#if defined(ARENTO_HAS_WAYLAND_CLIENT)
    if (!QGuiApplication::platformName().contains(QLatin1String("wayland"), Qt::CaseInsensitive))
        return;
    wl_display *connection = display();
    auto *registry = connection ? wl_display_get_registry(connection) : nullptr;
    if (!registry)
        return;
    m_registry = registry;
    static const wl_registry_listener listener = { Events::global, Events::globalRemove };
    wl_registry_add_listener(registry, &listener, this);
    wl_display_roundtrip(connection);
#endif
}

WaylandToplevels::~WaylandToplevels()
{
#if defined(ARENTO_HAS_WAYLAND_CLIENT)
    // Once Qt is gone the display connection (and with it every proxy) is gone too
    if (!QGuiApplication::instance())
        return;
    for (void *handle : std::as_const(m_handles))
        send(handle, Destroy);
    if (m_manager)
        wl_proxy_destroy(static_cast<wl_proxy *>(m_manager));
    if (m_seat)
        wl_seat_destroy(static_cast<wl_seat *>(m_seat));
    if (m_registry)
        wl_registry_destroy(static_cast<wl_registry *>(m_registry));
#endif
}

int WaylandToplevels::indexOf(void *handle) const
{
    const int id = m_handles.key(handle, -1);
    for (int i = 0; i < m_windows.size(); ++i) {
        if (m_windows.at(i).id == id)
            return i;
    }
    return -1;
}

void WaylandToplevels::activate(int id)
{
#if defined(ARENTO_HAS_WAYLAND_CLIENT)
    void *handle = m_handles.value(id);
    if (!handle || !m_seat)
        return;
    send(handle, UnsetMinimized);
    send(handle, Activate, m_seat);
    wl_display_flush(display());
#else
    Q_UNUSED(id)
#endif
}

void WaylandToplevels::close(int id)
{
#if defined(ARENTO_HAS_WAYLAND_CLIENT)
    if (void *handle = m_handles.value(id)) {
        send(handle, Close);
        wl_display_flush(display());
    }
#else
    Q_UNUSED(id)
#endif
}
