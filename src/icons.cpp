#include "icons.h"
#include "fluentfont.h"
#include <QPixmap>
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QtMath>

namespace {
QPixmap makeCanvas(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    return pm;
}
} // namespace

namespace WinIcons {

QIcon startLogo(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    const qreal pad = size * 0.08;
    const QRectF sq(pad, pad, size - 2 * pad, size - 2 * pad);
    const qreal rad = size * 0.22;

    // Rounded Fluent squircle background (original Arento OS brand mark)
    QLinearGradient bg(sq.topLeft(), sq.bottomRight());
    bg.setColorAt(0.0, QColor("#38bdf8"));
    bg.setColorAt(0.5, QColor("#0067c0"));
    bg.setColorAt(1.0, QColor("#1e3a8a"));
    p.setPen(QPen(QColor(255, 255, 255, 55), qMax(1.0, size * 0.025)));
    p.setBrush(bg);
    p.drawRoundedRect(sq, rad, rad);

    // Crisp geometric white "A" chevron
    QPainterPath aPath;
    aPath.moveTo(size * 0.50, size * 0.22);
    aPath.lineTo(size * 0.26, size * 0.77);
    aPath.lineTo(size * 0.37, size * 0.77);
    aPath.lineTo(size * 0.50, size * 0.44);
    aPath.lineTo(size * 0.63, size * 0.77);
    aPath.lineTo(size * 0.74, size * 0.77);
    aPath.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawPath(aPath);

    // Sky-cyan accent crossbar
    p.setBrush(QColor("#7dd3fc"));
    p.drawRoundedRect(QRectF(size * 0.37, size * 0.59, size * 0.26, size * 0.075),
                      size * 0.035, size * 0.035);
    return QIcon(pm);
}

QIcon store(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Top arched shopping-bag handle
    const qreal hw = size * 0.34;
    const qreal hh = size * 0.24;
    const qreal hx = (size - hw) / 2.0;
    const qreal hy = size * 0.09;
    QPen handlePen(QColor("#0078d4"), qMax(2.0, size * 0.068), Qt::SolidLine, Qt::RoundCap);
    p.setPen(handlePen);
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(hx, hy, hw, hh * 1.45), 0 * 16, 180 * 16);

    // Rounded shopping-bag body with crisp Fluent light-to-ice-blue gradient
    QRectF bag(size * 0.11, size * 0.26, size * 0.78, size * 0.65);
    QLinearGradient bagGrad(bag.topLeft(), bag.bottomRight());
    bagGrad.setColorAt(0.0, QColor("#ffffff"));
    bagGrad.setColorAt(0.55, QColor("#eef6ff"));
    bagGrad.setColorAt(1.0, QColor("#d4e9ff"));
    p.setBrush(bagGrad);
    p.setPen(QPen(QColor(0, 103, 192, 90), qMax(1.0, size * 0.028)));
    p.drawRoundedRect(bag, size * 0.12, size * 0.12);

    // Subtle top lip bar inside the bag
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 120, 212, 24));
    p.drawRoundedRect(QRectF(bag.left() + 1, bag.top() + 1, bag.width() - 2, size * 0.11),
                      size * 0.09, size * 0.09);

    // Original Arento "A" emblem badge centered on the shopping bag
    const qreal badge = size * 0.38;
    const qreal bx = (size - badge) / 2.0;
    const qreal by = bag.top() + (bag.height() - badge) / 2.0 + size * 0.025;
    QLinearGradient emGrad(bx, by, bx + badge, by + badge);
    emGrad.setColorAt(0.0, QColor("#38bdf8"));
    emGrad.setColorAt(1.0, QColor("#0067c0"));
    p.setBrush(emGrad);
    p.drawRoundedRect(QRectF(bx, by, badge, badge), badge * 0.26, badge * 0.26);

    QPainterPath aPath;
    aPath.moveTo(bx + badge * 0.50, by + badge * 0.20);
    aPath.lineTo(bx + badge * 0.24, by + badge * 0.78);
    aPath.lineTo(bx + badge * 0.36, by + badge * 0.78);
    aPath.lineTo(bx + badge * 0.50, by + badge * 0.44);
    aPath.lineTo(bx + badge * 0.64, by + badge * 0.78);
    aPath.lineTo(bx + badge * 0.76, by + badge * 0.78);
    aPath.closeSubpath();
    p.setBrush(Qt::white);
    p.drawPath(aPath);
    p.setBrush(QColor("#bae6fd"));
    p.drawRoundedRect(QRectF(bx + badge * 0.36, by + badge * 0.60, badge * 0.28, badge * 0.085),
                      badge * 0.04, badge * 0.04);

    return QIcon(pm);
}

QIcon folder(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);

    // Back golden tab + body
    QLinearGradient back(0, size * 0.16, 0, size * 0.44);
    back.setColorAt(0.0, QColor("#f6c945"));
    back.setColorAt(1.0, QColor("#d99616"));
    p.setBrush(back);
    QPainterPath tab;
    tab.addRoundedRect(QRectF(size * 0.08, size * 0.16, size * 0.36, size * 0.22), 4, 4);
    tab.addRoundedRect(QRectF(size * 0.08, size * 0.24, size * 0.84, size * 0.58), 5, 5);
    p.drawPath(tab);

    // Front bright Windows 11 folder flap
    QLinearGradient front(0, size * 0.32, 0, size * 0.86);
    front.setColorAt(0.0, QColor("#ffe27a"));
    front.setColorAt(1.0, QColor("#f2b629"));
    p.setBrush(front);
    p.drawRoundedRect(QRectF(size * 0.08, size * 0.32, size * 0.84, size * 0.52), 5, 5);

    // Top highlight line
    p.setPen(QPen(QColor(255, 255, 255, 130), qMax(1.0, size * 0.025)));
    p.drawLine(QPointF(size * 0.12, size * 0.34), QPointF(size * 0.88, size * 0.34));
    return QIcon(pm);
}

QIcon explorer(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.drawPixmap(0, 0, folder(size).pixmap(size, size));

    // Distinctive Windows 11 Explorer blue stand/clip at bottom
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#0078d4"));
    p.drawRoundedRect(QRectF(size * 0.26, size * 0.72, size * 0.48, size * 0.14), 3, 3);
    p.setBrush(QColor("#38bdf8"));
    p.drawRoundedRect(QRectF(size * 0.36, size * 0.75, size * 0.28, size * 0.06), 2, 2);
    return QIcon(pm);
}

