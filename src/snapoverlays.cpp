#include "snapoverlays.h"
#include "acrylic.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPropertyAnimation>
#include <QTimer>

// ============================================================================
// 1. SnapPreviewOverlay (Translucent Fluent glass zone preview)
// ============================================================================
SnapPreviewOverlay::SnapPreviewOverlay(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    hide();
}

void SnapPreviewOverlay::showAt(const QRect &targetRect)
{
    const QRect inset = targetRect.adjusted(6, 6, -6, -6);
    if (!isVisible()) {
        setGeometry(inset);
        show();
        raise();
    } else if (geometry() != inset) {
        auto *anim = new QPropertyAnimation(this, "geometry", this);
        anim->setDuration(110);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->setStartValue(geometry());
        anim->setEndValue(inset);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
        raise();
    }
}

void SnapPreviewOverlay::hidePreview()
{
    hide();
}

void SnapPreviewOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    p.setBrush(QColor(0, 120, 212, 58));
    p.setPen(QPen(QColor(96, 205, 255, 210), 2));
    p.drawRoundedRect(r, 10, 10);
}

// ============================================================================
// 2. SnapBarOverlay (Windows 11 Top-of-Screen 5-Layout Snap Bar)
// ============================================================================
SnapBarOverlay::SnapBarOverlay(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setMouseTracking(true);
    setFixedSize(560, 88);
    rebuildTiles();
    hide();
}

void SnapBarOverlay::setDarkTheme(bool dark)
{
    m_dark = dark;
    update();
}

void SnapBarOverlay::rebuildTiles()
{
    m_tiles.clear();
    // 5 layout templates side-by-side inside 560x88
    constexpr int padX = 16;
    constexpr int padY = 14;
    constexpr int tplW = 94;
    constexpr int tplH = 60;
    constexpr int tplGap = 14;
    constexpr int g = 4;

    auto x0 = [&](int idx) { return padX + idx * (tplW + tplGap); };

    // Template 0: 50 / 50
    {
        const int x = x0(0), w = (tplW - g) / 2;
        m_tiles.append({QRect(x, padY, w, tplH), WinWindow::SnapLeft});
        m_tiles.append({QRect(x + w + g, padY, tplW - w - g, tplH), WinWindow::SnapRight});
    }
    // Template 1: 66 / 33
    {
        const int x = x0(1), w1 = (tplW - g) * 2 / 3;
        m_tiles.append({QRect(x, padY, w1, tplH), WinWindow::SnapLeftTwoThirds});
        m_tiles.append({QRect(x + w1 + g, padY, tplW - w1 - g, tplH), WinWindow::SnapRightOneThird});
    }
    // Template 2: 33 / 33 / 33
    {
        const int x = x0(2), w = (tplW - 2 * g) / 3;
        m_tiles.append({QRect(x, padY, w, tplH), WinWindow::SnapLeftThird});
        m_tiles.append({QRect(x + w + g, padY, w, tplH), WinWindow::SnapCenterThird});
        m_tiles.append({QRect(x + 2 * (w + g), padY, tplW - 2 * (w + g), tplH), WinWindow::SnapRightThird});
    }
    // Template 3: 50 left + 2 stacked right
    {
        const int x = x0(3), w = (tplW - g) / 2, h = (tplH - g) / 2;
        m_tiles.append({QRect(x, padY, w, tplH), WinWindow::SnapLeft});
        m_tiles.append({QRect(x + w + g, padY, tplW - w - g, h), WinWindow::SnapTopRight});
        m_tiles.append({QRect(x + w + g, padY + h + g, tplW - w - g, tplH - h - g), WinWindow::SnapBottomRight});
    }
    // Template 4: 4 Quadrants
    {
        const int x = x0(4), w = (tplW - g) / 2, h = (tplH - g) / 2;
        m_tiles.append({QRect(x, padY, w, h), WinWindow::SnapTopLeft});
        m_tiles.append({QRect(x + w + g, padY, tplW - w - g, h), WinWindow::SnapTopRight});
        m_tiles.append({QRect(x, padY + h + g, w, tplH - h - g), WinWindow::SnapBottomLeft});
        m_tiles.append({QRect(x + w + g, padY + h + g, tplW - w - g, tplH - h - g), WinWindow::SnapBottomRight});
    }
}

