#pragma once
#include <QColor>
#include <QPixmap>
#include <QRect>
#include <QSize>

class QPainter;
class QWidget;

namespace Acrylic {

// Regenerate the blurred desktop backdrop cache whenever wallpaper, color, or screen size changes.
void updateBackdrop(const QPixmap &wallpaper, const QColor &bgColor, const QSize &desktopSize);

// Paint a true Windows 11 Acrylic (frosted glass + noise grain) or Mica surface aligned to the desktop.
void paintSurface(QPainter &p, const QWidget *widget, const QRect &rect,
                  int radius, bool dark, bool mica = false);

// Helper: returns true if a valid backdrop cache is ready.
bool hasBackdrop();

// Returns a subtle Windows 11 Mica tint color sampled from the current desktop wallpaper.
QColor micaTint(bool dark);

} // namespace Acrylic
