#include "displaybackend.h"
#include <QGuiApplication>
#include <QScreen>
#include <QWidget>
#include <QWindow>
#include <QProcess>
#include <QStandardPaths>
#include <QDir>
#include <QSaveFile>
#include <QSettings>
#include <QVariant>
#include <QHash>
#include <cstring>

#include <X11/Xlib.h>
#include <X11/Xatom.h>
// Avoid X11 macro collisions with Qt enums
#undef None
#undef Bool
#undef Status

#if defined(ARENTO_HAS_LAYERSHELLQT)
#include <LayerShellQt/Window>
#elif defined(ARENTO_HAS_WLR_LAYER_SHELL)
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <qpa/qplatformnativeinterface.h>
#endif

namespace {

#if defined(ARENTO_HAS_WLR_LAYER_SHELL) && !defined(ARENTO_HAS_LAYERSHELLQT)
// Self-contained zwlr_layer_shell_v1 / zwlr_layer_surface_v1 wire protocol binding
// Matches wlr-layer-shell-unstable-v1.xml (v1..v4) without external scanner dependencies.
struct zwlr_layer_shell_v1;
struct zwlr_layer_surface_v1;

static const struct wl_interface *wlr_layer_shell_get_surface_types[] = {
    nullptr, // filled at runtime with &zwlr_layer_surface_v1_interface
    &wl_surface_interface,
    &wl_output_interface,
    nullptr,
    nullptr,
};

static const struct wl_message zwlr_layer_surface_v1_requests[] = {
    { "set_size", "uu", nullptr },
    { "set_anchor", "u", nullptr },
    { "set_exclusive_zone", "i", nullptr },
    { "set_margin", "iiii", nullptr },
    { "set_keyboard_interactivity", "u", nullptr },
    { "get_popup", "o", nullptr },
    { "ack_configure", "u", nullptr },
    { "destroy", "", nullptr },
    { "set_layer", "u", nullptr },
};

static const struct wl_message zwlr_layer_surface_v1_events[] = {
    { "configure", "uuu", nullptr },
    { "closed", "", nullptr },
};

static const struct wl_interface zwlr_layer_surface_v1_interface = {
    "zwlr_layer_surface_v1", 4,
    9, zwlr_layer_surface_v1_requests,
    2, zwlr_layer_surface_v1_events,
};

static const struct wl_message zwlr_layer_shell_v1_requests[] = {
    { "get_layer_surface", "no?ous", wlr_layer_shell_get_surface_types },
    { "destroy", "", nullptr },
};

static const struct wl_interface zwlr_layer_shell_v1_interface = {
    "zwlr_layer_shell_v1", 4,
    2, zwlr_layer_shell_v1_requests,
    0, nullptr,
};

struct zwlr_layer_surface_v1_listener {
    void (*configure)(void *data, struct zwlr_layer_surface_v1 *surface,
                      uint32_t serial, uint32_t width, uint32_t height);
    void (*closed)(void *data, struct zwlr_layer_surface_v1 *surface);
};

struct WlrLayerClient {
    wl_display *display = nullptr;
    wl_registry *registry = nullptr;
    zwlr_layer_shell_v1 *shell = nullptr;
    uint32_t shellVersion = 0;
    bool hasFractionalScaleV1 = false;
    bool hasColorManagementV1 = false;
    QHash<QWidget *, zwlr_layer_surface_v1 *> surfaces;
    QHash<QWidget *, QPair<wl_surface *, wl_output *>> boundTo;
    QSet<QWidget *> watched;

    static WlrLayerClient &instance()
    {
        static WlrLayerClient c;
        return c;
    }

    static void onRegistryGlobal(void *data, wl_registry *reg, uint32_t name,
                                 const char *iface, uint32_t version)
    {
        auto *self = static_cast<WlrLayerClient *>(data);
        if (std::strcmp(iface, "zwlr_layer_shell_v1") == 0) {
            wlr_layer_shell_get_surface_types[0] = &zwlr_layer_surface_v1_interface;
            self->shellVersion = qMin<uint32_t>(version, 4);
            self->shell = static_cast<zwlr_layer_shell_v1 *>(
                wl_registry_bind(reg, name, &zwlr_layer_shell_v1_interface, self->shellVersion));
        } else if (std::strcmp(iface, "wp_fractional_scale_manager_v1") == 0) {
            self->hasFractionalScaleV1 = true;
        } else if (std::strcmp(iface, "wp_color_manager_v1") == 0) {
            self->hasColorManagementV1 = true;
        }
    }

    static void onRegistryRemove(void *, wl_registry *, uint32_t) {}

    static void onLayerConfigure(void *data, zwlr_layer_surface_v1 *ls,
                                 uint32_t serial, uint32_t width, uint32_t height)
    {
        // Opcode 6: ack_configure(serial)
        wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(ls), 6, nullptr,
                               wl_proxy_get_version(reinterpret_cast<wl_proxy *>(ls)), 0, serial);
        auto *w = static_cast<QWidget *>(data);
        if (w && width > 0 && height > 0) {
            w->resize(static_cast<int>(width), static_cast<int>(height));
        }
    }

