#include "snapoverlays.h"
#include "uitranslate.h"
#include "acrylic.h"
#include "popups.h"
#include "taskview.h"
#include "theme.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QKeyEvent>
#include <QPropertyAnimation>
#include <QGraphicsOpacityEffect>
#include <QTimer>
#include <functional>

namespace {
// Is the shell in dark mode? (the application palette follows ArentoTheme::buildPalette)
bool paletteIsDark(const QWidget *w)
{
    return w->palette().color(QPalette::Window).lightness() < 128;
}

QColor accentFor(bool dark)
{
    return ArentoTheme::tokens(dark).accent;
}

// Animates the widget's "reveal" property (0 = hidden, 1 = shown) with the Windows 11 overlay
// motion; instant when animations are off. `done` runs when the motion completes.
QPropertyAnimation *animateReveal(QWidget *w, qreal from, qreal to, const std::function<void()> &done = {})
{
    const int ms = overlayAnimationMs();
    if (ms <= 0) {
        w->setProperty("reveal", to);
        if (done) done();
        return nullptr;
    }
    w->setProperty("reveal", from);
    auto *anim = new QPropertyAnimation(w, "reveal", w);
    anim->setDuration(ms);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    anim->setStartValue(from);
    anim->setEndValue(to);
    if (done)
        QObject::connect(anim, &QPropertyAnimation::finished, w, done);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
    return anim;
}

// Fade + scale (96 % -> 100 %) around the centre of rect, driven by reveal.
void applyReveal(QPainter &p, const QRect &rect, qreal reveal)
{
    const qreal r = qBound<qreal>(0.0, reveal, 1.0);
    p.setOpacity(r);
    const qreal s = 0.96 + 0.04 * r;
    const QPointF c = QRectF(rect).center();
    p.translate(c);
    p.scale(s, s);
    p.translate(-c);
}

// Windows 11 snap layout tiles: neutral zones, the hovered zone of the hovered layout in accent.
void paintSnapLayouts(QPainter &p, const QList<QRect> &groups, const QList<SnapLayoutTile> &tiles,
                      int hoveredGroup, WinWindow::SnapZone hovered, bool dark)
{
    const QColor zoneFill = dark ? QColor(255, 255, 255, 30) : QColor(255, 255, 255, 200);
    const QColor zoneStroke = dark ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 40);
    const QColor accent = accentFor(dark);
    if (hoveredGroup >= 0 && hoveredGroup < groups.size()) {
        p.setPen(Qt::NoPen);
        p.setBrush(dark ? QColor(255, 255, 255, 12) : QColor(0, 0, 0, 8));
        p.drawRoundedRect(QRectF(groups.at(hoveredGroup)).adjusted(-4, -4, 4, 4), 6, 6);
    }
    for (const auto &t : tiles) {
        const bool active = t.group == hoveredGroup && t.zone == hovered && hovered != WinWindow::SnapNone;
        p.setBrush(active ? accent : zoneFill);
        p.setPen(QPen(active ? accent : zoneStroke, 1));
        p.drawRoundedRect(QRectF(t.rect).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
    }
}
} // namespace