QIcon fileDoc(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Clean white folded-corner document
    QPainterPath doc;
    doc.moveTo(size * 0.20, size * 0.10);
    doc.lineTo(size * 0.62, size * 0.10);
    doc.lineTo(size * 0.82, size * 0.30);
    doc.lineTo(size * 0.82, size * 0.90);
    doc.lineTo(size * 0.20, size * 0.90);
    doc.closeSubpath();

    p.setPen(QPen(QColor("#cbd5e1"), qMax(1.2, size * 0.03)));
    p.setBrush(QColor("#ffffff"));
    p.drawPath(doc);

    // Folded corner
    QPainterPath fold;
    fold.moveTo(size * 0.62, size * 0.10);
    fold.lineTo(size * 0.62, size * 0.30);
    fold.lineTo(size * 0.82, size * 0.30);
    fold.closeSubpath();
    p.setBrush(QColor("#e2e8f0"));
    p.drawPath(fold);

    // Subtle text lines
    p.setPen(QPen(QColor("#94a3b8"), qMax(1.4, size * 0.035), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(size * 0.30, size * 0.44), QPointF(size * 0.70, size * 0.44));
    p.drawLine(QPointF(size * 0.30, size * 0.56), QPointF(size * 0.70, size * 0.56));
    p.drawLine(QPointF(size * 0.30, size * 0.68), QPointF(size * 0.56, size * 0.68));
    return QIcon(pm);
}

QIcon notepad(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Teal-blue Windows 11 Notepad cover + page
    p.setPen(Qt::NoPen);
    QLinearGradient cover(0, size * 0.14, 0, size * 0.88);
    cover.setColorAt(0.0, QColor("#38bdf8"));
    cover.setColorAt(1.0, QColor("#0284c7"));
    p.setBrush(cover);
    p.drawRoundedRect(QRectF(size * 0.18, size * 0.18, size * 0.64, size * 0.72), 5, 5);

    // Spiral top rings
    p.setBrush(QColor("#0369a1"));
    for (int i = 0; i < 4; ++i) {
        const qreal x = size * (0.25 + i * 0.15);
        p.drawRoundedRect(QRectF(x, size * 0.11, size * 0.06, size * 0.13), 2, 2);
    }

    // White ruled lines
    p.setPen(QPen(QColor(255, 255, 255, 220), qMax(1.6, size * 0.045), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(size * 0.30, size * 0.40), QPointF(size * 0.70, size * 0.40));
    p.drawLine(QPointF(size * 0.30, size * 0.54), QPointF(size * 0.70, size * 0.54));
    p.drawLine(QPointF(size * 0.30, size * 0.68), QPointF(size * 0.56, size * 0.68));
    return QIcon(pm);
}

QIcon calculator(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Sleek Windows 11 Calculator body
    p.setPen(QPen(QColor("#475569"), qMax(1.2, size * 0.03)));
    p.setBrush(QColor("#334155"));
    p.drawRoundedRect(QRectF(size * 0.18, size * 0.10, size * 0.64, size * 0.80), 6, 6);

    // Top LCD screen
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#e2e8f0"));
    p.drawRoundedRect(QRectF(size * 0.25, size * 0.17, size * 0.50, size * 0.18), 3, 3);

    // 3x3 button grid with blue '=' key
    const qreal bx = size * 0.25;
    const qreal by = size * 0.41;
    const qreal bw = size * 0.14;
    const qreal gap = size * 0.04;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            p.setBrush((r == 2 && c == 2) ? QColor("#38bdf8") : QColor("#94a3b8"));
            p.drawRoundedRect(QRectF(bx + c * (bw + gap), by + r * (bw + gap), bw, bw), 2, 2);
        }
    }
    return QIcon(pm);
}

QIcon thisPc(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    p.setPen(QPen(QColor("#64748b"), qMax(1.5, size * 0.04)));
    p.setBrush(QColor("#1e293b"));
    p.drawRoundedRect(QRectF(size * 0.10, size * 0.14, size * 0.80, size * 0.54), 5, 5);

    QLinearGradient scr(size * 0.14, size * 0.18, size * 0.86, size * 0.64);
    scr.setColorAt(0.0, QColor("#38bdf8"));
    scr.setColorAt(1.0, QColor("#1d4ed8"));
    p.setPen(Qt::NoPen);
    p.setBrush(scr);
    p.drawRoundedRect(QRectF(size * 0.15, size * 0.19, size * 0.70, size * 0.44), 3, 3);

    p.setBrush(QColor("#94a3b8"));
    p.drawRect(QRectF(size * 0.43, size * 0.69, size * 0.14, size * 0.11));
    p.drawRoundedRect(QRectF(size * 0.28, size * 0.79, size * 0.44, size * 0.07), 3, 3);
    return QIcon(pm);
}

QIcon trash(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#cbd5e1"));
    p.drawRoundedRect(QRectF(size * 0.18, size * 0.18, size * 0.64, size * 0.09), 3, 3);
    p.drawRoundedRect(QRectF(size * 0.38, size * 0.11, size * 0.24, size * 0.08), 3, 3);

    QLinearGradient body(0, size * 0.28, 0, size * 0.86);
    body.setColorAt(0.0, QColor("#e2e8f0"));
    body.setColorAt(1.0, QColor("#94a3b8"));
    p.setBrush(body);
    QPainterPath bin;
    bin.moveTo(size * 0.22, size * 0.29);
    bin.lineTo(size * 0.78, size * 0.29);
    bin.lineTo(size * 0.72, size * 0.86);
    bin.lineTo(size * 0.28, size * 0.86);
    bin.closeSubpath();
    p.drawPath(bin);

    p.setPen(QPen(QColor("#64748b"), qMax(1.5, size * 0.045), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(size * 0.38, size * 0.38), QPointF(size * 0.40, size * 0.76));
    p.drawLine(QPointF(size * 0.50, size * 0.38), QPointF(size * 0.50, size * 0.76));
    p.drawLine(QPointF(size * 0.62, size * 0.38), QPointF(size * 0.60, size * 0.76));
    return QIcon(pm);
}

QIcon browser(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    QRadialGradient g(size * 0.35, size * 0.32, size * 0.6);
    g.setColorAt(0.0, QColor("#67e8f9"));
    g.setColorAt(0.55, QColor("#0284c7"));
    g.setColorAt(1.0, QColor("#1e3a8a"));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(QRectF(size * 0.10, size * 0.10, size * 0.80, size * 0.80));

    p.setPen(QPen(QColor(255, 255, 255, 175), qMax(1.3, size * 0.035)));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QRectF(size * 0.30, size * 0.12, size * 0.40, size * 0.76));
    p.drawLine(QPointF(size * 0.12, size * 0.50), QPointF(size * 0.88, size * 0.50));
    p.drawArc(QRectF(size * 0.16, size * 0.24, size * 0.68, size * 0.22), 0, -180 * 16);
    p.drawArc(QRectF(size * 0.16, size * 0.54, size * 0.68, size * 0.22), 0, 180 * 16);
    return QIcon(pm);
}