    static void onLayerClosed(void *data, zwlr_layer_surface_v1 *ls)
    {
        auto *w = static_cast<QWidget *>(data);
        if (w)
            WlrLayerClient::instance().surfaces.remove(w);
        if (ls) {
            wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(ls), 7, nullptr,
                                   wl_proxy_get_version(reinterpret_cast<wl_proxy *>(ls)),
                                   WL_MARSHAL_FLAG_DESTROY);
        }
    }

    bool boundAttempted = false;

    bool ensureBound()
    {
        if (shell) return true;
        if (boundAttempted) return false;
        boundAttempted = true;
        auto *pni = QGuiApplication::platformNativeInterface();
        if (!pni) return false;
        display = static_cast<wl_display *>(pni->nativeResourceForIntegration("wl_display"));
        if (!display) return false;
        wlr_layer_shell_get_surface_types[0] = &zwlr_layer_surface_v1_interface;
        static const wl_registry_listener regListener = { onRegistryGlobal, onRegistryRemove };
        registry = wl_display_get_registry(display);
        if (!registry) return false;
        wl_registry_add_listener(registry, &regListener, this);
        wl_display_roundtrip(display);
        return shell != nullptr;
    }

    bool attachSurface(QWidget *w, const DisplayBackend::LayerSurfaceConfig &cfg)
    {
        if (!w || !ensureBound()) return false;
        auto *pni = QGuiApplication::platformNativeInterface();
        if (!pni) return false;
        w->winId();
        QWindow *qw = w->windowHandle();
        if (!qw) return false;
        if (cfg.screen)
            qw->setScreen(cfg.screen);

        auto *wlSurf = static_cast<wl_surface *>(pni->nativeResourceForWindow("surface", qw));
        if (!wlSurf && !qw->isVisible()) {
            // Hiding a window throws its wl_surface away, and Qt makes the next one only while it
            // shows the window: too late, the role has to be there before the first picture
            qw->destroy();
            qw->create();
            wlSurf = static_cast<wl_surface *>(pni->nativeResourceForWindow("surface", qw));
        }
        if (!wlSurf) return false;

        wl_output *wlOut = nullptr;
        QScreen *scr = cfg.screen ? cfg.screen : QGuiApplication::primaryScreen();
        if (scr)
            wlOut = static_cast<wl_output *>(pni->nativeResourceForScreen("output", scr));

        bool created = false;
        zwlr_layer_surface_v1 *ls = surfaces.value(w, nullptr);
        // A layer surface belongs to the wl_surface and output it was created with: hiding a
        // widget replaces the former, and the latter cannot be changed afterwards
        if (ls && boundTo.value(w) != qMakePair(wlSurf, wlOut)) {
            dropSurface(w);
            ls = nullptr;
        }
        if (!ls) {
            const QByteArray ns = cfg.scope.toUtf8();
            ls = reinterpret_cast<zwlr_layer_surface_v1 *>(wl_proxy_marshal_flags(
                reinterpret_cast<wl_proxy *>(shell), 0, &zwlr_layer_surface_v1_interface,
                shellVersion, 0, nullptr, wlSurf, wlOut,
                DisplayBackend::toWlrLayer(cfg.role), ns.constData()));
            if (!ls) return false;
            static const zwlr_layer_surface_v1_listener lsListener = { onLayerConfigure, onLayerClosed };
            wl_proxy_add_listener(reinterpret_cast<wl_proxy *>(ls),
                                  reinterpret_cast<void (**)(void)>(const_cast<zwlr_layer_surface_v1_listener *>(&lsListener)),
                                  w);
            surfaces.insert(w, ls);
            boundTo.insert(w, qMakePair(wlSurf, wlOut));
            created = true;
            if (!watched.contains(w)) {
                watched.insert(w);
                QObject::connect(w, &QObject::destroyed, [w] {
                    instance().dropSurface(w);
                    instance().watched.remove(w);
                });
            }
            // The role has to go before the wl_surface it belongs to; visibleChanged comes first
            QObject::connect(qw, &QWindow::visibleChanged, w, [w](bool visible) {
                if (!visible)
                    instance().dropSurface(w);
            });
        }

        const uint32_t ver = wl_proxy_get_version(reinterpret_cast<wl_proxy *>(ls));
        // Opcode 0: set_size(width, height) — 0 lets compositor stretch along anchored axis
        const uint32_t reqW = (cfg.anchors.testFlag(DisplayBackend::AnchorLeft) &&
                               cfg.anchors.testFlag(DisplayBackend::AnchorRight))
                                  ? 0u : static_cast<uint32_t>(qMax(0, w->width()));
        const uint32_t reqH = (cfg.anchors.testFlag(DisplayBackend::AnchorTop) &&
                               cfg.anchors.testFlag(DisplayBackend::AnchorBottom))
                                  ? 0u : static_cast<uint32_t>(qMax(0, w->height()));
        wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(ls), 0, nullptr, ver, 0, reqW, reqH);
        // Opcode 1: set_anchor(anchor)
        wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(ls), 1, nullptr, ver, 0,
                               DisplayBackend::toWlrAnchorMask(cfg.anchors));
        // Opcode 2: set_exclusive_zone(zone)
        wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(ls), 2, nullptr, ver, 0,
                               static_cast<int32_t>(cfg.exclusiveZone));
        // Opcode 3: set_margin(top, right, bottom, left)
        wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(ls), 3, nullptr, ver, 0,
                               static_cast<int32_t>(cfg.margins.top()),
                               static_cast<int32_t>(cfg.margins.right()),
                               static_cast<int32_t>(cfg.margins.bottom()),
                               static_cast<int32_t>(cfg.margins.left()));
        // Opcode 4: set_keyboard_interactivity(mode); OnDemand (2) requires layer-shell v4+.
        uint32_t kbMode = static_cast<uint32_t>(cfg.keyboard);
        if (kbMode == 2u && ver < 4u)
            kbMode = 1u;
        wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(ls), 4, nullptr, ver, 0, kbMode);
        wl_surface_commit(wlSurf);
        if (created)
            wl_display_roundtrip(display); // the compositor answers with the size; only then may Qt draw
        else
            wl_display_flush(display);
        return true;
    }

    void dropSurface(QWidget *w)
    {
        boundTo.remove(w);
        if (auto *old = surfaces.take(w)) {
            wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(old), 7, nullptr,
                                   wl_proxy_get_version(reinterpret_cast<wl_proxy *>(old)),
                                   WL_MARSHAL_FLAG_DESTROY);
            wl_display_flush(display);
        }
    }

    bool setPlacement(QWidget *w, const QMargins &margins)
    {
        auto *ls = surfaces.value(w, nullptr);
        if (!ls || !display) return false;
        const uint32_t ver = wl_proxy_get_version(reinterpret_cast<wl_proxy *>(ls));
        // Opcode 0: set_size(width, height)
        wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(ls), 0, nullptr, ver, 0,
                               static_cast<uint32_t>(qMax(0, w->width())),
                               static_cast<uint32_t>(qMax(0, w->height())));
        // Opcode 3: set_margin(top, right, bottom, left)
        wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(ls), 3, nullptr, ver, 0,
                               static_cast<int32_t>(margins.top()),
                               static_cast<int32_t>(margins.right()),
                               static_cast<int32_t>(margins.bottom()),
                               static_cast<int32_t>(margins.left()));
        if (auto *pni = QGuiApplication::platformNativeInterface()) {
            if (auto *qw = w->windowHandle()) {
                if (auto *wlSurf = static_cast<wl_surface *>(pni->nativeResourceForWindow("surface", qw)))
                    wl_surface_commit(wlSurf);
            }
        }
        wl_display_flush(display);
        return true;
    }

    bool setExclusiveZone(QWidget *w, int px)
    {
        auto *ls = surfaces.value(w, nullptr);
        if (!ls || !display) return false;
        const uint32_t ver = wl_proxy_get_version(reinterpret_cast<wl_proxy *>(ls));
        wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(ls), 2, nullptr, ver, 0,
                               static_cast<int32_t>(px));
        if (auto *pni = QGuiApplication::platformNativeInterface()) {
            if (auto *qw = w->windowHandle()) {
                if (auto *wlSurf = static_cast<wl_surface *>(pni->nativeResourceForWindow("surface", qw)))
                    wl_surface_commit(wlSurf);
            }
        }
        wl_display_flush(display);
        return true;
    }
};
#endif