void SnapBarOverlay::showAnimated(int desktopWidth)
{
    if (m_visibleState)
        return;
    m_visibleState = true;
    const int targetX = (desktopWidth - width()) / 2;
    const QPoint startPos(targetX, -height());
    const QPoint endPos(targetX, 10);
    move(startPos);
    show();
    raise();

    auto *anim = new QPropertyAnimation(this, "pos", this);
    anim->setDuration(165);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    anim->setStartValue(startPos);
    anim->setEndValue(endPos);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void SnapBarOverlay::hideAnimated()
{
    if (!m_visibleState)
        return;
    m_visibleState = false;
    m_hoveredZone = WinWindow::SnapNone;
    hide();
}

WinWindow::SnapZone SnapBarOverlay::hitTest(const QPoint &desktopPos)
{
    WinWindow::SnapZone found = WinWindow::SnapNone;
    if (isVisible()) {
        const QPoint local = mapFromParent(desktopPos);
        for (const auto &t : m_tiles) {
            if (t.rect.contains(local)) {
                found = t.zone;
                break;
            }
        }
    }
    if (found != m_hoveredZone) {
        m_hoveredZone = found;
        update();
    }
    return m_hoveredZone;
}

void SnapBarOverlay::showInteractive(int desktopWidth)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, false);
    showAnimated(desktopWidth);
    raise();
}

void SnapBarOverlay::mouseMoveEvent(QMouseEvent *e)
{
    hitTest(mapToParent(e->pos()));
}

void SnapBarOverlay::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        const WinWindow::SnapZone z = hitTest(mapToParent(e->pos()));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        hideAnimated();
        if (z != WinWindow::SnapNone)
            emit zoneClicked(z);
    }
}

void SnapBarOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Acrylic::paintSurface(p, this, rect(), 12, m_dark, false);
    p.setRenderHint(QPainter::Antialiasing);

    const QColor tileFill = m_dark ? QColor(255, 255, 255, 28) : QColor(0, 0, 0, 22);
    const QColor tileBorder = m_dark ? QColor(255, 255, 255, 55) : QColor(0, 0, 0, 48);

    for (const auto &t : m_tiles) {
        const bool active = (m_hoveredZone != WinWindow::SnapNone && t.zone == m_hoveredZone);
        p.setBrush(active ? QColor("#0067c0") : tileFill);
        p.setPen(QPen(active ? QColor("#60cdff") : tileBorder, 1));
        p.drawRoundedRect(t.rect, 4, 4);
    }
}

// ============================================================================
// 3. SnapAssistOverlay (Windows 11 Snap Assist Thumbnail Picker)
// ============================================================================
SnapAssistOverlay::SnapAssistOverlay(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    hide();
}

void SnapAssistOverlay::setDarkTheme(bool dark)
{
    m_dark = dark;
    update();
}