QIcon terminal(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    p.setPen(QPen(QColor("#52525b"), qMax(1.5, size * 0.04)));
    p.setBrush(QColor("#18181b"));
    p.drawRoundedRect(QRectF(size * 0.10, size * 0.16, size * 0.80, size * 0.68), 6, 6);

    p.setPen(QPen(QColor("#4cc2ff"), qMax(2.0, size * 0.065), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(size * 0.24, size * 0.38), QPointF(size * 0.40, size * 0.50));
    p.drawLine(QPointF(size * 0.40, size * 0.50), QPointF(size * 0.24, size * 0.62));
    p.setPen(QPen(QColor("#e4e4e7"), qMax(2.0, size * 0.065), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(size * 0.48, size * 0.62), QPointF(size * 0.72, size * 0.62));
    return QIcon(pm);
}

QIcon settings(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    const qreal cx = size / 2.0;
    const qreal cy = size / 2.0;
    const qreal outerR = size * 0.42;
    const qreal innerR = size * 0.30;

    QPainterPath gear;
    const int teeth = 8;
    for (int i = 0; i < teeth * 2; ++i) {
        const qreal angle = i * M_PI / teeth;
        const qreal r = (i % 2 == 0) ? outerR : innerR;
        const QPointF pt(cx + r * qCos(angle), cy + r * qSin(angle));
        if (i == 0) gear.moveTo(pt);
        else gear.lineTo(pt);
    }
    gear.closeSubpath();

    QLinearGradient g(0, 0, size, size);
    g.setColorAt(0.0, QColor("#94a3b8"));
    g.setColorAt(1.0, QColor("#475569"));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawPath(gear);

    p.setBrush(QColor("#f8fafc"));
    p.drawEllipse(QPointF(cx, cy), size * 0.16, size * 0.16);
    p.setBrush(QColor("#0078d4"));
    p.drawEllipse(QPointF(cx, cy), size * 0.09, size * 0.09);
    return QIcon(pm);
}

QIcon weather(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);

    QRadialGradient sun(size * 0.62, size * 0.34, size * 0.28);
    sun.setColorAt(0.0, QColor("#fde047"));
    sun.setColorAt(1.0, QColor("#f59e0b"));
    p.setBrush(sun);
    p.drawEllipse(QPointF(size * 0.62, size * 0.34), size * 0.22, size * 0.22);

    QLinearGradient cl(0, size * 0.40, 0, size * 0.82);
    cl.setColorAt(0.0, QColor("#ffffff"));
    cl.setColorAt(1.0, QColor("#cbd5e1"));
    p.setBrush(cl);
    p.drawEllipse(QPointF(size * 0.34, size * 0.58), size * 0.18, size * 0.16);
    p.drawEllipse(QPointF(size * 0.54, size * 0.54), size * 0.22, size * 0.20);
    p.drawRoundedRect(QRectF(size * 0.20, size * 0.56, size * 0.56, size * 0.22), 6, 6);
    return QIcon(pm);
}

QIcon paint(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Cream artist palette with a thumb hole
    QPainterPath pal;
    pal.addEllipse(QRectF(size * 0.08, size * 0.18, size * 0.74, size * 0.64));
    QPainterPath hole;
    hole.addEllipse(QRectF(size * 0.20, size * 0.54, size * 0.14, size * 0.12));
    pal = pal.subtracted(hole);
    QLinearGradient pg(0, size * 0.18, 0, size * 0.82);
    pg.setColorAt(0.0, QColor("#fffbeb"));
    pg.setColorAt(1.0, QColor("#fcd9a0"));
    p.setPen(QPen(QColor("#d4a35a"), qMax(1.0, size * 0.025)));
    p.setBrush(pg);
    p.drawPath(pal);

    // Paint blobs
    p.setPen(Qt::NoPen);
    const struct { qreal x, y; const char *c; } blobs[] = {
        {0.28, 0.38, "#ef4444"}, {0.44, 0.29, "#f59e0b"},
        {0.61, 0.33, "#22c55e"}, {0.48, 0.66, "#3b82f6"},
    };
    for (const auto &b : blobs) {
        p.setBrush(QColor(b.c));
        p.drawEllipse(QPointF(size * b.x, size * b.y), size * 0.075, size * 0.075);
    }

    // Diagonal brush: wooden handle, metal ferrule, blue tip
    p.setPen(QPen(QColor("#92400e"), qMax(2.0, size * 0.07), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(size * 0.90, size * 0.10), QPointF(size * 0.72, size * 0.40));
    p.setPen(QPen(QColor("#94a3b8"), qMax(2.0, size * 0.08), Qt::SolidLine, Qt::FlatCap));
    p.drawLine(QPointF(size * 0.72, size * 0.40), QPointF(size * 0.67, size * 0.49));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#0284c7"));
    QPainterPath tip;
    tip.moveTo(size * 0.63, size * 0.46);
    tip.quadTo(size * 0.72, size * 0.50, size * 0.70, size * 0.53);
    tip.quadTo(size * 0.64, size * 0.66, size * 0.56, size * 0.68);
    tip.quadTo(size * 0.58, size * 0.56, size * 0.63, size * 0.46);
    p.drawPath(tip);
    return QIcon(pm);
}

QIcon taskManager(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Window body
    const QRectF win(size * 0.10, size * 0.14, size * 0.80, size * 0.72);
    QLinearGradient bg(win.topLeft(), win.bottomLeft());
    bg.setColorAt(0.0, QColor("#ffffff"));
    bg.setColorAt(1.0, QColor("#e8f1fb"));
    p.setPen(QPen(QColor("#7aa7d6"), qMax(1.0, size * 0.028)));
    p.setBrush(bg);
    p.drawRoundedRect(win, size * 0.10, size * 0.10);

    // Title strip
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#0067c0"));
    QPainterPath strip;
    strip.addRoundedRect(QRectF(win.left(), win.top(), win.width(), size * 0.16), size * 0.10, size * 0.10);
    strip.addRect(QRectF(win.left(), win.top() + size * 0.08, win.width(), size * 0.08));
    p.drawPath(strip.simplified());

    // Activity chart (filled area + line)
    const qreal bx = win.left() + size * 0.06, by = win.bottom() - size * 0.08;
    const qreal pts[][2] = {{0.00, 0.10}, {0.14, 0.22}, {0.26, 0.16}, {0.38, 0.36},
                            {0.50, 0.24}, {0.60, 0.40}, {0.68, 0.30}};
    QPainterPath line, fill;
    fill.moveTo(bx, by);
    for (int i = 0; i < 7; ++i) {
        const QPointF pt(bx + size * pts[i][0], by - size * pts[i][1]);
        if (i == 0) line.moveTo(pt); else line.lineTo(pt);
        fill.lineTo(pt);
    }
    fill.lineTo(bx + size * pts[6][0], by);
    fill.closeSubpath();
    p.setBrush(QColor(22, 163, 74, 60));
    p.drawPath(fill);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#16a34a"), qMax(1.4, size * 0.05), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(line);
    return QIcon(pm);
}

QIcon diskDrive(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Drive enclosure
    const QRectF body(size * 0.08, size * 0.30, size * 0.84, size * 0.42);
    QLinearGradient g(body.topLeft(), body.bottomLeft());
    g.setColorAt(0.0, QColor("#f1f5f9"));
    g.setColorAt(1.0, QColor("#a8b4c4"));
    p.setPen(QPen(QColor("#64748b"), qMax(1.0, size * 0.028)));
    p.setBrush(g);
    p.drawRoundedRect(body, size * 0.08, size * 0.08);

    // Front panel band
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#475569"));
    p.drawRoundedRect(QRectF(body.left() + size * 0.05, body.top() + body.height() * 0.58,
                             body.width() - size * 0.10, body.height() * 0.24), size * 0.03, size * 0.03);

    // Activity LED + vent slots
    p.setBrush(QColor("#22c55e"));
    p.drawEllipse(QPointF(body.right() - size * 0.12, body.top() + body.height() * 0.70), size * 0.035, size * 0.035);
    p.setPen(QPen(QColor("#94a3b8"), qMax(1.0, size * 0.025), Qt::SolidLine, Qt::RoundCap));
    for (int i = 0; i < 3; ++i) {
        const qreal x = body.left() + size * (0.12 + i * 0.06);
        p.drawLine(QPointF(x, body.top() + body.height() * 0.66), QPointF(x, body.top() + body.height() * 0.76));
    }
    return QIcon(pm);
}

QIcon account(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    const QRectF disc(size * 0.08, size * 0.08, size * 0.84, size * 0.84);
    QLinearGradient g(disc.topLeft(), disc.bottomRight());
    g.setColorAt(0.0, QColor("#4cc2ff"));
    g.setColorAt(1.0, QColor("#0067c0"));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(disc);

    // White head + shoulders clipped to the disc
    QPainterPath clip;
    clip.addEllipse(disc);
    p.setClipPath(clip);
    p.setBrush(QColor("#ffffff"));
    p.drawEllipse(QPointF(size * 0.50, size * 0.38), size * 0.15, size * 0.15);
    p.drawEllipse(QRectF(size * 0.22, size * 0.60, size * 0.56, size * 0.50));
    return QIcon(pm);
}

QIcon personalize(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Handle
    QLinearGradient hg(size * 0.86, size * 0.12, size * 0.56, size * 0.46);
    hg.setColorAt(0.0, QColor("#a78bfa"));
    hg.setColorAt(1.0, QColor("#6d28d9"));
    p.setPen(QPen(QBrush(hg), qMax(2.0, size * 0.13), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(size * 0.84, size * 0.14), QPointF(size * 0.58, size * 0.42));
    // Ferrule
    p.setPen(QPen(QColor("#94a3b8"), qMax(2.0, size * 0.16), Qt::SolidLine, Qt::FlatCap));
    p.drawLine(QPointF(size * 0.58, size * 0.42), QPointF(size * 0.50, size * 0.50));
    // Bristle tip with warm paint gradient
    QLinearGradient tg(size * 0.48, size * 0.46, size * 0.14, size * 0.86);
    tg.setColorAt(0.0, QColor("#f472b6"));
    tg.setColorAt(1.0, QColor("#f59e0b"));
    p.setPen(Qt::NoPen);
    p.setBrush(tg);
    QPainterPath tip;
    tip.moveTo(size * 0.44, size * 0.44);
    tip.quadTo(size * 0.60, size * 0.56, size * 0.54, size * 0.62);
    tip.quadTo(size * 0.40, size * 0.84, size * 0.12, size * 0.88);
    tip.quadTo(size * 0.24, size * 0.76, size * 0.24, size * 0.62);
    tip.quadTo(size * 0.30, size * 0.48, size * 0.44, size * 0.44);
    p.drawPath(tip);
    return QIcon(pm);
}

QIcon gaming(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Controller body with two grips
    QPainterPath body;
    body.addRoundedRect(QRectF(size * 0.08, size * 0.28, size * 0.84, size * 0.36), size * 0.16, size * 0.16);
    body.addEllipse(QRectF(size * 0.08, size * 0.40, size * 0.30, size * 0.42));
    body.addEllipse(QRectF(size * 0.62, size * 0.40, size * 0.30, size * 0.42));
    body = body.simplified();
    QLinearGradient g(0, size * 0.28, 0, size * 0.82);
    g.setColorAt(0.0, QColor("#64748b"));
    g.setColorAt(1.0, QColor("#334155"));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawPath(body);

    // D-pad
    p.setBrush(QColor("#f8fafc"));
    p.drawRect(QRectF(size * 0.20, size * 0.43, size * 0.16, size * 0.05));
    p.drawRect(QRectF(size * 0.255, size * 0.375, size * 0.05, size * 0.16));
    // Face buttons
    p.setBrush(QColor("#22c55e"));
    p.drawEllipse(QPointF(size * 0.70, size * 0.51), size * 0.04, size * 0.04);
    p.setBrush(QColor("#ef4444"));
    p.drawEllipse(QPointF(size * 0.77, size * 0.44), size * 0.04, size * 0.04);
    p.setBrush(QColor("#3b82f6"));
    p.drawEllipse(QPointF(size * 0.63, size * 0.44), size * 0.04, size * 0.04);
    p.setBrush(QColor("#facc15"));
    p.drawEllipse(QPointF(size * 0.70, size * 0.37), size * 0.04, size * 0.04);
    return QIcon(pm);
}

QIcon timeLanguage(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Globe (back, top-left)
    const QRectF globe(size * 0.06, size * 0.06, size * 0.64, size * 0.64);
    QRadialGradient gg(globe.center() - QPointF(size * 0.10, size * 0.10), size * 0.42);
    gg.setColorAt(0.0, QColor("#7dd3fc"));
    gg.setColorAt(1.0, QColor("#0369a1"));
    p.setPen(Qt::NoPen);
    p.setBrush(gg);
    p.drawEllipse(globe);
    p.setPen(QPen(QColor(255, 255, 255, 190), qMax(1.0, size * 0.035)));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QRectF(globe.left() + globe.width() * 0.28, globe.top(), globe.width() * 0.44, globe.height()));
    p.drawLine(QPointF(globe.left(), globe.center().y()), QPointF(globe.right(), globe.center().y()));

    // Clock (front, bottom-right)
    const QPointF c(size * 0.68, size * 0.68);
    const qreal r = size * 0.26;
    p.setPen(QPen(QColor("#ffffff"), qMax(1.0, size * 0.05)));
    p.setBrush(QColor("#ffffff"));
    p.drawEllipse(c, r, r);
    p.setPen(QPen(QColor("#0067c0"), qMax(1.0, size * 0.05)));
    p.setBrush(QColor("#eff6ff"));
    p.drawEllipse(c, r * 0.86, r * 0.86);
    p.setPen(QPen(QColor("#1e293b"), qMax(1.0, size * 0.05), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c, c + QPointF(0, -r * 0.55));
    p.drawLine(c, c + QPointF(r * 0.42, r * 0.12));
    return QIcon(pm);
}

QIcon privacyShield(int size)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    QPainterPath shield;
    shield.moveTo(size * 0.50, size * 0.06);
    shield.cubicTo(size * 0.64, size * 0.15, size * 0.76, size * 0.18, size * 0.86, size * 0.18);
    shield.lineTo(size * 0.86, size * 0.46);
    shield.cubicTo(size * 0.86, size * 0.70, size * 0.68, size * 0.86, size * 0.50, size * 0.94);
    shield.cubicTo(size * 0.32, size * 0.86, size * 0.14, size * 0.70, size * 0.14, size * 0.46);
    shield.lineTo(size * 0.14, size * 0.18);
    shield.cubicTo(size * 0.24, size * 0.18, size * 0.36, size * 0.15, size * 0.50, size * 0.06);
    shield.closeSubpath();
    QLinearGradient g(0, size * 0.06, 0, size * 0.94);
    g.setColorAt(0.0, QColor("#60a5fa"));
    g.setColorAt(1.0, QColor("#1d4ed8"));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawPath(shield);

    p.setPen(QPen(QColor("#ffffff"), qMax(1.4, size * 0.08), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    QPainterPath check;
    check.moveTo(size * 0.34, size * 0.50);
    check.lineTo(size * 0.46, size * 0.62);
    check.lineTo(size * 0.67, size * 0.38);
    p.drawPath(check);
    return QIcon(pm);
}

// Knipprogramma: Fluent "cut" (scissors) glyph, with a painted scissors fallback when the font is missing
static QIcon snipScissors(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("cut"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.08), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    // Two finger rings at the bottom, blades crossing towards the top
    p.drawEllipse(QRectF(size * 0.12, size * 0.62, size * 0.26, size * 0.26));
    p.drawEllipse(QRectF(size * 0.62, size * 0.62, size * 0.26, size * 0.26));
    p.drawLine(QPointF(size * 0.33, size * 0.65), QPointF(size * 0.70, size * 0.10));
    p.drawLine(QPointF(size * 0.67, size * 0.65), QPointF(size * 0.30, size * 0.10));
    return QIcon(pm);
}

QIcon forAppId(const QString &id, int sz)
{
    const QColor blue("#2b8fe0"); // readable on a light and on a dark taskbar
    if (id == "settings") return settings(sz);
    if (id == "taskmgr") return taskManager(sz);
    if (id == "explorer") return explorer(sz);
    if (id == "browser") return browser(sz);
    if (id == "terminal") return terminal(sz);
    if (id == "calculator") return calculator(sz);
    if (id == "notepad" || id == "sticky") return notepad(sz);
    if (id == "paint") return paint(sz);
    if (id == "store") return store(sz);
    if (id == "onlyoffice") return fileDoc(sz);
    if (id == "photos") return fluentGlyph("image", sz, blue);
    if (id == "clock") return fluentGlyph("clock", sz, blue);
    if (id == "snip") return snipScissors(sz, blue);
    if (id == "recorder") return fluentGlyph("mic", sz, QColor("#dc2626"));
    if (id == "disks") return diskDrive(sz);
    if (id == "devicemanager") return fluentGlyph("usb", sz, blue);
    if (id == "winver") return fluentGlyph("info", sz, blue);
    if (id == "eventviewer") return fluentGlyph("clipboard", sz, blue);
    if (id == "thispc") return thisPc(sz);
    if (id == "camera") return fluentGlyph("camera", sz, blue);
    if (id == "trash") return trash(sz);
    if (id == "gaming") return gaming(sz);
    if (id == "security") return privacyShield(sz);
    if (id == "weather") return weather(sz);
    if (id == "contacts") return account(sz);
    if (id == "drivers") return fluentGlyph("properties", sz, blue);
    if (id == "ai") return fluentGlyph("star", sz, QColor("#7c3aed"));
    if (id == "mediaplayer") return fluentGlyph("run", sz, QColor("#ea580c"));
    if (id == "maps") return fluentGlyph("location", sz, QColor("#059669"));
    if (id == "mail") return fluentGlyph("mail", sz, blue);
    if (id == "phonelink") return fluentGlyph("phone", sz, blue);
    if (id == "rdp") return fluentGlyph("cast", sz, blue);
    if (id == "eventviewer") return fluentGlyph("details", sz, blue);
    if (id == "services") return fluentGlyph("settings", sz, QColor("#7a7a84"));
    if (id == "crashes") return fluentGlyph("info", sz, QColor("#dc2626"));
    if (id == "feedback") return fluentGlyph("edit", sz, blue);
    if (id == "recovery") return fluentGlyph("clock", sz, QColor("#0d9488"));
    if (id == "tips") return fluentGlyph("apps", sz, QColor("#ca8a04"));
    return folder(sz);
}

// ============================================================================
// Crisp thin-line Windows 11 Fluent UI icons
// ============================================================================
QIcon search(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("search"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.5, size * 0.09), Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QRectF(size * 0.16, size * 0.16, size * 0.48, size * 0.48));
    p.drawLine(QPointF(size * 0.58, size * 0.58), QPointF(size * 0.84, size * 0.84));
    return QIcon(pm);
}

QIcon volume(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("volume"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.075), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);

    QPainterPath spk;
    spk.moveTo(size * 0.16, size * 0.40);
    spk.lineTo(size * 0.32, size * 0.40);
    spk.lineTo(size * 0.52, size * 0.22);
    spk.lineTo(size * 0.52, size * 0.78);
    spk.lineTo(size * 0.32, size * 0.60);
    spk.lineTo(size * 0.16, size * 0.60);
    spk.closeSubpath();
    p.drawPath(spk);

    p.drawArc(QRectF(size * 0.48, size * 0.34, size * 0.24, size * 0.32), -55 * 16, 110 * 16);
    p.drawArc(QRectF(size * 0.54, size * 0.22, size * 0.32, size * 0.56), -55 * 16, 110 * 16);
    return QIcon(pm);
}

QIcon soundMixer(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("sound_mixer"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.075), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(size * 0.14, size * 0.32), QPointF(size * 0.86, size * 0.32));
    p.drawLine(QPointF(size * 0.14, size * 0.68), QPointF(size * 0.86, size * 0.68));
    p.setBrush(ink);
    p.drawEllipse(QPointF(size * 0.36, size * 0.32), size * 0.09, size * 0.09);
    p.drawEllipse(QPointF(size * 0.66, size * 0.68), size * 0.09, size * 0.09);
    return QIcon(pm);
}

QIcon network(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("network"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.5, size * 0.08), Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(size * 0.08, size * 0.22, size * 0.84, size * 0.72), 45 * 16, 90 * 16);
    p.drawArc(QRectF(size * 0.22, size * 0.38, size * 0.56, size * 0.50), 45 * 16, 90 * 16);
    p.drawArc(QRectF(size * 0.35, size * 0.53, size * 0.30, size * 0.28), 45 * 16, 90 * 16);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawEllipse(QPointF(size * 0.50, size * 0.77), size * 0.07, size * 0.07);
    return QIcon(pm);
}

