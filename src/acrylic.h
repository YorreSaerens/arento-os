#pragma once
#include <QColor>
#include <QPixmap>
#include <QRect>
#include <QSize>
#include <QString>

class QPainter;
class QWidget;

namespace Acrylic {

enum class Material {
    Acrylic = 0, // Frosted glass with stronger blur & noise grain (Taskbar, Start, Popups)
    Mica    = 1, // Live wallpaper-sampled subtle tint + micro-noise (Standard windows)
    MicaAlt = 2, // Deeper wallpaper-sampled tint for tabbed windows (Explorer, Settings)
    Solid   = 3  // Flat solid fallback (no wallpaper sampling)
};

struct SurfaceOptions {
    Material material = Material::Acrylic;
    int radius = 8;
    bool dark = false;
    bool active = true; // When false on Mica/MicaAlt, surface automatically flattens to solid!
    qreal opacity = 1.0;
    int tintAlpha = -1; // Acrylic tint strength 0..255; -1 = default
};

// Regenerate the GPU-shader (or CPU fallback) blurred desktop backdrops whenever wallpaper, color, or screen size changes.
void updateBackdrop(const QPixmap &wallpaper, const QColor &bgColor, const QSize &desktopSize);

// Capture and Gaussian-blur the live desktop + open windows behind a popup before it opens
// (true live Acrylic behind Start Menu, Quick Settings, Notification Center, and Context Menus).
void captureLiveRegion(QWidget *root, const QRect &regionInRoot);
void invalidateLiveRegion();
bool hasLiveRegion();

// Request native compositor blur behind a top-level popup/menu on X11 (_KDE_NET_WM_BLUR_BEHIND_REGION
// + _ARENTO_ACRYLIC_BLUR) and Wayland without xrender artifacts.
bool enableCompositorBlur(QWidget *w, int radius = 8);

// Paint a true Windows 11 Acrylic, Mica, or Mica Alt surface aligned to desktop coordinates,
// with automatic focus-loss flattening when opts.active == false.
void paintMaterial(QPainter &p, const QWidget *widget, const QRect &rect, const SurfaceOptions &opts);

// Convenience wrapper preserved for existing callers.
void paintSurface(QPainter &p, const QWidget *widget, const QRect &rect,
                  int radius, bool dark, bool mica = false);

// Helper: returns true if a valid backdrop cache is ready.
bool hasBackdrop();

// Returns true when the last backdrop pass executed on the OpenGL GLSL fragment shader.
bool isGpuShaderActive();

// Returns the GLSL fragment shader source used for GPU Mica / Mica Alt / Acrylic sampling + noise.
QString micaFragmentShaderSource();

// Returns the exact flattened solid fallback color used when a Mica/Mica Alt window loses focus.
QColor flatFallbackColor(Material mat, bool dark);

// Neutral Windows 11 acrylic flyout tint (opaque colour) and its default alpha used by paintMaterial
// for Start, Quick settings, the notification centre and context menus.
QColor flyoutTint(bool dark);
int flyoutTintAlpha(bool dark);

// Returns a subtle Windows 11 Mica / Mica Alt tint color sampled from the current desktop wallpaper.
QColor micaTint(bool dark);
QColor micaAltTint(bool dark);

} // namespace Acrylic