// ============================================================================
// 0. Snap layout templates (shared by the snap bar and the maximise-button flyout)
// ============================================================================
const QList<QList<SnapLayoutZone>> &snapLayoutTemplates()
{
    static const QList<QList<SnapLayoutZone>> templates = [] {
        constexpr qreal third = 1.0 / 3.0;
        QList<QList<SnapLayoutZone>> t;
        // 50 / 50
        t << QList<SnapLayoutZone>{{QRectF(0, 0, 0.5, 1), WinWindow::SnapLeft},
                                   {QRectF(0.5, 0, 0.5, 1), WinWindow::SnapRight}};
        // 66 / 33
        t << QList<SnapLayoutZone>{{QRectF(0, 0, 2 * third, 1), WinWindow::SnapLeftTwoThirds},
                                   {QRectF(2 * third, 0, third, 1), WinWindow::SnapRightOneThird}};
        // 33 / 33 / 33
        t << QList<SnapLayoutZone>{{QRectF(0, 0, third, 1), WinWindow::SnapLeftThird},
                                   {QRectF(third, 0, third, 1), WinWindow::SnapCenterThird},
                                   {QRectF(2 * third, 0, third, 1), WinWindow::SnapRightThird}};
        // 50 + 25 / 25
        t << QList<SnapLayoutZone>{{QRectF(0, 0, 0.5, 1), WinWindow::SnapLeft},
                                   {QRectF(0.5, 0, 0.5, 0.5), WinWindow::SnapTopRight},
                                   {QRectF(0.5, 0.5, 0.5, 0.5), WinWindow::SnapBottomRight}};
        // Four quadrants
        t << QList<SnapLayoutZone>{{QRectF(0, 0, 0.5, 0.5), WinWindow::SnapTopLeft},
                                   {QRectF(0.5, 0, 0.5, 0.5), WinWindow::SnapTopRight},
                                   {QRectF(0, 0.5, 0.5, 0.5), WinWindow::SnapBottomLeft},
                                   {QRectF(0.5, 0.5, 0.5, 0.5), WinWindow::SnapBottomRight}};
        // 25 / 25 + 50
        t << QList<SnapLayoutZone>{{QRectF(0, 0, 0.5, 0.5), WinWindow::SnapTopLeft},
                                   {QRectF(0, 0.5, 0.5, 0.5), WinWindow::SnapBottomLeft},
                                   {QRectF(0.5, 0, 0.5, 1), WinWindow::SnapRight}};
        return t;
    }();
    return templates;
}

QList<SnapLayoutTile> layoutSnapZones(const QList<QRect> &groupRects, int gap)
{
    QList<SnapLayoutTile> out;
    const auto &templates = snapLayoutTemplates();
    const qreal half = gap / 2.0;
    for (int g = 0; g < groupRects.size() && g < templates.size(); ++g) {
        const QRectF box(groupRects.at(g));
        for (const auto &z : templates.at(g)) {
            const qreal l = box.left() + z.frac.left() * box.width() + (z.frac.left() > 0.001 ? half : 0.0);
            const qreal r = box.left() + z.frac.right() * box.width() - (z.frac.right() < 0.999 ? half : 0.0);
            const qreal t = box.top() + z.frac.top() * box.height() + (z.frac.top() > 0.001 ? half : 0.0);
            const qreal b = box.top() + z.frac.bottom() * box.height() - (z.frac.bottom() < 0.999 ? half : 0.0);
            const QRect rect(QPoint(qRound(l), qRound(t)), QPoint(qRound(r) - 1, qRound(b) - 1));
            out.append(SnapLayoutTile{rect, z.zone, g});
        }
    }
    return out;
}

// ============================================================================
// 1. SnapPreviewOverlay (accent-tinted acrylic snap preview)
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
    if (m_revealAnim) {
        m_revealAnim->stop(); // cancels a running fade-out (or fade-in) without hiding
        m_reveal = 1.0;
    }
    if (!isVisible()) {
        setGeometry(inset);
        show();
        raise();
        m_revealAnim = animateReveal(this, 0.0, 1.0);
    } else if (geometry() != inset) {
        if (auto *prev = findChild<QPropertyAnimation *>(QStringLiteral("snapGeomAnim"))) {
            prev->stop();
            prev->deleteLater();
        }
        auto *anim = new QPropertyAnimation(this, "geometry", this);
        anim->setObjectName(QStringLiteral("snapGeomAnim"));
        anim->setDuration(overlayAnimationMs() > 0 ? 150 : 0);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->setStartValue(geometry());
        anim->setEndValue(inset);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
        raise();
    }
    update();
}

void SnapPreviewOverlay::hidePreview()
{
    if (!isVisible())
        return;
    if (m_revealAnim)
        m_revealAnim->stop();
    m_revealAnim = animateReveal(this, m_reveal, 0.0, [this] { hide(); m_reveal = 1.0; });
}

void SnapPreviewOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    applyReveal(p, rect(), m_reveal);
    const bool dark = paletteIsDark(this);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    QPainterPath path;
    path.addRoundedRect(r, 8, 8);
    p.save();
    p.setClipPath(path);
    Acrylic::paintSurface(p, this, rect(), 8, dark, false);
    QColor tint = accentFor(dark);
    tint.setAlpha(dark ? 70 : 60);
    p.fillRect(rect(), tint);
    p.restore();
    QColor border = accentFor(dark);
    border.setAlpha(200);
    p.setPen(QPen(border, 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

// ============================================================================
// 2. SnapBarOverlay (Windows 11 top-of-screen snap bar, six layouts)
// ============================================================================
namespace {
constexpr int kBarPad = 12;
constexpr int kBarTplW = 80;
constexpr int kBarTplH = 50;
constexpr int kBarGap = 10;
constexpr int kBarLayouts = 6;
} // namespace

SnapBarOverlay::SnapBarOverlay(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setMouseTracking(true);
    setAccessibleName(QStringLiteral("Indelingen vastmaken"));
    setFocusPolicy(Qt::StrongFocus);
    setFixedSize(2 * kBarPad + kBarLayouts * kBarTplW + (kBarLayouts - 1) * kBarGap, 2 * kBarPad + kBarTplH);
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
    m_groups.clear();
    for (int i = 0; i < kBarLayouts; ++i)
        m_groups << QRect(kBarPad + i * (kBarTplW + kBarGap), kBarPad, kBarTplW, kBarTplH);
    m_tiles = layoutSnapZones(m_groups, 3);
}

void SnapBarOverlay::showAnimated(int desktopWidth)
{
    if (m_visibleState)
        return;
    m_visibleState = true;
    if (m_revealAnim)
        m_revealAnim->stop();
    const QPoint origin = PopupHost::desktopOrigin(this);
    const int targetX = origin.x() + (desktopWidth - width()) / 2;
    const QPoint endPos(targetX, origin.y() + 10);
    if (isVisible()) {
        // A fade-out was running: fade back in from where it is, no second slide
        move(endPos);
        PopupHost::syncPlacement(this);
        raise();
        m_revealAnim = animateReveal(this, m_reveal, 1.0);
        return;
    }
    const bool animate = overlayAnimationMs() > 0;
    const QPoint startPos = animate ? QPoint(targetX, origin.y() - height() / 2) : endPos;
    move(startPos);
    show();
    raise();

    if (animate) {
        auto *anim = new QPropertyAnimation(this, "pos", this);
        anim->setDuration(overlayAnimationMs());
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->setStartValue(startPos);
        anim->setEndValue(endPos);
        connect(anim, &QVariantAnimation::valueChanged, this, [this] { PopupHost::syncPlacement(this); });
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    }
    m_revealAnim = animateReveal(this, 0.0, 1.0);
}

void SnapBarOverlay::hideAnimated()
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    if (!m_visibleState)
        return;
    m_visibleState = false;
    m_hoveredZone = WinWindow::SnapNone;
    m_hoveredGroup = -1;
    if (m_revealAnim)
        m_revealAnim->stop();
    m_revealAnim = animateReveal(this, m_reveal, 0.0, [this] {
        if (!m_visibleState)
            hide();
    });
}

WinWindow::SnapZone SnapBarOverlay::hitTest(const QPoint &desktopPos)
{
    WinWindow::SnapZone found = WinWindow::SnapNone;
    int group = -1;
    if (isVisible() && m_visibleState) {
        // As a floating top-level, "parent" coordinates are global ones
        const QPoint local = mapFromParent(desktopPos + PopupHost::desktopOrigin(this));
        for (const auto &t : m_tiles) {
            if (t.rect.adjusted(-2, -2, 2, 2).contains(local)) {
                found = t.zone;
                group = t.group;
                break;
            }
        }
    }
    if (found != m_hoveredZone || group != m_hoveredGroup) {
        m_hoveredZone = found;
        m_hoveredGroup = group;
        update();
    }
    return m_hoveredZone;
}

void SnapBarOverlay::showInteractive(int desktopWidth)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, false);
    m_numbers = true;
    m_pickedGroup = -1;
    showAnimated(desktopWidth);
    raise();
    activateWindow();
    setFocus();
    // The desktop hands the focus to its icons when it becomes active: take it back after that
    QTimer::singleShot(80, this, [this] {
        if (isVisible())
            setFocus();
    });
}