// EWMH struts are in native device pixels. Qt's high-DPI scaling keeps each
// screen's origin in native pixels and only divides the size by the DPR, so
// scale the size but not the origin.
QRect nativeScreenRect(const QScreen *s)
{
    if (!s) return QRect();
    const QRect g = s->geometry();
    const qreal dpr = qMax<qreal>(1.0, s->devicePixelRatio());
    return QRect(g.topLeft(), QSize(qRound(g.width() * dpr), qRound(g.height() * dpr)));
}

QRect nativeVirtualDesktopBounds()
{
    QRect bounds;
    for (QScreen *s : QGuiApplication::screens())
        bounds = bounds.united(nativeScreenRect(s));
    return bounds;
}

bool applyX11DockStrut(QWidget *w, const DisplayBackend::LayerSurfaceConfig &cfg)
{
    if (!w) return false;
    Display *dpy = XOpenDisplay(nullptr);
    if (!dpy) return false;

    const Window xwin = static_cast<Window>(w->winId());
    if (!xwin) {
        XCloseDisplay(dpy);
        return false;
    }

    // 1. Set _NET_WM_WINDOW_TYPE
    Atom wmTypeAtom = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
    const char *typeName = "_NET_WM_WINDOW_TYPE_DOCK";
    if (cfg.role == DisplayBackend::LayerRole::Background)
        typeName = "_NET_WM_WINDOW_TYPE_DESKTOP";
    else if (cfg.role == DisplayBackend::LayerRole::Overlay)
        typeName = "_NET_WM_WINDOW_TYPE_NOTIFICATION";
    Atom typeVal = XInternAtom(dpy, typeName, False);
    XChangeProperty(dpy, xwin, wmTypeAtom, XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char *>(&typeVal), 1);

    // 2. Keep panels sticky across virtual desktops & hidden from Alt+Tab / pager
    if (cfg.role == DisplayBackend::LayerRole::Panel) {
        Atom wmState = XInternAtom(dpy, "_NET_WM_STATE", False);
        Atom states[3] = {
            XInternAtom(dpy, "_NET_WM_STATE_STICKY", False),
            XInternAtom(dpy, "_NET_WM_STATE_SKIP_TASKBAR", False),
            XInternAtom(dpy, "_NET_WM_STATE_SKIP_PAGER", False)
        };
        XChangeProperty(dpy, xwin, wmState, XA_ATOM, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char *>(states), 3);

        QScreen *scr = cfg.screen ? cfg.screen : QGuiApplication::primaryScreen();
        const qreal dpr = scr ? qMax<qreal>(1.0, scr->devicePixelRatio()) : 1.0;
        const QRect scrGeom = scr ? nativeScreenRect(scr) : w->geometry();
        const QRect virtNative = nativeVirtualDesktopBounds();
        const QRect virtGeom = virtNative.isValid() ? virtNative : scrGeom;
        const int zone = cfg.exclusiveZone > 0 ? qRound(cfg.exclusiveZone * dpr) : 0;
        const QVector<unsigned long> strutPartial =
            DisplayBackend::buildX11StrutPartial(scrGeom, virtGeom, cfg.anchors, zone);

        Atom strutPartialAtom = XInternAtom(dpy, "_NET_WM_STRUT_PARTIAL", False);
        XChangeProperty(dpy, xwin, strutPartialAtom, XA_CARDINAL, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char *>(strutPartial.constData()), 12);

        Atom strutAtom = XInternAtom(dpy, "_NET_WM_STRUT", False);
        XChangeProperty(dpy, xwin, strutAtom, XA_CARDINAL, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char *>(strutPartial.constData()), 4);
    }

    XFlush(dpy);
    XCloseDisplay(dpy);
    return true;
}

} // namespace