QIcon bluetooth(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("bluetooth"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.5, size * 0.08), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    QPainterPath bt;
    bt.moveTo(size * 0.30, size * 0.30);
    bt.lineTo(size * 0.70, size * 0.68);
    bt.lineTo(size * 0.50, size * 0.86);
    bt.lineTo(size * 0.50, size * 0.14);
    bt.lineTo(size * 0.70, size * 0.32);
    bt.lineTo(size * 0.30, size * 0.70);
    p.drawPath(bt);
    return QIcon(pm);
}

QIcon airplane(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("airplane"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.075), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    QPainterPath pl;
    pl.moveTo(size * 0.86, size * 0.50);
    pl.lineTo(size * 0.58, size * 0.42);
    pl.lineTo(size * 0.42, size * 0.16);
    pl.lineTo(size * 0.34, size * 0.16);
    pl.lineTo(size * 0.42, size * 0.44);
    pl.lineTo(size * 0.24, size * 0.44);
    pl.lineTo(size * 0.16, size * 0.32);
    pl.lineTo(size * 0.12, size * 0.32);
    pl.lineTo(size * 0.18, size * 0.50);
    pl.lineTo(size * 0.12, size * 0.68);
    pl.lineTo(size * 0.16, size * 0.68);
    pl.lineTo(size * 0.24, size * 0.56);
    pl.lineTo(size * 0.42, size * 0.56);
    pl.lineTo(size * 0.34, size * 0.84);
    pl.lineTo(size * 0.42, size * 0.84);
    pl.lineTo(size * 0.58, size * 0.58);
    pl.closeSubpath();
    p.drawPath(pl);
    return QIcon(pm);
}