void SnapBarOverlay::hideEvent(QHideEvent *e)
{
    // Also when it closed by itself (Esc, a click elsewhere)
    m_visibleState = false;
    m_pickedGroup = -1;
    QWidget::hideEvent(e);
}

void SnapBarOverlay::keyPressEvent(QKeyEvent *e)
{
    int digit = e->key() - Qt::Key_1;
    // On AZERTY the digit row only gives digits with Shift: look at the key itself (X11 codes 10-18)
    if ((digit < 0 || digit > 8) && e->nativeScanCode() >= 10 && e->nativeScanCode() <= 18)
        digit = int(e->nativeScanCode()) - 10;
    if (e->key() == Qt::Key_Escape) {
        hideAnimated();
    } else if (digit < 0 || digit > 8) {
        QWidget::keyPressEvent(e);
    } else if (m_pickedGroup < 0) {
        if (digit < m_groups.size()) {
            m_pickedGroup = m_hoveredGroup = digit;
            update();
        }
    } else {
        int nr = 0;
        for (const SnapLayoutTile &t : std::as_const(m_tiles)) {
            if (t.group != m_pickedGroup || nr++ != digit)
                continue;
            const WinWindow::SnapZone zone = t.zone;
            hideAnimated();
            emit zoneClicked(zone);
            return;
        }
    }
}

void SnapBarOverlay::mouseMoveEvent(QMouseEvent *e)
{
    hitTest(mapToParent(e->pos()) - PopupHost::desktopOrigin(this));
}

void SnapBarOverlay::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        const WinWindow::SnapZone z = hitTest(mapToParent(e->pos()) - PopupHost::desktopOrigin(this));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        hideAnimated();
        if (z != WinWindow::SnapNone)
            emit zoneClicked(z);
    }
}

void SnapBarOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    applyReveal(p, rect(), m_reveal);
    Acrylic::paintSurface(p, this, rect(), 8, m_dark, false);
    p.setRenderHint(QPainter::Antialiasing);
    paintSnapLayouts(p, m_groups, m_tiles, m_hoveredGroup, m_hoveredZone, m_dark);
    if (!m_numbers)
        return;
    QFont f = font();
    f.setPixelSize(12);
    f.setBold(true);
    p.setFont(f);
    auto badge = [&](const QRect &at, int number) {
        QRectF box(0, 0, 18, 18);
        box.moveCenter(QRectF(at).center());
        p.setPen(Qt::NoPen);
        p.setBrush(m_dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(Qt::white));
        p.drawRoundedRect(box, 4, 4);
        p.setPen(m_dark ? QColor(Qt::white) : QColor(0x1a, 0x1a, 0x1a));
        p.drawText(box, Qt::AlignCenter, QString::number(number));
    };
    if (m_pickedGroup < 0) {
        for (int i = 0; i < m_groups.size(); ++i)
            badge(m_groups.at(i), i + 1);
        return;
    }
    int nr = 0;
    for (const SnapLayoutTile &t : std::as_const(m_tiles)) {
        if (t.group == m_pickedGroup)
            badge(t.rect, ++nr);
    }
}

// ============================================================================
// 3. SnapAssistOverlay (Windows 11 Snap Assist: the other windows as thumbnails)
// ============================================================================
SnapAssistOverlay::SnapAssistOverlay(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(QStringLiteral("Snap Assist"));
    hide();
}

void SnapAssistOverlay::setDarkTheme(bool dark)
{
    m_dark = dark;
    update();
}

int SnapAssistOverlay::cardCount() const
{
    return int(m_cards.size());
}