namespace DisplayBackend {

Protocol activeProtocol()
{
    const QString plat = QGuiApplication::platformName().toLower();
    if (plat.contains("wayland")) return Protocol::Wayland;
    if (plat == "xcb") return Protocol::X11;
    if (plat == "offscreen" || plat == "minimal" || plat == "minimalegl")
        return Protocol::Offscreen;
    if (qEnvironmentVariableIsSet("WAYLAND_DISPLAY")) return Protocol::Wayland;
    if (qEnvironmentVariableIsSet("DISPLAY")) return Protocol::X11;
    return Protocol::Offscreen;
}

bool isWayland()
{
    return activeProtocol() == Protocol::Wayland;
}

bool isX11()
{
    return activeProtocol() == Protocol::X11;
}

bool hasWpFractionalScaleProtocol()
{
#if defined(ARENTO_HAS_WLR_LAYER_SHELL) && !defined(ARENTO_HAS_LAYERSHELLQT)
    if (isWayland()) {
        WlrLayerClient::instance().ensureBound();
        return WlrLayerClient::instance().hasFractionalScaleV1;
    }
#endif
    return isWayland();
}

bool hasWpColorManagementProtocol()
{
#if defined(ARENTO_HAS_WLR_LAYER_SHELL) && !defined(ARENTO_HAS_LAYERSHELLQT)
    if (isWayland()) {
        WlrLayerClient::instance().ensureBound();
        return WlrLayerClient::instance().hasColorManagementV1;
    }
#endif
    return isWayland();
}

QStringList buildColorProfileArgs(const ColorProfileConfig &cfg)
{
    QStringList args;
    if (cfg.outputName.isEmpty())
        return args;
    args << "--output" << cfg.outputName;
    args << "--hdr" << (cfg.hdr10Bit ? "10bit" : "off");
    args << "--auto-hdr" << (cfg.autoHdrForSdr ? "on" : "off");
    if (!cfg.iccProfilePath.isEmpty())
        args << "--icc" << cfg.iccProfilePath;
    return args;
}

bool applyColorProfile(const ColorProfileConfig &cfg)
{
    if (cfg.outputName.isEmpty())
        return false;
    QSettings s("Arento", "ArentoOS");
    const QString key = "display/color/" + cfg.outputName;
    s.setValue(key + "/hdr10Bit", cfg.hdr10Bit);
    s.setValue(key + "/autoHdrForSdr", cfg.autoHdrForSdr);
    s.setValue(key + "/iccProfilePath", cfg.iccProfilePath);

    // Export HDR WSI / DXVK HDR flags for 10-bit Wayland & gaming sessions
    const QString cfgDir = QDir::homePath() + "/.config/arento";
    QDir().mkpath(cfgDir);
    QSaveFile f(cfgDir + "/color.env");
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write(QString("export ENABLE_HDR_WSI=%1\n").arg(cfg.hdr10Bit ? 1 : 0).toUtf8());
        f.write(QString("export DXVK_HDR=%1\n").arg((cfg.hdr10Bit || cfg.autoHdrForSdr) ? 1 : 0).toUtf8());
        f.write(QString("export ARENTO_AUTO_HDR=%1\n").arg(cfg.autoHdrForSdr ? 1 : 0).toUtf8());
        f.commit();
    }