QIcon nightLight(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("night"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.075), Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(size * 0.50, size * 0.50), size * 0.18, size * 0.18);
    for (int i = 0; i < 8; ++i) {
        const qreal a = i * M_PI / 4.0;
        p.drawLine(QPointF(size * 0.50 + size * 0.26 * qCos(a), size * 0.50 + size * 0.26 * qSin(a)),
                   QPointF(size * 0.50 + size * 0.36 * qCos(a), size * 0.50 + size * 0.36 * qSin(a)));
    }
    return QIcon(pm);
}

QIcon hotspot(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("hotspot"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.075), Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(size * 0.14, size * 0.18, size * 0.72, size * 0.60), -35 * 16, 70 * 16);
    p.drawArc(QRectF(size * 0.14, size * 0.18, size * 0.72, size * 0.60), 145 * 16, 70 * 16);
    p.drawArc(QRectF(size * 0.28, size * 0.28, size * 0.44, size * 0.40), -35 * 16, 70 * 16);
    p.drawArc(QRectF(size * 0.28, size * 0.28, size * 0.44, size * 0.40), 145 * 16, 70 * 16);
    p.drawLine(QPointF(size * 0.50, size * 0.52), QPointF(size * 0.50, size * 0.82));
    p.setBrush(ink);
    p.drawEllipse(QPointF(size * 0.50, size * 0.48), size * 0.07, size * 0.07);
    return QIcon(pm);
}