void SnapAssistOverlay::choose(int index)
{
    if (index < 0 || index >= m_candidates.size())
        return;
    const SnapAssistCandidate c = m_candidates.at(index);
    hide();
    if (c.externalXid != 0)
        emit externalCandidateChosen(c.externalXid, m_targetZone);
    else
        emit candidateChosen(c.winId, m_targetZone);
}

void SnapAssistOverlay::moveSelection(int delta)
{
    if (m_cards.isEmpty())
        return;
    const int n = m_cards.size();
    m_sel = ((m_sel + delta) % n + n) % n;
    for (int i = 0; i < n; ++i) {
        if (auto *card = qobject_cast<WindowThumbCard *>(m_cards.at(i)))
            card->setSelected(i == m_sel);
    }
    // A card selected with the arrow keys may lie outside the visible part of the zone
    if (m_scroll)
        m_scroll->ensureWidgetVisible(m_cards.at(m_sel), 0, 12);
}

void SnapAssistOverlay::present(const QRect &zoneRect, WinWindow::SnapZone targetZone,
                                const QList<SnapAssistCandidate> &candidates)
{
    m_targetZone = targetZone;
    setGeometry(zoneRect.adjusted(8, 8, -8, -8).translated(PopupHost::desktopOrigin(this)));
    PopupHost::syncPlacement(this);

    // Old cards may be the sender of the click that led here: delete them later
    for (QWidget *child : findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
        child->hide();
        child->deleteLater();
    }
    m_cards.clear();
    m_scroll = nullptr;
    m_candidates = candidates.mid(0, 12);
    m_sel = 0;

    // New children of an overlay that is already visible need an explicit show()
    auto *closeBtn = new QPushButton(QStringLiteral("\u2715"), this);
    closeBtn->setObjectName(QStringLiteral("snapAssistClose"));
    closeBtn->setAccessibleName(QStringLiteral("Sluiten"));
    closeBtn->setFixedSize(32, 32);
    closeBtn->setFocusPolicy(Qt::NoFocus);
    closeBtn->setStyleSheet(QString(
        "QPushButton { background: transparent; color: %1; border: none; border-radius: 4px; font-size: 11px; }"
        "QPushButton:hover { background: %2; }")
        .arg(m_dark ? "#ffffff" : "#1a1a1a", m_dark ? "rgba(255,255,255,15)" : "rgba(0,0,0,10)"));
    closeBtn->move(width() - closeBtn->width() - 8, 8);
    connect(closeBtn, &QPushButton::clicked, this, [this] {
        hide();
        emit dismissed();
    });
    closeBtn->show();

    // Cards (icon + title above an 8 px rounded preview) centred in the free zone
    QList<QSize> aspects;
    for (const auto &c : m_candidates)
        aspects << (c.thumbnail.isNull() ? QSize(16, 10) : c.thumbnail.size());
    const QRect area = rect().adjusted(24, 48, -24, -24);
    const int thumbH = fitThumbHeightIn(aspects, area, 12, 180, 80);
    // Even the smallest cards may not fit (many windows in a narrow zone): then they scroll
    const bool fits = thumbLayoutFits(aspects, area, 12, thumbH);
    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("snapAssistScroll"));
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(fits ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    m_scroll->setVerticalScrollBarPolicy(fits ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    m_scroll->viewport()->setAutoFillBackground(false);
    m_scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *content = new QWidget;
    content->setAutoFillBackground(false);
    m_scroll->setWidget(content);
    m_scroll->setWidgetResizable(false);
    m_scroll->setGeometry(area);

    QList<QSize> sizes;
    for (int i = 0; i < m_candidates.size(); ++i) {
        const auto &c = m_candidates.at(i);
        SwitchItem item{QString::number(i), c.title, QIcon(), c.thumbnail, aspects.at(i)};
        auto *card = new WindowThumbCard(item, thumbH, m_dark, content);
        card->setClosable(false);
        card->setSelected(i == m_sel);
        card->setCursor(Qt::PointingHandCursor);
        connect(card, &WindowThumbCard::activated, this, [this](const QString &key) { choose(key.toInt()); });
        sizes << card->size();
        m_cards << card;
    }
    const int sbW = fits ? 0 : m_scroll->verticalScrollBar()->sizeHint().width();
    const QRect local(0, 0, qMax(0, area.width() - sbW), area.height());
    QList<QRect> rects = layoutThumbCards(sizes, local, 12);
    QRect bounds = local;
    for (const QRect &r : std::as_const(rects))
        bounds = bounds.united(r);
    // Wider than the zone only when even the smallest card does not fit: then it scrolls sideways
    content->resize(bounds.right() + 1, bounds.bottom() + 1);
    for (int i = 0; i < m_cards.size() && i < rects.size(); ++i) {
        m_cards.at(i)->setGeometry(rects.at(i));
        m_cards.at(i)->show();
    }
    m_scroll->show();
    closeBtn->raise();

    show();
    raise();
    if (isWindow() && !testAttribute(Qt::WA_ShowWithoutActivating))
        activateWindow(); // floating: the keyboard must move here from the previous window
    setFocus();

    // Fade in (child widgets included) with the shared overlay motion
    const int ms = overlayAnimationMs();
    if (ms > 0) {
        auto *fx = new QGraphicsOpacityEffect(this);
        fx->setOpacity(0.0);
        setGraphicsEffect(fx);
        // Parent the animation to the overlay, not to the effect: the finished slot deletes
        // the effect, which would otherwise destroy the animation while it still emits.
        auto *anim = new QPropertyAnimation(fx, "opacity", this);
        anim->setDuration(ms);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->setStartValue(0.0);
        anim->setEndValue(1.0);
        connect(anim, &QPropertyAnimation::finished, this, [this] { setGraphicsEffect(nullptr); });
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    } else {
        setGraphicsEffect(nullptr);
    }
}

void SnapAssistOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
    p.save();
    p.setClipPath(path);
    Acrylic::paintSurface(p, this, rect(), 8, m_dark, false);
    p.restore();
    p.setPen(QPen(m_dark ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 22), 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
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
    switch (e->key()) {
    case Qt::Key_Escape:
        hide();
        emit dismissed();
        return;
    case Qt::Key_Right:
    case Qt::Key_Down:
    case Qt::Key_Tab:
        moveSelection(1);
        return;
    case Qt::Key_Left:
    case Qt::Key_Up:
    case Qt::Key_Backtab:
        moveSelection(-1);
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        choose(m_sel);
        return;
    default:
        QWidget::keyPressEvent(e);
    }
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
    move(PopupHost::desktopOrigin(this) + QPoint((desktopSize.width() - width()) / 2, desktopSize.height() - 122));
    PopupHost::syncPlacement(this);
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
               UiTranslate::text(QString("Bureaublad %1").arg(m_current + 1)));

    // Indicator dots
    const int dotW = 8;
    const int gap = 8;
    const int totalW = m_total * dotW + (m_total - 1) * gap;
    int x = (width() - totalW) / 2;
    for (int i = 0; i < m_total; ++i) {
        p.setPen(Qt::NoPen);
        p.setBrush(i == m_current ? accentFor(m_dark)
                                  : (m_dark ? QColor(255, 255, 255, 70) : QColor(0, 0, 0, 55)));
        p.drawEllipse(x, 36, dotW, dotW);
        x += dotW + gap;
    }
}