    // Apply per-monitor ICC profile if dispwin or xcalib is installed
    if (!cfg.iccProfilePath.isEmpty() && QFile::exists(cfg.iccProfilePath)) {
        if (!QStandardPaths::findExecutable("dispwin").isEmpty())
            QProcess::startDetached("dispwin", {cfg.iccProfilePath});
        else if (!QStandardPaths::findExecutable("xcalib").isEmpty())
            QProcess::startDetached("xcalib", {cfg.iccProfilePath});
    }
    return true;
}

DirectScanoutConfig directScanoutStatus()
{
    DirectScanoutConfig c;
    c.enabled = QSettings("Arento", "ArentoOS").value("display/directScanout", true).toBool();
    c.zeroCopyFullscreen = c.enabled;
    c.summary = c.enabled
        ? QStringLiteral("Direct Scanout actief (0ms zero-copy fullscreen bypass)")
        : QStringLiteral("Direct Scanout uitgeschakeld (volledige compositing)");
    return c;
}

void setDirectScanoutEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("display/directScanout", enabled);
}

QString monitorTopologySignature(const QList<QRect> &screenGeoms)
{
    QStringList parts;
    for (const QRect &r : screenGeoms) {
        if (!r.isValid()) continue;
        parts << QString("%1x%2@%3,%4").arg(r.width()).arg(r.height()).arg(r.x()).arg(r.y());
    }
    parts.sort();
    return parts.join('|');
}