QIcon accessibility(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("accessibility"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.075), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(size * 0.50, size * 0.24), size * 0.09, size * 0.09);
    p.drawLine(QPointF(size * 0.22, size * 0.42), QPointF(size * 0.78, size * 0.42));
    p.drawLine(QPointF(size * 0.50, size * 0.42), QPointF(size * 0.50, size * 0.62));
    p.drawLine(QPointF(size * 0.50, size * 0.62), QPointF(size * 0.34, size * 0.84));
    p.drawLine(QPointF(size * 0.50, size * 0.62), QPointF(size * 0.66, size * 0.84));
    return QIcon(pm);
}

QIcon captions(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("captions"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.075), Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(size * 0.14, size * 0.24, size * 0.72, size * 0.52), 3, 3);
    p.drawLine(QPointF(size * 0.26, size * 0.52), QPointF(size * 0.46, size * 0.52));
    p.drawLine(QPointF(size * 0.54, size * 0.52), QPointF(size * 0.74, size * 0.52));
    p.drawLine(QPointF(size * 0.26, size * 0.64), QPointF(size * 0.64, size * 0.64));
    return QIcon(pm);
}

QIcon share(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("share"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.075), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(size * 0.16, size * 0.34, size * 0.56, size * 0.48), 3, 3);
    p.drawLine(QPointF(size * 0.48, size * 0.52), QPointF(size * 0.82, size * 0.18));
    p.drawLine(QPointF(size * 0.62, size * 0.18), QPointF(size * 0.82, size * 0.18));
    p.drawLine(QPointF(size * 0.82, size * 0.18), QPointF(size * 0.82, size * 0.38));
    return QIcon(pm);
}

QIcon castScreen(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("cast"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.075), Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(size * 0.14, size * 0.22, size * 0.72, size * 0.56), 3, 3);
    p.drawArc(QRectF(size * 0.04, size * 0.52, size * 0.38, size * 0.38), 0, 90 * 16);
    p.drawArc(QRectF(size * 0.10, size * 0.60, size * 0.24, size * 0.24), 0, 90 * 16);
    return QIcon(pm);
}

QIcon project(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("project"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.075)));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(size * 0.12, size * 0.22, size * 0.46, size * 0.44), 2, 2);
    p.drawRoundedRect(QRectF(size * 0.42, size * 0.34, size * 0.46, size * 0.44), 2, 2);
    return QIcon(pm);
}

QIcon taskView(int size, const QColor &ink)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.06)));
    p.setBrush(QColor(ink.red(), ink.green(), ink.blue(), 35));
    p.drawRoundedRect(QRectF(size * 0.14, size * 0.20, size * 0.50, size * 0.44), 3, 3);
    p.setPen(QPen(ink, qMax(1.4, size * 0.06)));
    p.setBrush(QColor("#ffffff"));
    p.drawRoundedRect(QRectF(size * 0.34, size * 0.36, size * 0.52, size * 0.44), 3, 3);
    return QIcon(pm);
}

QIcon chevronUp(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("chevron_up"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.10), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(size * 0.24, size * 0.62), QPointF(size * 0.50, size * 0.36));
    p.drawLine(QPointF(size * 0.50, size * 0.36), QPointF(size * 0.76, size * 0.62));
    return QIcon(pm);
}