// ============================================================================
// 5. ExternalSnapFlyout (maximise-button hover snap layouts for external X11 apps)
// ============================================================================
namespace {
constexpr int kFlyPad = 12;
constexpr int kFlyTplW = 96;
constexpr int kFlyTplH = 60;
constexpr int kFlyGap = 12;
constexpr int kFlyCols = 3;
constexpr int kFlyRows = 2;
} // namespace

ExternalSnapFlyout::ExternalSnapFlyout(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setMouseTracking(true);
    setAccessibleName(QStringLiteral("Indelingen vastmaken"));
    setFixedSize(2 * kFlyPad + kFlyCols * kFlyTplW + (kFlyCols - 1) * kFlyGap,
                 2 * kFlyPad + kFlyRows * kFlyTplH + (kFlyRows - 1) * kFlyGap);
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
    m_groups.clear();
    for (int i = 0; i < kFlyCols * kFlyRows; ++i) {
        const int col = i % kFlyCols, row = i / kFlyCols;
        m_groups << QRect(kFlyPad + col * (kFlyTplW + kFlyGap), kFlyPad + row * (kFlyTplH + kFlyGap),
                          kFlyTplW, kFlyTplH);
    }
    m_tiles = layoutSnapZones(m_groups, 4);
}

void ExternalSnapFlyout::showForWindow(unsigned long targetXid, const QRect &windowGeom)
{
    m_targetXid = targetXid;
    m_hovered = WinWindow::SnapNone;
    m_hoveredGroup = -1;
    const QRect hit = maximizeButtonHitRect(windowGeom);
    const int fx = qMax(8, hit.right() - width() + 24);
    const int fy = hit.bottom() + 4;
    move(fx, fy);
    Acrylic::enableCompositorBlur(this, 8);
    const bool wasVisible = isVisible();
    show();
    raise();
    if (!wasVisible)
        animateReveal(this, 0.0, 1.0);
    update();
}