void SnapAssistOverlay::present(const QRect &zoneRect, WinWindow::SnapZone targetZone,
                                const QList<SnapAssistCandidate> &candidates)
{
    m_targetZone = targetZone;
    setGeometry(zoneRect.adjusted(10, 10, -10, -10));

    // Clear previous children/layout
    if (layout()) {
        QLayoutItem *item;
        while ((item = layout()->takeAt(0)) != nullptr) {
            if (item->widget()) item->widget()->deleteLater();
            delete item;
        }
        delete layout();
    }

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(20, 18, 20, 20);
    vl->setSpacing(14);

    auto *hdrRow = new QHBoxLayout();
    auto *hdr = new QLabel("<b>Kies een venster om hier vast te maken</b>", this);
    hdr->setStyleSheet(QString("font-size: 13px; color: %1; background: transparent;")
        .arg(m_dark ? "#f3f3f3" : "#1a1a1a"));
    auto *closeBtn = new QPushButton("\u2715", this);
    closeBtn->setFixedSize(28, 28);
    closeBtn->setFocusPolicy(Qt::NoFocus);
    closeBtn->setStyleSheet(QString(
        "QPushButton { background: transparent; color: %1; border: none; border-radius: 6px; }"
        "QPushButton:hover { background: rgba(128,128,128,40); }")
        .arg(m_dark ? "#f3f3f3" : "#1a1a1a"));
    connect(closeBtn, &QPushButton::clicked, this, [this] {
        hide();
        emit dismissed();
    });
    hdrRow->addWidget(hdr);
    hdrRow->addStretch();
    hdrRow->addWidget(closeBtn);
    vl->addLayout(hdrRow);

    auto *grid = new QGridLayout();
    grid->setSpacing(14);
    const int cols = qMax(1, qMin(2, int(candidates.size())));
    for (int i = 0; i < candidates.size() && i < 6; ++i) {
        const auto &c = candidates[i];
        auto *card = new QPushButton(this);
        card->setFocusPolicy(Qt::NoFocus);
        card->setCursor(Qt::PointingHandCursor);
        card->setMinimumSize(200, 148);
        card->setStyleSheet(QString(
            "QPushButton { background: %1; border: 1px solid %2; border-radius: 10px; }"
            "QPushButton:hover { border: 2px solid #0067c0; }")
            .arg(m_dark ? "rgba(44,44,48,220)" : "rgba(255,255,255,235)",
                 m_dark ? "rgba(255,255,255,26)" : "rgba(0,0,0,24)"));

        auto *cl = new QVBoxLayout(card);
        cl->setContentsMargins(10, 8, 10, 10);
        cl->setSpacing(6);
        auto *tl = new QLabel(c.title, card);
        tl->setStyleSheet(QString("font-size: 12px; font-weight: bold; color: %1; background: transparent;")
            .arg(m_dark ? "#ffffff" : "#1a1a1a"));
        tl->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto *thumb = new QLabel(card);
        thumb->setAlignment(Qt::AlignCenter);
        thumb->setStyleSheet("background: transparent;");
        thumb->setAttribute(Qt::WA_TransparentForMouseEvents);
        if (!c.thumbnail.isNull())
            thumb->setPixmap(c.thumbnail.scaled(190, 106, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        cl->addWidget(tl);
        cl->addWidget(thumb, 1);

        const int winId = c.winId;
        const unsigned long extXid = c.externalXid;
        connect(card, &QPushButton::clicked, this, [this, winId, extXid] {
            hide();
            if (extXid != 0)
                emit externalCandidateChosen(extXid, m_targetZone);
            else
                emit candidateChosen(winId, m_targetZone);
        });
        grid->addWidget(card, i / cols, i % cols);
    }
    vl->addLayout(grid);
    vl->addStretch();

    show();
    raise();
    setFocus();
}

void SnapAssistOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Acrylic::paintSurface(p, this, rect(), 12, m_dark, false);
}

void SnapAssistOverlay::mousePressEvent(QMouseEvent *e)
{
    QWidget::mousePressEvent(e);
    if (!e->isAccepted()) {
        hide();
        emit dismissed();
    }
}

void SnapAssistOverlay::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) {
        hide();
        emit dismissed();
        return;
    }
    QWidget::keyPressEvent(e);
}

// ============================================================================
// 4. DesktopSwitchHud (Virtual Desktop Horizontal Slide Indicator)
// ============================================================================
DesktopSwitchHud::DesktopSwitchHud(QWidget *parent)
    : QWidget(parent)
    , m_hideTimer(new QTimer(this))
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFixedSize(210, 56);
    m_hideTimer->setSingleShot(true);
    m_hideTimer->setInterval(1100);
    connect(m_hideTimer, &QTimer::timeout, this, &QWidget::hide);
    hide();
}

void DesktopSwitchHud::setDarkTheme(bool dark)
{
    m_dark = dark;
    update();
}

void DesktopSwitchHud::showDesktopIndex(int current, int total, const QSize &desktopSize)
{
    m_current = current;
    m_total = qMax(1, total);
    move((desktopSize.width() - width()) / 2, desktopSize.height() - 122);
    update();
    show();
    raise();
    m_hideTimer->start();
}

void DesktopSwitchHud::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Acrylic::paintSurface(p, this, rect(), 14, m_dark, false);
    p.setRenderHint(QPainter::Antialiasing);

    p.setPen(m_dark ? QColor("#ffffff") : QColor("#18181b"));
    QFont f = font();
    f.setPointSize(10);
    f.setBold(true);
    p.setFont(f);
    p.drawText(QRect(0, 8, width(), 22), Qt::AlignCenter,
               QString("Bureaublad %1").arg(m_current + 1));

    // Indicator dots
    const int dotW = 8;
    const int gap = 8;
    const int totalW = m_total * dotW + (m_total - 1) * gap;
    int x = (width() - totalW) / 2;
    for (int i = 0; i < m_total; ++i) {
        p.setPen(Qt::NoPen);
        p.setBrush(i == m_current ? QColor("#0067c0")
                                  : (m_dark ? QColor(255, 255, 255, 70) : QColor(0, 0, 0, 55)));
        p.drawEllipse(x, 36, dotW, dotW);
        x += dotW + gap;
    }
}

