#pragma once
#include <QFlags>
#include <QMap>
#include <QMargins>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVector>

class QWidget;
class QScreen;

// Runtime Display Backend abstraction supporting:
//  - Wayland (wlroots / labwc) via LayerShellQt6 or native zwlr_layer_shell_v1 + wlr-randr
//  - X11 (Openbox / picom) via EWMH _NET_WM_WINDOW_TYPE_DOCK & _NET_WM_STRUT_PARTIAL + xrandr
namespace DisplayBackend {

enum class Protocol { X11, Wayland, Offscreen };
enum class LayerRole { Background, Panel, Overlay };

enum Anchor {
    AnchorNone   = 0x0,
    AnchorTop    = 0x1,
    AnchorBottom = 0x2,
    AnchorLeft   = 0x4,
    AnchorRight  = 0x8
};
Q_DECLARE_FLAGS(Anchors, Anchor)
Q_DECLARE_OPERATORS_FOR_FLAGS(Anchors)

enum class KeyboardInteractivity {
    None      = 0,
    Exclusive = 1,
    OnDemand  = 2
};

struct LayerSurfaceConfig {
    LayerRole role = LayerRole::Panel;
    Anchors anchors = AnchorBottom | AnchorLeft | AnchorRight;
    int exclusiveZone = 48; // >0 reserves edge space; 0 = non-exclusive; -1 = ignore exclusive zones
    KeyboardInteractivity keyboard = KeyboardInteractivity::None;
    QString scope = QStringLiteral("arento-panel");
    QScreen *screen = nullptr;
    QMargins margins;
};

struct OutputConfig {
    QString outputName;          // e.g. "HDMI-A-1" or "eDP-1"
    QString mode;                // e.g. "1920x1080@60Hz" or "1920x1080"
    double scale = 1.0;          // Fractional scaling: 1.0, 1.25, 1.5, 1.75, 2.0
    bool adaptiveSync = false;   // VRR / FreeSync / G-Sync (Wayland wlroots)
};

struct FractionalScalePlan {
    double scale = 1.0;
    int xftDpi = 96;
    int cursorSize = 24;
    QMap<QString, QString> envVars;
    QString xresources;
};

struct ColorProfileConfig {
    QString outputName;
    bool hdr10Bit = false;        // 10-bit HDR via wp-color-management-v1
    bool autoHdrForSdr = false;   // Auto HDR tone-mapping for SDR games & content
    QString iccProfilePath;       // Per-monitor .icc / .icm profile path
};

struct DirectScanoutConfig {
    bool enabled = true;
    bool zeroCopyFullscreen = true;
    QString summary;
};

Protocol activeProtocol();
bool isWayland();
bool isX11();
bool hasWpFractionalScaleProtocol();
bool hasWpColorManagementProtocol();
QString sessionSummary();
QString layerShellBackendName();

// Pure protocol/strut/DPI/Color/Topology math helpers (unit-testable headless)
QStringList buildOutputArgs(bool wayland, const OutputConfig &cfg);
FractionalScalePlan computeFractionalScalePlan(double scale);
QStringList buildColorProfileArgs(const ColorProfileConfig &cfg);
QString monitorTopologySignature(const QList<QRect> &screenGeoms);
QVector<unsigned long> buildX11StrutPartial(const QRect &screenGeom, const QRect &virtualGeom,
                                            Anchors anchors, int exclusiveZone);
quint32 toWlrAnchorMask(Anchors anchors);
quint32 toWlrLayer(LayerRole role);

// Before the QApplication exists: lets Arento give windows the layer-shell role itself
void useOwnLayerSurfaces();

// Live runtime application
bool applyOutputConfig(const OutputConfig &cfg);
bool applyXWaylandNativeDpi(double scale);
bool applyColorProfile(const ColorProfileConfig &cfg);
DirectScanoutConfig directScanoutStatus();
void setDirectScanoutEnabled(bool enabled);
void saveWindowLayoutForTopology(const QString &topologySig, const QMap<QString, QRect> &windowRects);
QMap<QString, QRect> loadWindowLayoutForTopology(const QString &topologySig);
bool configureLayerSurface(QWidget *w, const LayerSurfaceConfig &cfg);
bool updateExclusiveZone(QWidget *w, int exclusiveZone);
// Wayland: reposition an existing layer surface (margins, and its size on the native client)
bool updateLayerGeometry(QWidget *w, const QMargins &margins);
// X11: write only _NET_WM_STRUT / _NET_WM_STRUT_PARTIAL on an existing top-level (e.g. the full-screen
// Desktop window that hosts the taskbar as a child) so the WM work area excludes the taskbar.
bool setX11Strut(QWidget *topLevel, Anchors anchors, int exclusiveZone);
void configureWaylandLayerSurface(QWidget *w, LayerRole role);

} // namespace DisplayBackend