void ExternalSnapFlyout::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    applyReveal(p, rect(), m_reveal);
    Acrylic::paintSurface(p, this, rect(), 8, m_dark, false);
    p.setRenderHint(QPainter::Antialiasing);
    paintSnapLayouts(p, m_groups, m_tiles, m_hoveredGroup, m_hovered, m_dark);
}

void ExternalSnapFlyout::mouseMoveEvent(QMouseEvent *e)
{
    WinWindow::SnapZone found = WinWindow::SnapNone;
    int group = -1;
    for (const auto &t : m_tiles) {
        if (t.rect.adjusted(-2, -2, 2, 2).contains(e->pos())) {
            found = t.zone;
            group = t.group;
            break;
        }
    }
    if (found != m_hovered || group != m_hoveredGroup) {
        m_hovered = found;
        m_hoveredGroup = group;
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
    m_hoveredGroup = -1;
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

bool SnapDividerHandle::pairIsFrontmost(const QList<SnapStackWindow> &topToBottom, int splitX)
{
    // Room for window borders and size increments of the two clients
    constexpr int kSlack = 24;
    if (topToBottom.size() < 2)
        return false;
    int sides = 0;
    for (int i = 0; i < 2; ++i) {
        const SnapStackWindow &w = topToBottom.at(i);
        if (w.side == 0)
            return false;
        const int edge = w.side < 0 ? w.geometry.x() + w.geometry.width() : w.geometry.x();
        if (qAbs(edge - splitX) > kSlack)
            return false;
        sides |= w.side < 0 ? 1 : 2;
    }
    if (sides != 3)
        return false;
    // The two windows must sit side by side, not just share an x edge
    const QRect &a = topToBottom.at(0).geometry, &b = topToBottom.at(1).geometry;
    const int overlap = qMin(a.bottom(), b.bottom()) - qMax(a.top(), b.top()) + 1;
    return overlap * 2 >= qMin(a.height(), b.height());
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
    // A floating handle is positioned in global coordinates
    setGeometry(QRect(splitX - 4, m_workArea.y(), 8, m_workArea.height())
                    .translated(PopupHost::desktopOrigin(this)));
    PopupHost::syncPlacement(this);
}

void SnapDividerHandle::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    // Floating without a compositor: nothing shows through, so paint the whole strip
    if (isWindow() && !testAttribute(Qt::WA_TranslucentBackground))
        p.fillRect(rect(), m_dark ? QColor(39, 39, 42) : QColor(212, 212, 216));
    if (m_hovered || m_dragging) {
        p.fillRect(rect(), m_dark ? QColor(20, 20, 24, 210) : QColor(235, 238, 244, 210));
        p.setPen(Qt::NoPen);
        p.setBrush(m_dragging ? accentFor(m_dark) : (m_dark ? QColor("#a1a1aa") : QColor("#52525b")));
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
        const QPoint parentPos = mapToParent(e->pos()) - PopupHost::desktopOrigin(this);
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