QIcon batteryLevel(int size, const QColor &ink, int percent, bool charging)
{
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const bool low = percent <= 20 && !charging;
    p.setPen(QPen(ink, qMax(1.1, size * 0.06)));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(size * 0.05, size * 0.27, size * 0.78, size * 0.46), size * 0.13, size * 0.13);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawRoundedRect(QRectF(size * 0.87, size * 0.41, size * 0.07, size * 0.18), 1, 1);
    p.setBrush(low ? QColor("#e8590c") : ink);
    const qreal room = size * 0.60;
    p.drawRoundedRect(QRectF(size * 0.14, size * 0.36, qMax(size * 0.05, room * qBound(0, percent, 100) / 100.0), size * 0.28), 1, 1);
    if (charging) {
        const QPolygonF bolt{{size * 0.52, size * 0.08}, {size * 0.28, size * 0.54}, {size * 0.44, size * 0.54},
                             {size * 0.36, size * 0.92}, {size * 0.62, size * 0.44}, {size * 0.46, size * 0.44}};
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.setPen(QPen(Qt::black, size * 0.12));
        p.drawPolygon(bolt);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawPolygon(bolt);
    }
    return QIcon(pm);
}

QIcon battery(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("battery"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.3, size * 0.07)));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(size * 0.10, size * 0.28, size * 0.72, size * 0.44), 2.5, 2.5);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawRoundedRect(QRectF(size * 0.85, size * 0.40, size * 0.08, size * 0.20), 1, 1);
    p.drawRoundedRect(QRectF(size * 0.18, size * 0.36, size * 0.52, size * 0.28), 1.5, 1.5);
    return QIcon(pm);
}

QIcon bell(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("bell"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.4, size * 0.08), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    QPainterPath b;
    b.moveTo(size * 0.24, size * 0.68);
    b.lineTo(size * 0.76, size * 0.68);
    b.lineTo(size * 0.68, size * 0.56);
    b.lineTo(size * 0.68, size * 0.38);
    b.arcTo(QRectF(size * 0.32, size * 0.20, size * 0.36, size * 0.36), 0, 180);
    b.lineTo(size * 0.32, size * 0.56);
    b.closeSubpath();
    p.drawPath(b);
    p.drawArc(QRectF(size * 0.42, size * 0.66, size * 0.16, size * 0.16), 0, -180 * 16);
    return QIcon(pm);
}

QIcon performance(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("performance"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, qMax(1.3, size * 0.075), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(size * 0.12, size * 0.16, size * 0.76, size * 0.68), 2.5, 2.5);
    QPainterPath pulse;
    pulse.moveTo(size * 0.20, size * 0.56);
    pulse.lineTo(size * 0.36, size * 0.56);
    pulse.lineTo(size * 0.44, size * 0.34);
    pulse.lineTo(size * 0.56, size * 0.70);
    pulse.lineTo(size * 0.64, size * 0.48);
    pulse.lineTo(size * 0.80, size * 0.48);
    p.drawPath(pulse);
    return QIcon(pm);
}

QIcon userPerson(int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(QStringLiteral("user"), size, ink); !fi.isNull())
        return fi;
    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = size, h = size;
    p.setPen(QPen(ink, qMax(1.3, size * 0.08), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QRectF(w * 0.32, h * 0.16, w * 0.36, h * 0.34));
    p.drawArc(QRectF(w * 0.18, h * 0.56, w * 0.64, h * 0.42), 15 * 16, 150 * 16);
    return QIcon(pm);
}