void saveWindowLayoutForTopology(const QString &topologySig, const QMap<QString, QRect> &windowRects)
{
    if (topologySig.isEmpty()) return;
    QSettings s("Arento", "ArentoOS");
    s.beginGroup("topology/" + topologySig);
    s.remove("");
    for (auto it = windowRects.cbegin(); it != windowRects.cend(); ++it) {
        const QRect &r = it.value();
        s.setValue(it.key(), QString("%1,%2,%3,%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()));
    }
    s.endGroup();
}

QMap<QString, QRect> loadWindowLayoutForTopology(const QString &topologySig)
{
    QMap<QString, QRect> result;
    if (topologySig.isEmpty()) return result;
    QSettings s("Arento", "ArentoOS");
    s.beginGroup("topology/" + topologySig);
    for (const QString &k : s.childKeys()) {
        const QStringList p = s.value(k).toString().split(',');
        if (p.size() == 4) {
            QRect r(p[0].toInt(), p[1].toInt(), p[2].toInt(), p[3].toInt());
            if (r.isValid()) result.insert(k, r);
        }
    }
    s.endGroup();
    return result;
}

FractionalScalePlan computeFractionalScalePlan(double scale)
{
    const double s = qBound(1.0, scale, 3.0);
    FractionalScalePlan plan;
    plan.scale = s;
    plan.xftDpi = qRound(96.0 * s);
    plan.cursorSize = qRound(24.0 * s);

    plan.envVars.insert("QT_ENABLE_HIGHDPI_SCALING", "1");
    plan.envVars.insert("QT_SCALE_FACTOR_ROUNDING_POLICY", "PassThrough");
    plan.envVars.insert("ELECTRON_OZONE_PLATFORM_HINT", "auto");
    plan.envVars.insert("MOZ_ENABLE_WAYLAND", "1");
    plan.envVars.insert("GDK_SCALE", "1");
    plan.envVars.insert("GDK_DPI_SCALE", QString::number(s, 'f', 2));
    plan.envVars.insert("XCURSOR_SIZE", QString::number(plan.cursorSize));

    plan.xresources = QString(
        "! Arento OS Native XWayland / X11 Fractional DPI (prevents blurry 2x upscaling)\n"
        "Xft.dpi: %1\n"
        "Xft.antialias: 1\n"
        "Xft.hinting: 1\n"
        "Xft.hintstyle: hintslight\n"
        "Xft.rgba: rgb\n"
        "Xcursor.size: %2\n")
        .arg(plan.xftDpi)
        .arg(plan.cursorSize);
    return plan;
}

bool applyXWaylandNativeDpi(double scale)
{
    const FractionalScalePlan plan = computeFractionalScalePlan(scale);
    const QString cfgDir = QDir::homePath() + "/.config/arento";
    QDir().mkpath(cfgDir);

    QSaveFile envF(cfgDir + "/scale.env");
    if (!envF.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    for (auto it = plan.envVars.cbegin(); it != plan.envVars.cend(); ++it) {
        envF.write(QString("export %1=\"%2\"\n").arg(it.key(), it.value()).toUtf8());
    }
    if (!envF.commit())
        return false;

    const QString xresPath = QDir::homePath() + "/.Xresources";
    QSaveFile xresF(xresPath);
    if (xresF.open(QIODevice::WriteOnly | QIODevice::Text)) {
        xresF.write(plan.xresources.toUtf8());
        if (xresF.commit() && !QStandardPaths::findExecutable("xrdb").isEmpty()) {
            QProcess::startDetached("xrdb", {"-merge", xresPath});
        }
    }
    return true;
}

QString layerShellBackendName()
{
    if (isWayland()) {
#if defined(ARENTO_HAS_LAYERSHELLQT)
        return QStringLiteral("LayerShellQt6 (zwlr_layer_shell_v1)");
#elif defined(ARENTO_HAS_WLR_LAYER_SHELL)
        return QStringLiteral("zwlr_layer_shell_v1 (native wayland-client)");
#else
        return QStringLiteral("Wayland (Qt window hints fallback)");
#endif
    }
    if (isX11())
        return QStringLiteral("X11 EWMH (_NET_WM_STRUT_PARTIAL)");
    return QStringLiteral("Offscreen");
}

QString sessionSummary()
{
    switch (activeProtocol()) {
    case Protocol::Wayland:
        return QStringLiteral("Wayland (wlroots / labwc — %1)").arg(layerShellBackendName());
    case Protocol::X11:
        return QStringLiteral("X11 (Openbox + picom — EWMH struts)");
    default:
        return QStringLiteral("Headless / Offscreen");
    }
}

quint32 toWlrAnchorMask(Anchors anchors)
{
    quint32 mask = 0;
    if (anchors.testFlag(AnchorTop))    mask |= 1u;
    if (anchors.testFlag(AnchorBottom)) mask |= 2u;
    if (anchors.testFlag(AnchorLeft))   mask |= 4u;
    if (anchors.testFlag(AnchorRight))  mask |= 8u;
    return mask;
}

quint32 toWlrLayer(LayerRole role)
{
    switch (role) {
    case LayerRole::Background: return 0u; // ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND
    case LayerRole::Panel:      return 2u; // ZWLR_LAYER_SHELL_V1_LAYER_TOP
    case LayerRole::Overlay:    return 3u; // ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY
    }
    return 2u;
}

QVector<unsigned long> buildX11StrutPartial(const QRect &screenGeom, const QRect &virtualGeom,
                                            Anchors anchors, int exclusiveZone)
{
    QVector<unsigned long> s(12, 0);
    if (exclusiveZone <= 0 || !screenGeom.isValid())
        return s;

    const QRect v = virtualGeom.isValid() ? virtualGeom : screenGeom;
    const unsigned long zone = static_cast<unsigned long>(exclusiveZone);

    if (anchors.testFlag(AnchorBottom) && !anchors.testFlag(AnchorTop)) {
        const int distFromBottom = qMax(0, v.bottom() - screenGeom.bottom());
        s[3]  = zone + static_cast<unsigned long>(distFromBottom); // bottom
        s[10] = static_cast<unsigned long>(qMax(0, screenGeom.left()));  // bottom_start_x
        s[11] = static_cast<unsigned long>(qMax(0, screenGeom.right())); // bottom_end_x
    } else if (anchors.testFlag(AnchorTop) && !anchors.testFlag(AnchorBottom)) {
        const int distFromTop = qMax(0, screenGeom.top() - v.top());
        s[2] = zone + static_cast<unsigned long>(distFromTop); // top
        s[8] = static_cast<unsigned long>(qMax(0, screenGeom.left()));  // top_start_x
        s[9] = static_cast<unsigned long>(qMax(0, screenGeom.right())); // top_end_x
    } else if (anchors.testFlag(AnchorLeft) && !anchors.testFlag(AnchorRight)) {
        const int distFromLeft = qMax(0, screenGeom.left() - v.left());
        s[0] = zone + static_cast<unsigned long>(distFromLeft); // left
        s[4] = static_cast<unsigned long>(qMax(0, screenGeom.top()));    // left_start_y
        s[5] = static_cast<unsigned long>(qMax(0, screenGeom.bottom())); // left_end_y
    } else if (anchors.testFlag(AnchorRight) && !anchors.testFlag(AnchorLeft)) {
        const int distFromRight = qMax(0, v.right() - screenGeom.right());
        s[1] = zone + static_cast<unsigned long>(distFromRight); // right
        s[6] = static_cast<unsigned long>(qMax(0, screenGeom.top()));    // right_start_y
        s[7] = static_cast<unsigned long>(qMax(0, screenGeom.bottom())); // right_end_y
    }
    return s;
}

QStringList buildOutputArgs(bool wayland, const OutputConfig &cfg)
{
    QStringList args;
    if (cfg.outputName.isEmpty())
        return args;

    if (wayland) {
        args << "--output" << cfg.outputName;
        if (!cfg.mode.isEmpty())
            args << "--mode" << cfg.mode;
        if (cfg.scale > 0.0)
            args << "--scale" << QString::number(cfg.scale, 'f', 2);
        args << "--adaptive-sync" << (cfg.adaptiveSync ? "enabled" : "disabled");
    } else {
        args << "--output" << cfg.outputName;
        if (!cfg.mode.isEmpty())
            args << "--mode" << cfg.mode.section('@', 0, 0);
        if (cfg.scale > 0.0 && qAbs(cfg.scale - 1.0) > 0.01) {
            const double inv = 1.0 / cfg.scale;
            const QString s = QString::number(inv, 'f', 3);
            args << "--scale" << (s + "x" + s);
        }
    }
    return args;
}

bool applyOutputConfig(const OutputConfig &cfg)
{
    const bool wl = isWayland();
    const QStringList args = buildOutputArgs(wl, cfg);
    if (args.isEmpty()) return false;
    applyXWaylandNativeDpi(cfg.scale);
    const QString tool = wl ? "wlr-randr" : "xrandr";
    if (QStandardPaths::findExecutable(tool).isEmpty())
        return false;
    return QProcess::startDetached(tool, args);
}

void useOwnLayerSurfaces()
{
#if !defined(ARENTO_HAS_LAYERSHELLQT) && defined(ARENTO_HAS_WLR_LAYER_SHELL)
    // Qt makes every window a normal one (xdg_surface). A surface can have one role only, so for the
    // desktop, the taskbar and the flyouts Qt has to leave that to us, or the compositor ends the
    // session with a protocol error. This makes Qt do so for windows with BypassWindowManagerHint.
    qputenv("QT_WAYLAND_USE_BYPASSWINDOWMANAGERHINT", "1");
#endif
}

bool configureLayerSurface(QWidget *w, const LayerSurfaceConfig &cfg)
{
    if (!w) return false;

    Qt::WindowFlags flags = Qt::FramelessWindowHint;
    if (cfg.role == LayerRole::Background) {
        flags |= Qt::WindowStaysOnBottomHint;
    } else if (cfg.role == LayerRole::Panel) {
        flags |= Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus;
    } else {
        flags |= Qt::WindowStaysOnTopHint | Qt::Tool;
    }
#if !defined(ARENTO_HAS_LAYERSHELLQT) && defined(ARENTO_HAS_WLR_LAYER_SHELL)
    if (isWayland())
        flags |= Qt::BypassWindowManagerHint; // see useOwnLayerSurfaces()
#endif
    w->setWindowFlags(flags);

    // Persist layer-shell metadata on widget so updateExclusiveZone() works dynamically
    w->setProperty("_arento_layer_role", static_cast<int>(cfg.role));
    w->setProperty("_arento_layer_anchors", static_cast<int>(cfg.anchors));
    w->setProperty("_arento_layer_exclusive", cfg.exclusiveZone);
    w->setProperty("_arento_layer_scope", cfg.scope);

    if (isWayland()) {
#if defined(ARENTO_HAS_LAYERSHELLQT)
        w->winId();
        if (QWindow *qw = w->windowHandle()) {
            if (cfg.screen)
                qw->setScreen(cfg.screen);
            if (auto *lsw = LayerShellQt::Window::get(qw)) {
                using LSW = LayerShellQt::Window;
                if (cfg.role == LayerRole::Background)
                    lsw->setLayer(LSW::LayerBackground);
                else if (cfg.role == LayerRole::Panel)
                    lsw->setLayer(LSW::LayerTop);
                else
                    lsw->setLayer(LSW::LayerOverlay);

                LSW::Anchors a = LSW::AnchorNone;
                if (cfg.anchors.testFlag(AnchorTop))    a |= LSW::AnchorTop;
                if (cfg.anchors.testFlag(AnchorBottom)) a |= LSW::AnchorBottom;
                if (cfg.anchors.testFlag(AnchorLeft))   a |= LSW::AnchorLeft;
                if (cfg.anchors.testFlag(AnchorRight))  a |= LSW::AnchorRight;
                lsw->setAnchors(a);
                lsw->setExclusiveZone(cfg.exclusiveZone);
                lsw->setMargins(cfg.margins);
                lsw->setScope(cfg.scope);

                if (cfg.keyboard == KeyboardInteractivity::Exclusive)
                    lsw->setKeyboardInteractivity(LSW::KeyboardInteractivityExclusive);
                else if (cfg.keyboard == KeyboardInteractivity::OnDemand)
                    lsw->setKeyboardInteractivity(LSW::KeyboardInteractivityOnDemand);
                else
                    lsw->setKeyboardInteractivity(LSW::KeyboardInteractivityNone);
                return true;
            }
        }
#elif defined(ARENTO_HAS_WLR_LAYER_SHELL)
        return WlrLayerClient::instance().attachSurface(w, cfg);
#endif
        return false;
    }

    if (isX11()) {
        return applyX11DockStrut(w, cfg);
    }

    return false;
}

bool updateExclusiveZone(QWidget *w, int exclusiveZone)
{
    if (!w) return false;
    w->setProperty("_arento_layer_exclusive", exclusiveZone);

    if (isWayland()) {
#if defined(ARENTO_HAS_LAYERSHELLQT)
        if (QWindow *qw = w->windowHandle()) {
            if (auto *lsw = LayerShellQt::Window::get(qw)) {
                lsw->setExclusiveZone(exclusiveZone);
                return true;
            }
        }
#elif defined(ARENTO_HAS_WLR_LAYER_SHELL)
        return WlrLayerClient::instance().setExclusiveZone(w, exclusiveZone);
#endif
        return false;
    }

    if (isX11()) {
        LayerSurfaceConfig cfg;
        cfg.role = static_cast<LayerRole>(w->property("_arento_layer_role").toInt());
        cfg.anchors = static_cast<Anchors>(w->property("_arento_layer_anchors").toInt());
        cfg.exclusiveZone = exclusiveZone;
        cfg.scope = w->property("_arento_layer_scope").toString();
        cfg.screen = w->screen();
        return applyX11DockStrut(w, cfg);
    }

    return false;
}

bool updateLayerGeometry(QWidget *w, const QMargins &margins)
{
    if (!w || !isWayland())
        return false;
#if defined(ARENTO_HAS_LAYERSHELLQT)
    if (QWindow *qw = w->windowHandle()) {
        if (auto *lsw = LayerShellQt::Window::get(qw)) {
            lsw->setMargins(margins);
            w->update(); // applied with the next surface commit
            return true;
        }
    }
#elif defined(ARENTO_HAS_WLR_LAYER_SHELL)
    return WlrLayerClient::instance().setPlacement(w, margins);
#else
    Q_UNUSED(margins);
#endif
    return false;
}

bool setX11Strut(QWidget *topLevel, Anchors anchors, int exclusiveZone)
{
    if (!topLevel || !isX11() || !topLevel->isWindow() || !topLevel->windowHandle())
        return false;
    const Window xwin = static_cast<Window>(topLevel->winId());
    if (!xwin)
        return false;
    Display *dpy = XOpenDisplay(nullptr);
    if (!dpy)
        return false;

    QScreen *scr = topLevel->screen() ? topLevel->screen() : QGuiApplication::primaryScreen();
    const qreal dpr = scr ? qMax<qreal>(1.0, scr->devicePixelRatio()) : 1.0;
    const QRect scrGeom = scr ? nativeScreenRect(scr) : topLevel->geometry();
    const QRect virtNative = nativeVirtualDesktopBounds();
    const QRect virtGeom = virtNative.isValid() ? virtNative : scrGeom;
    const int zone = exclusiveZone > 0 ? qRound(exclusiveZone * dpr) : 0;
    const QVector<unsigned long> strutPartial = buildX11StrutPartial(scrGeom, virtGeom, anchors, zone);

    Atom strutPartialAtom = XInternAtom(dpy, "_NET_WM_STRUT_PARTIAL", False);
    XChangeProperty(dpy, xwin, strutPartialAtom, XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char *>(strutPartial.constData()), 12);
    Atom strutAtom = XInternAtom(dpy, "_NET_WM_STRUT", False);
    XChangeProperty(dpy, xwin, strutAtom, XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char *>(strutPartial.constData()), 4);
    XFlush(dpy);
    XCloseDisplay(dpy);
    return true;
}

void configureWaylandLayerSurface(QWidget *w, LayerRole role)
{
    LayerSurfaceConfig cfg;
    cfg.role = role;
    if (role == LayerRole::Background) {
        cfg.anchors = AnchorTop | AnchorBottom | AnchorLeft | AnchorRight;
        cfg.exclusiveZone = -1;
        cfg.scope = QStringLiteral("arento-desktop");
    } else if (role == LayerRole::Panel) {
        cfg.anchors = AnchorBottom | AnchorLeft | AnchorRight;
        cfg.exclusiveZone = w ? w->height() : 48;
        cfg.scope = QStringLiteral("arento-taskbar");
    } else {
        cfg.anchors = AnchorNone;
        cfg.exclusiveZone = 0;
        cfg.keyboard = KeyboardInteractivity::OnDemand;
        cfg.scope = QStringLiteral("arento-overlay");
    }
    configureLayerSurface(w, cfg);
}

} // namespace DisplayBackend