// ============================================================================
// 5. ExternalSnapFlyout (Maximize-Button Hover Snap Layouts for Firefox/Steam/VS Code/Electron)
// ============================================================================
ExternalSnapFlyout::ExternalSnapFlyout(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setMouseTracking(true);
    setFixedSize(264, 152);
    rebuildTiles();
    hide();
}

void ExternalSnapFlyout::setDarkTheme(bool dark)
{
    m_dark = dark;
    update();
}

QRect ExternalSnapFlyout::maximizeButtonHitRect(const QRect &windowGeom)
{
    if (!windowGeom.isValid() || windowGeom.width() < 200 || windowGeom.height() < 120)
        return QRect();
    // Standard top-right Maximize button region (just left of the 46px Close button)
    return QRect(windowGeom.right() - 96, windowGeom.top(), 50, 40);
}

void ExternalSnapFlyout::rebuildTiles()
{
    m_tiles.clear();
    constexpr int padX = 14, padY = 14;
    constexpr int tplW = 112, tplH = 56;
    constexpr int gapX = 12, gapY = 12, g = 4;

    // Row 0, Col 0: 50 / 50
    {
        const int x = padX, y = padY, w = (tplW - g) / 2;
        m_tiles << Tile{QRect(x, y, w, tplH), WinWindow::SnapLeft}
                << Tile{QRect(x + w + g, y, tplW - w - g, tplH), WinWindow::SnapRight};
    }
    // Row 0, Col 1: 66 / 33
    {
        const int x = padX + tplW + gapX, y = padY, w1 = (tplW - g) * 2 / 3;
        m_tiles << Tile{QRect(x, y, w1, tplH), WinWindow::SnapLeftTwoThirds}
                << Tile{QRect(x + w1 + g, y, tplW - w1 - g, tplH), WinWindow::SnapRightOneThird};
    }
    // Row 1, Col 0: 33 / 33 / 33
    {
        const int x = padX, y = padY + tplH + gapY, w = (tplW - 2 * g) / 3;
        m_tiles << Tile{QRect(x, y, w, tplH), WinWindow::SnapLeftThird}
                << Tile{QRect(x + w + g, y, w, tplH), WinWindow::SnapCenterThird}
                << Tile{QRect(x + 2 * (w + g), y, tplW - 2 * (w + g), tplH), WinWindow::SnapRightThird};
    }
    // Row 1, Col 1: 4 Quadrants
    {
        const int x = padX + tplW + gapX, y = padY + tplH + gapY;
        const int w = (tplW - g) / 2, h = (tplH - g) / 2;
        m_tiles << Tile{QRect(x, y, w, h), WinWindow::SnapTopLeft}
                << Tile{QRect(x + w + g, y, tplW - w - g, h), WinWindow::SnapTopRight}
                << Tile{QRect(x, y + h + g, w, tplH - h - g), WinWindow::SnapBottomLeft}
                << Tile{QRect(x + w + g, y + h + g, tplW - w - g, tplH - h - g), WinWindow::SnapBottomRight};
    }
}

void ExternalSnapFlyout::showForWindow(unsigned long targetXid, const QRect &windowGeom)
{
    m_targetXid = targetXid;
    m_hovered = WinWindow::SnapNone;
    const QRect hit = maximizeButtonHitRect(windowGeom);
    const int fx = qMax(8, hit.right() - width() + 24);
    const int fy = hit.bottom() + 4;
    move(fx, fy);
    Acrylic::enableCompositorBlur(this, 10);
    show();
    raise();
    update();
}

void ExternalSnapFlyout::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Acrylic::paintSurface(p, this, rect(), 10, m_dark, false);
    p.setRenderHint(QPainter::Antialiasing);

    const QColor fill = m_dark ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 20);
    const QColor border = m_dark ? QColor(255, 255, 255, 52) : QColor(0, 0, 0, 46);
    for (const auto &t : m_tiles) {
        const bool active = (m_hovered != WinWindow::SnapNone && t.zone == m_hovered);
        p.setBrush(active ? QColor("#0067c0") : fill);
        p.setPen(QPen(active ? QColor("#60cdff") : border, 1));
        p.drawRoundedRect(t.rect, 4, 4);
    }
}

