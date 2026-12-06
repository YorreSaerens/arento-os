#pragma once
#include <QString>
#include <QStringList>

class QWidget;

// Runtime Display Backend abstraction supporting both Wayland (wlroots/labwc via wlr-randr) and X11 (xrandr)
namespace DisplayBackend {

enum class Protocol { X11, Wayland, Offscreen };
enum class LayerRole { Background, Panel, Overlay };

struct OutputConfig {
    QString outputName;          // e.g. "HDMI-A-1" or "eDP-1"
    QString mode;                // e.g. "1920x1080@60Hz" or "1920x1080"
    double scale = 1.0;          // Fractional scaling: 1.0, 1.25, 1.5, 1.75, 2.0
    bool adaptiveSync = false;   // VRR / FreeSync / G-Sync (Wayland wlroots)
};

Protocol activeProtocol();
bool isWayland();
bool isX11();
QString sessionSummary();

// Pure argument builder for wlr-randr (Wayland) or xrandr (X11)
QStringList buildOutputArgs(bool wayland, const OutputConfig &cfg);
bool applyOutputConfig(const OutputConfig &cfg);
void configureWaylandLayerSurface(QWidget *w, LayerRole role);

} // namespace DisplayBackend