QIcon fluentGlyph(const QString &key, int size, const QColor &ink)
{
    if (QIcon fi = FluentFont::icon(key, size, ink); !fi.isNull())
        return fi;
    if (key == "sound") return volume(size, ink);
    if (key == "bell") return bell(size, ink);
    if (key == "bluetooth") return bluetooth(size, ink);
    if (key == "wifi" || key == "ethernet") return network(size, ink);
    if (key == "airplane") return airplane(size, ink);
    if (key == "night") return nightLight(size, ink);
    if (key == "hotspot") return hotspot(size, ink);
    if (key == "multitask" || key == "start") return taskView(size, ink);
    if (key == "user") return userPerson(size, ink);
    if (key == "scale" || key == "search") return search(size, ink);
    if (key == "captions") return captions(size, ink);

    QPixmap pm = makeCanvas(size);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = size, h = size;
    p.setPen(QPen(ink, qMax(1.25, size * 0.075), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);

    if (key == "display" || key == "hdr" || key == "video") {
        p.drawRoundedRect(QRectF(w * 0.12, h * 0.18, w * 0.76, h * 0.50), 2, 2);
        p.drawLine(QPointF(w * 0.34, h * 0.82), QPointF(w * 0.66, h * 0.82));
        p.drawLine(QPointF(w * 0.50, h * 0.68), QPointF(w * 0.50, h * 0.82));
    } else if (key == "focus" || key == "clock") {
        p.drawEllipse(QRectF(w * 0.16, h * 0.16, w * 0.68, h * 0.68));
        p.drawLine(QPointF(w * 0.50, h * 0.50), QPointF(w * 0.50, h * 0.30));
        p.drawLine(QPointF(w * 0.50, h * 0.50), QPointF(w * 0.66, h * 0.56));
    } else if (key == "power") {
        p.drawArc(QRectF(w * 0.20, h * 0.22, w * 0.60, h * 0.60), 125 * 16, 290 * 16);
        p.drawLine(QPointF(w * 0.50, h * 0.14), QPointF(w * 0.50, h * 0.46));
    } else if (key == "storage" || key == "usb") {
        p.drawRoundedRect(QRectF(w * 0.14, h * 0.24, w * 0.72, h * 0.52), 2.5, 2.5);
        p.drawLine(QPointF(w * 0.14, h * 0.58), QPointF(w * 0.86, h * 0.58));
        p.drawPoint(QPointF(w * 0.72, h * 0.68));
    } else if (key == "check") {
        p.drawEllipse(QRectF(w * 0.14, h * 0.14, w * 0.72, h * 0.72));
        p.drawLine(QPointF(w * 0.34, h * 0.52), QPointF(w * 0.46, h * 0.64));
        p.drawLine(QPointF(w * 0.46, h * 0.64), QPointF(w * 0.68, h * 0.38));
    } else if (key == "clipboard") {
        p.drawRoundedRect(QRectF(w * 0.22, h * 0.20, w * 0.56, h * 0.66), 2, 2);
        p.drawRoundedRect(QRectF(w * 0.36, h * 0.12, w * 0.28, h * 0.14), 1.5, 1.5);
    } else if (key == "info") {
        p.drawEllipse(QRectF(w * 0.16, h * 0.16, w * 0.68, h * 0.68));
        p.drawLine(QPointF(w * 0.50, h * 0.46), QPointF(w * 0.50, h * 0.68));
        p.drawPoint(QPointF(w * 0.50, h * 0.34));
    } else if (key == "lock" || key == "vpn" || key == "key") {
        p.drawRoundedRect(QRectF(w * 0.22, h * 0.44, w * 0.56, h * 0.40), 2, 2);
        p.drawArc(QRectF(w * 0.32, h * 0.18, w * 0.36, h * 0.46), 0, 180 * 16);
    } else if (key == "keyboard") {
        p.drawRoundedRect(QRectF(w * 0.12, h * 0.28, w * 0.76, h * 0.44), 2, 2);
        p.drawLine(QPointF(w * 0.30, h * 0.60), QPointF(w * 0.70, h * 0.60));
        p.drawLine(QPointF(w * 0.24, h * 0.44), QPointF(w * 0.34, h * 0.44));
        p.drawLine(QPointF(w * 0.45, h * 0.44), QPointF(w * 0.55, h * 0.44));
        p.drawLine(QPointF(w * 0.66, h * 0.44), QPointF(w * 0.76, h * 0.44));
    } else if (key == "mouse") {
        p.drawRoundedRect(QRectF(w * 0.28, h * 0.14, w * 0.44, h * 0.72), w * 0.22, w * 0.22);
        p.drawLine(QPointF(w * 0.50, h * 0.26), QPointF(w * 0.50, h * 0.40));
    } else if (key == "printer") {
        p.drawRoundedRect(QRectF(w * 0.16, h * 0.38, w * 0.68, h * 0.34), 2, 2);
        p.drawRect(QRectF(w * 0.30, h * 0.18, w * 0.40, h * 0.20));
        p.drawRect(QRectF(w * 0.30, h * 0.58, w * 0.40, h * 0.24));
    } else if (key == "phone") {
        p.drawRoundedRect(QRectF(w * 0.28, h * 0.14, w * 0.44, h * 0.72), 2.5, 2.5);
        p.drawLine(QPointF(w * 0.44, h * 0.76), QPointF(w * 0.56, h * 0.76));
    } else if (key == "camera") {
        p.drawRoundedRect(QRectF(w * 0.14, h * 0.28, w * 0.72, h * 0.52), 2.5, 2.5);
        p.drawEllipse(QRectF(w * 0.36, h * 0.40, w * 0.28, h * 0.28));
    } else if (key == "image") {
        p.drawRoundedRect(QRectF(w * 0.14, h * 0.20, w * 0.72, h * 0.60), 2, 2);
        p.drawLine(QPointF(w * 0.18, h * 0.70), QPointF(w * 0.44, h * 0.48));
        p.drawLine(QPointF(w * 0.44, h * 0.48), QPointF(w * 0.62, h * 0.64));
        p.drawLine(QPointF(w * 0.62, h * 0.64), QPointF(w * 0.80, h * 0.46));
    } else if (key == "palette" || key == "contrast") {
        p.drawEllipse(QRectF(w * 0.16, h * 0.16, w * 0.68, h * 0.68));
        p.drawLine(QPointF(w * 0.50, h * 0.16), QPointF(w * 0.50, h * 0.84));
    } else if (key == "taskbar") {
        p.drawRoundedRect(QRectF(w * 0.12, h * 0.20, w * 0.76, h * 0.60), 2, 2);
        p.drawLine(QPointF(w * 0.12, h * 0.64), QPointF(w * 0.88, h * 0.64));
    } else if (key == "apps") {
        p.drawRoundedRect(QRectF(w * 0.16, h * 0.16, w * 0.28, h * 0.28), 1.5, 1.5);
        p.drawRoundedRect(QRectF(w * 0.56, h * 0.16, w * 0.28, h * 0.28), 1.5, 1.5);
        p.drawRoundedRect(QRectF(w * 0.16, h * 0.56, w * 0.28, h * 0.28), 1.5, 1.5);
        p.drawRoundedRect(QRectF(w * 0.56, h * 0.56, w * 0.28, h * 0.28), 1.5, 1.5);
    } else if (key == "globe" || key == "proxy") {
        p.drawEllipse(QRectF(w * 0.16, h * 0.16, w * 0.68, h * 0.68));
        p.drawEllipse(QRectF(w * 0.34, h * 0.16, w * 0.32, h * 0.68));
        p.drawLine(QPointF(w * 0.16, h * 0.50), QPointF(w * 0.84, h * 0.50));
    } else if (key == "mic") {
        p.drawRoundedRect(QRectF(w * 0.36, h * 0.16, w * 0.28, h * 0.42), w * 0.14, w * 0.14);
        p.drawArc(QRectF(w * 0.24, h * 0.36, w * 0.52, h * 0.34), 180 * 16, 180 * 16);
        p.drawLine(QPointF(w * 0.50, h * 0.70), QPointF(w * 0.50, h * 0.84));
    } else if (key == "rotate") {
        p.drawArc(QRectF(w * 0.18, h * 0.18, w * 0.64, h * 0.64), 30 * 16, 280 * 16);
        p.drawLine(QPointF(w * 0.74, h * 0.22), QPointF(w * 0.74, h * 0.40));
        p.drawLine(QPointF(w * 0.58, h * 0.40), QPointF(w * 0.74, h * 0.40));
    } else if (key == "font") {
        p.drawLine(QPointF(w * 0.22, h * 0.78), QPointF(w * 0.46, h * 0.22));
        p.drawLine(QPointF(w * 0.46, h * 0.22), QPointF(w * 0.70, h * 0.78));
        p.drawLine(QPointF(w * 0.32, h * 0.58), QPointF(w * 0.60, h * 0.58));
    } else if (key == "game") {
        p.drawRoundedRect(QRectF(w * 0.12, h * 0.30, w * 0.76, h * 0.42), 5, 5);
        p.drawLine(QPointF(w * 0.26, h * 0.51), QPointF(w * 0.42, h * 0.51));
        p.drawLine(QPointF(w * 0.34, h * 0.43), QPointF(w * 0.34, h * 0.59));
        p.drawPoint(QPointF(w * 0.66, h * 0.46));
        p.drawPoint(QPointF(w * 0.74, h * 0.56));
    } else if (key == "location") {
        p.drawEllipse(QRectF(w * 0.30, h * 0.16, w * 0.40, h * 0.40));
        p.drawLine(QPointF(w * 0.34, h * 0.48), QPointF(w * 0.50, h * 0.84));
        p.drawLine(QPointF(w * 0.66, h * 0.48), QPointF(w * 0.50, h * 0.84));
    } else {
        p.drawEllipse(QRectF(w * 0.26, h * 0.26, w * 0.48, h * 0.48));
        p.drawEllipse(QRectF(w * 0.40, h * 0.40, w * 0.20, h * 0.20));
    }
    return QIcon(pm);
}

} // namespace WinIcons
