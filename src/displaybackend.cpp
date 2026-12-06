#include "displaybackend.h"
#include <QGuiApplication>
#include <QWidget>
#include <QProcess>
#include <QStandardPaths>

namespace DisplayBackend {

Protocol activeProtocol()
{
    const QString plat = QGuiApplication::platformName().toLower();
    if (plat.contains("wayland")) return Protocol::Wayland;
    if (plat == "xcb") return Protocol::X11;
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

QString sessionSummary()
{
    switch (activeProtocol()) {
    case Protocol::Wayland: return "Wayland (wlroots / labwc — fractionele schaal & VRR gereed)";
    case Protocol::X11:     return "X11 (Openbox + picom)";
    default:                return "Headless / Offscreen";
    }
}

QStringList buildOutputArgs(bool wayland, const OutputConfig &cfg)
{
    QStringList args;
    if (cfg.outputName.isEmpty())
        return args;

    if (wayland) {
        // wlr-randr supports per-monitor fractional scaling & VRR adaptive-sync natively
        args << "--output" << cfg.outputName;
        if (!cfg.mode.isEmpty())
            args << "--mode" << cfg.mode;
        if (cfg.scale > 0.0)
            args << "--scale" << QString::number(cfg.scale, 'f', 2);
        args << "--adaptive-sync" << (cfg.adaptiveSync ? "enabled" : "disabled");
    } else {
        // xrandr fallback for X11 sessions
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
    const QString tool = wl ? "wlr-randr" : "xrandr";
    if (QStandardPaths::findExecutable(tool).isEmpty())
        return false;
    return QProcess::startDetached(tool, args);
}

void configureWaylandLayerSurface(QWidget *w, LayerRole role)
{
    if (!w) return;
    Qt::WindowFlags flags = Qt::FramelessWindowHint;
    if (role == LayerRole::Background) {
        flags |= Qt::WindowStaysOnBottomHint;
    } else if (role == LayerRole::Panel) {
        flags |= Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus;
    } else {
        flags |= Qt::WindowStaysOnTopHint | Qt::Tool;
    }
    w->setWindowFlags(flags);
}

} // namespace DisplayBackend
