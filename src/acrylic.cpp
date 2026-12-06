#include "acrylic.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QImage>
#include <QWidget>
#include <QtMath>

namespace {

QPixmap &blurredBackdrop()
{
    static QPixmap pm;
    return pm;
}

QPixmap buildNoiseTile()
{
    static QPixmap noiseTile;
    if (!noiseTile.isNull())
        return noiseTile;
    constexpr int N = 96;
    QImage img(N, N, QImage::Format_ARGB32);
    quint32 seed = 0xA2E7011u;
    for (int y = 0; y < N; ++y) {
        auto *row = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < N; ++x) {
            seed = seed * 1664525u + 1013904223u;
            const int v = static_cast<int>((seed >> 24) & 0xFF);
            // Very subtle 2% luminance grain like Windows 11 Acrylic
            row[x] = qRgba(v, v, v, 5);
        }
    }
    noiseTile = QPixmap::fromImage(img);
    return noiseTile;
}

// Fast 3-pass separable box blur on a small downscaled image approximates Gaussian blur smoothly in < 8ms
QImage fastGaussianBlur(QImage img, int radius)
{
    img = img.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width();
    const int h = img.height();
    if (w < 2 || h < 2 || radius < 1)
        return img;

    QImage tmp(w, h, QImage::Format_ARGB32);
    const int div = radius * 2 + 1;

    for (int pass = 0; pass < 3; ++pass) {
        // Horizontal pass
        for (int y = 0; y < h; ++y) {
            const auto *src = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            auto *dst = reinterpret_cast<QRgb *>(tmp.scanLine(y));
            int rSum = 0, gSum = 0, bSum = 0;
            for (int i = -radius; i <= radius; ++i) {
                const QRgb c = src[qBound(0, i, w - 1)];
                rSum += qRed(c); gSum += qGreen(c); bSum += qBlue(c);
            }
            for (int x = 0; x < w; ++x) {
                dst[x] = qRgb(rSum / div, gSum / div, bSum / div);
                const QRgb outC = src[qBound(0, x - radius, w - 1)];
                const QRgb inC = src[qBound(0, x + radius + 1, w - 1)];
                rSum += qRed(inC) - qRed(outC);
                gSum += qGreen(inC) - qGreen(outC);
                bSum += qBlue(inC) - qBlue(outC);
            }
        }
        // Vertical pass
        for (int x = 0; x < w; ++x) {
            int rSum = 0, gSum = 0, bSum = 0;
            for (int i = -radius; i <= radius; ++i) {
                const QRgb c = reinterpret_cast<const QRgb *>(tmp.constScanLine(qBound(0, i, h - 1)))[x];
                rSum += qRed(c); gSum += qGreen(c); bSum += qBlue(c);
            }
            for (int y = 0; y < h; ++y) {
                reinterpret_cast<QRgb *>(img.scanLine(y))[x] = qRgb(rSum / div, gSum / div, bSum / div);
                const QRgb outC = reinterpret_cast<const QRgb *>(tmp.constScanLine(qBound(0, y - radius, h - 1)))[x];
                const QRgb inC = reinterpret_cast<const QRgb *>(tmp.constScanLine(qBound(0, y + radius + 1, h - 1)))[x];
                rSum += qRed(inC) - qRed(outC);
                gSum += qGreen(inC) - qGreen(outC);
                bSum += qBlue(inC) - qBlue(outC);
            }
        }
    }
    return img;
}

} // namespace

namespace Acrylic {

void updateBackdrop(const QPixmap &wallpaper, const QColor &bgColor, const QSize &desktopSize)
{
    if (desktopSize.width() < 16 || desktopSize.height() < 16)
        return;

    // Render desktop wallpaper/gradient at 1/4 resolution, blur strongly, then scale back smoothly
    const QSize smallSize(qMax(64, desktopSize.width() / 4), qMax(64, desktopSize.height() / 4));
    QImage base(smallSize, QImage::Format_ARGB32);
    QPainter p(&base);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    if (!wallpaper.isNull()) {
        QPixmap scaled = wallpaper.scaled(smallSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const int sx = (scaled.width() - smallSize.width()) / 2;
        const int sy = (scaled.height() - smallSize.height()) / 2;
        p.drawPixmap(0, 0, scaled, sx, sy, smallSize.width(), smallSize.height());
    } else {
        QRadialGradient grad(smallSize.width() * 0.52, smallSize.height() * 0.45,
                             qMax(smallSize.width(), smallSize.height()) * 0.72);
        grad.setColorAt(0.0, bgColor.lighter(135));
        grad.setColorAt(0.55, bgColor);
        grad.setColorAt(1.0, bgColor.darker(155));
        p.fillRect(QRect(QPoint(0, 0), smallSize), grad);
    }
    p.end();

    QImage blurred = fastGaussianBlur(base, 7);
    blurredBackdrop() = QPixmap::fromImage(
        blurred.scaled(desktopSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
}

bool hasBackdrop()
{
    return !blurredBackdrop().isNull();
}

void paintSurface(QPainter &p, const QWidget *widget, const QRect &rect,
                  int radius, bool dark, bool mica)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);

    QPainterPath clip;
    if (radius > 0)
        clip.addRoundedRect(QRectF(rect), radius, radius);
    else
        clip.addRect(QRectF(rect));
    p.setClipPath(clip);

    // 1. Sample exact desktop coordinates of this widget from the blurred backdrop
    if (!blurredBackdrop().isNull() && widget) {
        QPoint origin = widget->mapTo(widget->window(), rect.topLeft());
        // If widget IS a top-level popup (Qt::Popup), mapToGlobal gives its screen position
        if (widget->isWindow())
            origin = widget->mapToGlobal(rect.topLeft());
        p.drawPixmap(rect, blurredBackdrop(), QRect(origin, rect.size()));
    }

    // 2. Windows 11 luminosity & tint overlay
    const int tintAlpha = mica ? (dark ? 228 : 224) : (dark ? 202 : 206);
    const QColor tint = dark ? QColor(30, 30, 34, tintAlpha) : QColor(246, 248, 252, tintAlpha);
    p.fillRect(rect, tint);

    // 3. Subtle Acrylic noise grain texture
    if (!mica) {
        p.drawTiledPixmap(rect, buildNoiseTile());
    }

    // 4. Crisp 1px inner Fluent glass rim
    p.setClipping(false);
    const QColor border = dark ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 24);
    p.setPen(QPen(border, 1));
    p.setBrush(Qt::NoBrush);
    if (radius > 0)
        p.drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    else
        p.drawRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5));

    p.restore();
}

QColor micaTint(bool dark)
{
    const QPixmap &bg = blurredBackdrop();
    QColor base = dark ? QColor(28, 30, 36) : QColor(242, 246, 252);
    if (!bg.isNull()) {
        const QImage tiny = bg.toImage().scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const QColor dom = tiny.pixelColor(0, 0);
        const qreal blend = dark ? 0.14 : 0.08;
        base = QColor(
            qRound(base.red()   * (1.0 - blend) + dom.red()   * blend),
            qRound(base.green() * (1.0 - blend) + dom.green() * blend),
            qRound(base.blue()  * (1.0 - blend) + dom.blue()  * blend)
        );
    }
    return base;
}

} // namespace Acrylic