void ExternalSnapFlyout::mouseMoveEvent(QMouseEvent *e)
{
    WinWindow::SnapZone found = WinWindow::SnapNone;
    for (const auto &t : m_tiles) {
        if (t.rect.contains(e->pos())) { found = t.zone; break; }
    }
    if (found != m_hovered) {
        m_hovered = found;
        update();
    }
}

void ExternalSnapFlyout::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_hovered != WinWindow::SnapNone && m_targetXid != 0) {
        const unsigned long xid = m_targetXid;
        const WinWindow::SnapZone z = m_hovered;
        hide();
        emit zoneSelected(xid, z);
    }
}

void ExternalSnapFlyout::leaveEvent(QEvent *)
{
    m_hovered = WinWindow::SnapNone;
    hide();
}

// ============================================================================
// 6. SnapDividerHandle (Draggable Shared Vertical Edge for Snap Groups)
// ============================================================================
SnapDividerHandle::SnapDividerHandle(QWidget *parent)
    : QWidget(parent)
{
    setCursor(Qt::SizeHorCursor);
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover, true);
    hide();
}

void SnapDividerHandle::setDarkTheme(bool dark)
{
    m_dark = dark;
    update();
}

QPair<QRect, QRect> SnapDividerHandle::computeSplitRects(const QRect &workArea, double ratio)
{
    const double r = qBound(0.25, ratio, 0.75);
    const int leftW = qRound(workArea.width() * r);
    const QRect leftRect(workArea.x(), workArea.y(), leftW, workArea.height());
    const QRect rightRect(workArea.x() + leftW, workArea.y(), workArea.width() - leftW, workArea.height());
    return {leftRect, rightRect};
}

void SnapDividerHandle::attachToSplit(const QRect &workArea, double initialRatio)
{
    m_workArea = workArea;
    m_ratio = qBound(0.25, initialRatio, 0.75);
    repositionHandle();
    show();
    raise();
}

void SnapDividerHandle::detach()
{
    m_dragging = false;
    m_hovered = false;
    hide();
}

void SnapDividerHandle::repositionHandle()
{
    if (!m_workArea.isValid()) return;
    const int splitX = m_workArea.x() + qRound(m_workArea.width() * m_ratio);
    setGeometry(splitX - 4, m_workArea.y(), 8, m_workArea.height());
}

void SnapDividerHandle::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_hovered || m_dragging) {
        p.fillRect(rect(), m_dark ? QColor(20, 20, 24, 210) : QColor(235, 238, 244, 210));
        p.setPen(Qt::NoPen);
        p.setBrush(m_dragging ? QColor("#0067c0") : (m_dark ? QColor("#a1a1aa") : QColor("#52525b")));
        p.drawRoundedRect(QRectF(2, height() / 2.0 - 24.0, 4, 48.0), 2, 2);
    } else {
        p.fillRect(QRect(3, 0, 2, height()), m_dark ? QColor(255, 255, 255, 36) : QColor(0, 0, 0, 32));
    }
}

void SnapDividerHandle::enterEvent(QEnterEvent *)
{
    m_hovered = true;
    update();
}

void SnapDividerHandle::leaveEvent(QEvent *)
{
    if (!m_dragging) {
        m_hovered = false;
        update();
    }
}

void SnapDividerHandle::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_dragging = true;
        update();
        e->accept();
    }
}

void SnapDividerHandle::mouseMoveEvent(QMouseEvent *e)
{
    if (m_dragging && m_workArea.width() > 0) {
        const QPoint parentPos = mapToParent(e->pos());
        const double nextRatio = qBound(0.25, double(parentPos.x() - m_workArea.x()) / double(m_workArea.width()), 0.75);
        if (qAbs(nextRatio - m_ratio) > 0.002) {
            m_ratio = nextRatio;
            repositionHandle();
            emit splitRatioChanged(m_ratio);
        }
        e->accept();
    }
}

void SnapDividerHandle::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_dragging = false;
        m_hovered = rect().contains(e->pos());
        update();
        e->accept();
    }
}
