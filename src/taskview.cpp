#include "taskview.h"
#include "uitranslate.h"
#include "theme.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QEnterEvent>
#include <QTimer>
#include <QLabel>
#include <QDrag>
#include <QMimeData>
#include <QtMath>
#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QLineEdit>
#include <QFocusEvent>
#include <QPropertyAnimation>
#include <QSettings>

namespace {
constexpr int kPad = 8;        // inner padding of a card
constexpr int kHeaderH = 24;   // icon + title row
constexpr int kGap = 6;        // header -> preview
constexpr int kMinCardW = 180;
constexpr int kMaxCardW = 440;
constexpr int kBottomReserve = 150; // virtual-desktop strip in Task View

QColor textColor(bool dark) { return dark ? QColor(0xf3, 0xf3, 0xf3) : QColor(0x1a, 0x1a, 0x1a); }
QColor accentColor(bool dark) { return ArentoTheme::tokens(dark).accent; }
// Subtle Fluent card fills (ControlFillSecondary / SubtleFillTertiary)
QColor hoverFill(bool dark) { return dark ? QColor(255, 255, 255, 15) : QColor(0, 0, 0, 9); }
QColor strokeColor(bool dark) { return dark ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 22); }
} // namespace

int overlayAnimationMs()
{
    return QSettings("Arento", "ArentoOS").value("ui/animations", true).toBool() ? 180 : 0;
}

// ---------------------------------------------------------------------------
// WindowThumbCard
// ---------------------------------------------------------------------------

WindowThumbCard::WindowThumbCard(const SwitchItem &item, int thumbHeight, bool dark, QWidget *parent)
    : QWidget(parent), m_item(item), m_thumbH(thumbHeight), m_dark(dark)
{
    setAttribute(Qt::WA_Hover, true);
    setMouseTracking(true);
    setFocusPolicy(Qt::NoFocus);
    setFixedSize(sizeHint());
    setAccessibleName(item.title);
    setToolTip(item.title);
}

QSize WindowThumbCard::thumbSizeFor(const QSize &aspect, int thumbHeight)
{
    qreal ratio = 16.0 / 10.0;
    if (aspect.width() > 0 && aspect.height() > 0)
        ratio = qreal(aspect.width()) / qreal(aspect.height());
    ratio = qBound<qreal>(0.6, ratio, 2.4);
    const int w = qMin(kMaxCardW - 2 * kPad, qRound(thumbHeight * ratio));
    return QSize(w, thumbHeight);
}

QSize WindowThumbCard::cardSizeFor(const QSize &aspect, int thumbHeight)
{
    const QSize t = thumbSizeFor(aspect, thumbHeight);
    return QSize(qBound(kMinCardW, t.width() + 2 * kPad, kMaxCardW),
                 kPad + kHeaderH + kGap + thumbHeight + kPad);
}

QSize WindowThumbCard::sizeHint() const
{
    return cardSizeFor(m_item.aspect, m_thumbH);
}

QRect WindowThumbCard::closeRect() const
{
    return QRect(width() - kPad - 28, kPad - 2, 28, kHeaderH + 4);
}

QRect WindowThumbCard::thumbRect() const
{
    const QSize t = thumbSizeFor(m_item.aspect, m_thumbH);
    return QRect((width() - t.width()) / 2, kPad + kHeaderH + kGap, t.width(), t.height());
}

void WindowThumbCard::setSelected(bool on)
{
    if (m_selected == on)
        return;
    m_selected = on;
    update();
}

void WindowThumbCard::setThumb(const QPixmap &pm)
{
    if (pm.isNull())
        return; // keep the last good preview (window may be minimized now)
    m_item.thumb = pm;
    update(thumbRect());
}

QColor WindowThumbCard::ringColor() const
{
    return accentColor(m_dark);
}

void WindowThumbCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);

    // Hover/selection: subtle card background; selection adds the 2 px accent ring
    if (m_selected || m_hover) {
        p.setPen(Qt::NoPen);
        p.setBrush(hoverFill(m_dark));
        p.drawRoundedRect(r, 8, 8);
    }
    if (m_selected) {
        const qreal half = kRingWidth / 2.0;
        p.setPen(QPen(ringColor(), kRingWidth));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(rect()).adjusted(half, half, -half, -half), 8, 8);
    }

    // Header: app icon + title (+ close button)
    const bool showClose = closeButtonVisible();
    const QRect iconRect(kPad + 4, kPad + (kHeaderH - 16) / 2, 16, 16);
    if (!m_item.icon.isNull())
        m_item.icon.paint(&p, iconRect);
    QFont f = font();
    f.setPixelSize(12);
    p.setFont(f);
    p.setPen(textColor(m_dark));
    const int titleLeft = iconRect.right() + 9;
    const int titleRight = showClose ? closeRect().left() - 4 : width() - kPad - 4;
    const QRect titleRect(titleLeft, kPad, qMax(0, titleRight - titleLeft), kHeaderH);
    p.drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetrics(f).elidedText(m_item.title, Qt::ElideRight, titleRect.width()));

    if (showClose) {
        const QRect cr = closeRect();
        p.setPen(Qt::NoPen);
        // Windows 11: neutral square button, red (#C42B1C) while the pointer is on it
        p.setBrush(m_hoverClose ? QColor(0xc4, 0x2b, 0x1c) : (m_dark ? QColor(255, 255, 255, 12) : QColor(0, 0, 0, 8)));
        p.drawRoundedRect(QRectF(cr).adjusted(1, 1, -1, -1), 4, 4);
        p.setPen(QPen(m_hoverClose ? QColor(Qt::white) : textColor(m_dark), 1.1));
        const QPointF c = QRectF(cr).center();
        p.drawLine(c + QPointF(-4.5, -4.5), c + QPointF(4.5, 4.5));
        p.drawLine(c + QPointF(4.5, -4.5), c + QPointF(-4.5, 4.5));
    }

    // Preview with 8 px corners
    const QRect tr = thumbRect();
    QPainterPath clip;
    clip.addRoundedRect(QRectF(tr), kThumbRadius, kThumbRadius);
    p.save();
    p.setClipPath(clip);
    if (!m_item.thumb.isNull()) {
        const QPixmap scaled = m_item.thumb.scaled(tr.size() * devicePixelRatioF(), Qt::KeepAspectRatioByExpanding,
                                                   Qt::SmoothTransformation);
        const QSizeF logical = QSizeF(scaled.size()) / devicePixelRatioF();
        const QPointF topLeft(tr.center().x() - logical.width() / 2.0 + 0.5,
                              tr.center().y() - logical.height() / 2.0 + 0.5);
        p.drawPixmap(QRectF(topLeft, logical), scaled, QRectF(scaled.rect()));
    } else {
        p.fillRect(tr, m_dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 14));
        if (!m_item.icon.isNull()) {
            const int s = qMin(48, tr.height() / 2);
            m_item.icon.paint(&p, QRect(tr.center().x() - s / 2, tr.center().y() - s / 2, s, s));
        }
    }
    p.restore();
    p.setPen(QPen(strokeColor(m_dark), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(tr).adjusted(0.5, 0.5, -0.5, -0.5), kThumbRadius, kThumbRadius);
}

void WindowThumbCard::contextMenuEvent(QContextMenuEvent *e)
{
    emit contextMenuRequested(m_item.key, e->globalPos());
    e->accept();
}

void WindowThumbCard::enterEvent(QEnterEvent *e)
{
    m_hover = true;
    update();
    QWidget::enterEvent(e);
}

void WindowThumbCard::leaveEvent(QEvent *e)
{
    m_hover = false;
    m_hoverClose = false;
    update();
    QWidget::leaveEvent(e);
}

void WindowThumbCard::mouseMoveEvent(QMouseEvent *e)
{
    const bool overClose = m_closable && closeRect().contains(e->position().toPoint());
    if (overClose != m_hoverClose) {
        m_hoverClose = overClose;
        update();
    }
    // Windows can be dragged onto a virtual-desktop card (Task View)
    if (m_pressed && (e->buttons() & Qt::LeftButton)
        && (e->position().toPoint() - m_pressPos).manhattanLength() >= 8) {
        m_pressed = false;
        auto *drag = new QDrag(this);
        auto *mime = new QMimeData;
        mime->setData("application/x-arento-winid",
                      (m_item.key.startsWith(QLatin1String("x:")) ? "-" : "") + m_item.key.mid(2).toLatin1());
        drag->setMimeData(mime);
        if (!m_item.thumb.isNull())
            drag->setPixmap(m_item.thumb.scaled(160, 100, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        drag->exec(Qt::MoveAction);
        return;
    }
    QWidget::mouseMoveEvent(e);
}

void WindowThumbCard::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_pressed = true;
        m_pressPos = e->position().toPoint();
    } else if (e->button() == Qt::MiddleButton && m_closable) {
        const QString key = m_item.key; // copy: the slot rebuilds (and frees) this card
        emit closeRequested(key); // middle click closes, like Windows
    }
    e->accept();
}

void WindowThumbCard::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !m_pressed)
        return;
    m_pressed = false;
    const QPoint pos = e->position().toPoint();
    if (!rect().contains(pos))
        return;
    // Copy the key: the slots rebuild the cards, which frees this card and its m_item.
    const QString key = m_item.key;
    if (closeButtonVisible() && closeRect().contains(pos))
        emit closeRequested(key);
    else
        emit activated(key);
}

// ---------------------------------------------------------------------------
// Acrylic backdrop
// ---------------------------------------------------------------------------

QPixmap blurredScreenBackdrop(const QRect &globalRect)
{
    QScreen *scr = QGuiApplication::screenAt(globalRect.center());
    if (!scr)
        scr = QGuiApplication::primaryScreen();
    if (!scr || globalRect.isEmpty())
        return QPixmap();
    const QRect local = globalRect.translated(-scr->geometry().topLeft());
    const QPixmap shot = scr->grabWindow(0, local.x(), local.y(), local.width(), local.height());
    if (shot.isNull() || shot.width() < 2 || shot.height() < 2)
        return QPixmap();
    // Two down/up passes with smooth scaling ~ a wide gaussian, cheap even on a VM
    const QSize full = shot.size();
    const QSize tiny(qMax(1, full.width() / 24), qMax(1, full.height() / 24));
    QPixmap pm = shot.scaled(tiny, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    pm = pm.scaled(tiny * 3, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    pm = pm.scaled(full, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    pm.setDevicePixelRatio(shot.devicePixelRatio());
    return pm;
}

AcrylicPanel::AcrylicPanel(bool dark, QWidget *parent) : QWidget(parent), m_dark(dark)
{
    setAttribute(Qt::WA_TranslucentBackground);
}

void AcrylicPanel::animateIn()
{
    QWidget *top = window();
    const int ms = overlayAnimationMs();
    if (!top || ms <= 0) {
        if (top) top->setWindowOpacity(1.0);
        return;
    }
    top->setWindowOpacity(0.0);
    auto *anim = new QPropertyAnimation(top, "windowOpacity", top);
    anim->setDuration(ms);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    anim->setStartValue(0.0);
    anim->setEndValue(1.0);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void AcrylicPanel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(r, 8, 8);
    p.setClipPath(path);
    if (!m_backdrop.isNull()) {
        p.drawPixmap(rect(), m_backdrop);
        p.fillRect(rect(), m_dark ? QColor(32, 32, 32, 200) : QColor(243, 243, 243, 205));
    } else {
        p.fillRect(rect(), m_dark ? QColor(32, 32, 32, 250) : QColor(243, 243, 243, 252));
    }
    p.setClipping(false);
    p.setPen(QPen(m_dark ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 26), 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------

QList<QRect> layoutThumbCards(const QList<QSize> &sizes, const QRect &area, int spacing)
{
    QList<QRect> out;
    if (sizes.isEmpty())
        return out;
    // Greedy rows
    QList<QList<int>> rows;
    QList<int> cur;
    int curW = 0;
    for (int i = 0; i < sizes.size(); ++i) {
        const int w = sizes.at(i).width();
        const int need = cur.isEmpty() ? w : curW + spacing + w;
        if (!cur.isEmpty() && need > area.width()) {
            rows << cur;
            cur.clear();
            curW = 0;
        }
        curW = cur.isEmpty() ? w : curW + spacing + w;
        cur << i;
    }
    if (!cur.isEmpty())
        rows << cur;

    int totalH = 0;
    QList<int> rowH;
    for (const auto &row : rows) {
        int h = 0;
        for (int i : row) h = qMax(h, sizes.at(i).height());
        rowH << h;
        totalH += h;
    }
    totalH += spacing * (rows.size() - 1);

    out.resize(sizes.size());
    int y = area.top() + qMax(0, (area.height() - totalH) / 2);
    for (int r = 0; r < rows.size(); ++r) {
        int rowW = 0;
        for (int i : rows.at(r)) rowW += sizes.at(i).width();
        rowW += spacing * (rows.at(r).size() - 1);
        int x = area.left() + qMax(0, (area.width() - rowW) / 2);
        for (int i : rows.at(r)) {
            const QSize s = sizes.at(i);
            out[i] = QRect(QPoint(x, y + (rowH.at(r) - s.height()) / 2), s);
            x += s.width() + spacing;
        }
        y += rowH.at(r) + spacing;
    }
    return out;
}

// ---------------------------------------------------------------------------
// TaskViewOverlay
// ---------------------------------------------------------------------------

TaskViewOverlay::TaskViewOverlay(QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                          | Qt::X11BypassWindowManagerHint | Qt::Tool)
{
    setObjectName("taskView");
    setAttribute(Qt::WA_TranslucentBackground);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(QStringLiteral("Taakweergave"));

    // Cards live in a transparent scroll area: with very many windows the grid scrolls
    // instead of running under the desktop strip
    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    m_scroll->viewport()->setAutoFillBackground(false);
    m_content = new QWidget;
    // No WA_TranslucentBackground on a child: it punches a hole through the acrylic backdrop
    m_content->setAutoFillBackground(false);
    m_scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    m_scroll->setWidget(m_content);
    m_scroll->setWidgetResizable(false);

    m_empty = new QLabel(QStringLiteral("Geen geopende vensters"), this);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->hide();

    m_refresh = new QTimer(this);
    m_refresh->setInterval(1000);
    connect(m_refresh, &QTimer::timeout, this, &TaskViewOverlay::refreshThumbs);
}

QRect TaskViewOverlay::cardsArea() const
{
    const int bottom = (m_bottom && !m_bottom->isHidden()) ? m_bottom->height() : kBottomReserve;
    const int side = qMax(48, width() / 14);
    return QRect(side, 56, qMax(0, width() - 2 * side), qMax(0, height() - 56 - bottom - 32));
}

bool thumbLayoutFits(const QList<QSize> &aspects, const QRect &area, int spacing, int thumbH)
{
    QList<QSize> sizes;
    for (const QSize &a : aspects)
        sizes << WindowThumbCard::cardSizeFor(a, thumbH);
    const QList<QRect> rects = layoutThumbCards(sizes, area, spacing);
    // Both directions: a single card wider than the area is not cut off at the right
    int bottom = area.top();
    int right = area.left();
    for (const QRect &r : rects) {
        bottom = qMax(bottom, r.bottom());
        right = qMax(right, r.right());
    }
    return bottom <= area.bottom() && right <= area.right();
}

int fitThumbHeightIn(const QList<QSize> &aspects, const QRect &area, int spacing, int maxH, int minH)
{
    for (int h = maxH; h > minH; h -= 10) {
        if (thumbLayoutFits(aspects, area, spacing, h))
            return h;
    }
    return minH;
}

int TaskViewOverlay::fitThumbHeight(const QList<QSize> &aspects, const QRect &area, int spacing)
{
    return fitThumbHeightIn(aspects, area, spacing, 260, 110);
}

void TaskViewOverlay::setItems(const QList<SwitchItem> &items, bool dark)
{
    const QString selKey = (m_sel >= 0 && m_sel < m_cards.size()) ? m_cards.at(m_sel)->key() : QString();
    m_items = items;
    m_dark = dark;
    m_sel = -1;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).key == selKey) { m_sel = i; break; }
    }
    if (m_sel < 0 && !m_items.isEmpty())
        m_sel = 0;
    m_empty->setStyleSheet(QStringLiteral("color: %1; font-size: 14px; background: transparent;")
                               .arg(dark ? "#d0d0d0" : "#3a3a3a"));
    rebuildCards();
    update();
}

void TaskViewOverlay::rebuildCards()
{
    // A card may be the sender of the signal that triggered this rebuild: never delete it
    // synchronously, only hide it and let the event loop free it.
    for (QWidget *old : std::as_const(m_cards)) {
        old->hide();
        old->deleteLater();
    }
    m_cards.clear();
    QList<QSize> aspects;
    for (const auto &it : m_items)
        aspects << it.aspect;
    m_thumbH = fitThumbHeight(aspects, cardsArea(), 16);
    for (int i = 0; i < m_items.size(); ++i) {
        auto *card = new WindowThumbCard(m_items.at(i), m_thumbH, m_dark, m_content);
        card->setSelected(i == m_sel);
        connect(card, &WindowThumbCard::activated, this, &TaskViewOverlay::activateRequested);
        connect(card, &WindowThumbCard::closeRequested, this, &TaskViewOverlay::closeRequested);
        connect(card, &WindowThumbCard::contextMenuRequested, this, &TaskViewOverlay::contextMenuRequested);
        card->show();
        m_cards << card;
    }
    relayout();
}

void TaskViewOverlay::relayout()
{
    QList<QSize> sizes;
    for (auto *c : m_cards)
        sizes << c->size();
    const QRect area = cardsArea();
    m_scroll->setGeometry(area);
    // Lay out in scroll-content coordinates; leave room for the scroll bar when needed
    const int sbW = 14;
    QRect local(0, 0, area.width(), area.height());
    QList<QRect> rects = layoutThumbCards(sizes, local, 16);
    int bottom = 0;
    for (const QRect &r : rects)
        bottom = qMax(bottom, r.bottom() + 1);
    if (bottom > area.height()) {
        local = QRect(0, 8, qMax(0, area.width() - sbW), area.height());
        rects = layoutThumbCards(sizes, local, 16);
        bottom = 0;
        for (const QRect &r : rects)
            bottom = qMax(bottom, r.bottom() + 1);
        m_content->resize(area.width() - sbW, bottom + 16);
        m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    } else {
        m_content->resize(area.width(), area.height());
        m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
    for (int i = 0; i < m_cards.size() && i < rects.size(); ++i)
        m_cards.at(i)->setGeometry(rects.at(i));
    m_empty->setGeometry(area);
    m_empty->setVisible(m_cards.isEmpty());
    if (m_bottom) {
        m_bottom->setGeometry(0, height() - m_bottom->height(), width(), m_bottom->height());
        m_bottom->raise();
    }
}

void TaskViewOverlay::setBottomWidget(QWidget *w)
{
    m_bottom = w;
    if (w) {
        w->setParent(this);
        w->show();
    }
    relayout();
}

void TaskViewOverlay::setSelectedIndex(int idx)
{
    if (m_cards.isEmpty()) {
        m_sel = -1;
        return;
    }
    m_sel = qBound(0, idx, int(m_cards.size()) - 1);
    for (int i = 0; i < m_cards.size(); ++i)
        m_cards.at(i)->setSelected(i == m_sel);
    m_scroll->ensureWidgetVisible(m_cards.at(m_sel), 0, 16); // keyboard selection stays in view
}

bool TaskViewOverlay::isScrollable() const
{
    return m_content->height() > m_scroll->height();
}

void TaskViewOverlay::open(const QRect &area)
{
    const bool wasVisible = isVisible();
    m_backdrop = wasVisible ? m_backdrop : blurredScreenBackdrop(area);
    if (m_backdrop.isNull() && !m_fallback.isNull())
        m_backdrop = m_fallback.scaled(24, 14, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                         .scaled(area.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    setGeometry(area);
    relayout();
    if (!wasVisible) {
        m_deskFocus = -1; // the keyboard starts on the window cards
        animateOpen();
    }
    show();
    raise();
    activateWindow();
    setFocus(Qt::OtherFocusReason);
    if (m_fallback.isNull())
        grabKeyboard(); // override-redirect windows only get keys through a grab
    m_refresh->start();
}

void TaskViewOverlay::animateOpen()
{
    // Windows 11: the dimmed backdrop fades in while the window grid moves into place
    const int ms = overlayAnimationMs();
    if (ms <= 0) {
        setWindowOpacity(1.0);
        return;
    }
    setWindowOpacity(0.0);
    auto *fade = new QPropertyAnimation(this, "windowOpacity", this);
    fade->setDuration(ms);
    fade->setEasingCurve(QEasingCurve::OutCubic);
    fade->setStartValue(0.0);
    fade->setEndValue(1.0);
    fade->start(QAbstractAnimation::DeleteWhenStopped);

    // The grid rises 24 px into place (the cards are widgets, so no true scale)
    const QPoint end = m_scroll->pos();
    auto *grow = new QPropertyAnimation(m_scroll, "pos", this);
    grow->setDuration(ms);
    grow->setEasingCurve(QEasingCurve::OutCubic);
    grow->setStartValue(end + QPoint(0, 24));
    grow->setEndValue(end);
    connect(grow, &QPropertyAnimation::finished, this, [this] { relayout(); });
    grow->start(QAbstractAnimation::DeleteWhenStopped);
}

void TaskViewOverlay::dismiss()
{
    m_refresh->stop();
    releaseKeyboard();
    const bool wasVisible = isVisible();
    hide();
    if (wasVisible)
        emit dismissed();
}

void TaskViewOverlay::refreshThumbs()
{
    if (!thumbProvider)
        return;
    for (auto *c : m_cards) {
        const QPixmap pm = thumbProvider(c->key(), c->thumbRect().size() * 2);
        c->setThumb(pm);
    }
}

void TaskViewOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    // Dimmed acrylic: blurred copy of the screen + theme tint (no compositor blur needed)
    if (!m_backdrop.isNull()) {
        p.drawPixmap(rect(), m_backdrop);
        p.fillRect(rect(), m_dark ? QColor(28, 28, 28, 178) : QColor(238, 238, 238, 186));
        p.fillRect(rect(), QColor(0, 0, 0, m_dark ? 40 : 14)); // Task View dims the desktop
    } else {
        p.fillRect(rect(), m_dark ? QColor(26, 26, 26, 245) : QColor(236, 236, 236, 248));
    }
}

bool TaskViewOverlay::focusNextPrevChild(bool next)
{
    Q_UNUSED(next);
    return false;
}

void TaskViewOverlay::keyPressEvent(QKeyEvent *e)
{
    // A key the rename editor ignored (e.g. F2) propagates back to this overlay: stop here
    // instead of sending it to the editor again (endless recursion)
    if (m_forwardingKey)
        return;
    // Inline desktop rename: the keyboard grab sends every key here, hand them to the editor
    if (auto *edit = qobject_cast<QLineEdit *>(QApplication::focusWidget()); edit && isAncestorOf(edit)) {
        auto *deskCard = qobject_cast<DesktopStripCard *>(edit->parentWidget());
        if (deskCard && deskCard->isRenaming()) {
            if (e->key() == Qt::Key_Escape)
                deskCard->cancelRename();
            else {
                m_forwardingKey = true;
                QApplication::sendEvent(edit, e);
                m_forwardingKey = false;
            }
            return;
        }
    }
    const int n = m_cards.size();
    // Desktop strip (setBottomWidget): Tab moves on from the last window card into the desktop
    // cards and back. The keyboard grab sends every key here, so the keys for the focused
    // desktop card (Enter, Space, F2) are forwarded to it.
    QList<DesktopStripCard *> desks;
    if (auto *strip = qobject_cast<VirtualDesktopStrip *>(m_bottom.data())) {
        desks = strip->cards();
        if (strip->newDesktopCard())
            desks.append(strip->newDesktopCard());
    }
    const int d = desks.size();
    if (m_deskFocus >= d)
        m_deskFocus = d - 1; // strip rebuilt with fewer cards
    // A rename started with the mouse gives its card the focus without a Tab: follow the real
    // focus, so the next key goes to that card and not to the one Tab reached before
    for (int i = 0; i < d; ++i) {
        if (!desks.at(i)->hasFocus() || m_deskFocus == i)
            continue;
        m_deskFocus = i;
        for (auto *c : m_cards)
            c->setSelected(false);
        break;
    }
    const auto focusDesk = [&](int idx) {
        m_deskFocus = idx;
        if (idx >= 0) {
            desks.at(idx)->setFocus(Qt::TabFocusReason);
            for (auto *c : m_cards)
                c->setSelected(false);
        } else {
            setFocus(Qt::TabFocusReason);
        }
    };
    if (m_deskFocus >= 0) {
        switch (e->key()) {
        case Qt::Key_Escape:
            dismiss();
            return;
        case Qt::Key_Tab:
            if (e->modifiers() & Qt::MetaModifier) { dismiss(); return; }
            if (m_deskFocus + 1 < d) {
                focusDesk(m_deskFocus + 1);
            } else {
                focusDesk(-1);
                if (n) setSelectedIndex(0);
            }
            return;
        case Qt::Key_Backtab:
            if (m_deskFocus > 0) {
                focusDesk(m_deskFocus - 1);
            } else {
                focusDesk(-1);
                if (n) setSelectedIndex(n - 1);
            }
            return;
        case Qt::Key_Right:
        case Qt::Key_Down:
            focusDesk(qMin(d - 1, m_deskFocus + 1));
            return;
        case Qt::Key_Left:
        case Qt::Key_Up:
            focusDesk(qMax(0, m_deskFocus - 1));
            return;
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Space:
        case Qt::Key_F2:
            m_forwardingKey = true;
            QApplication::sendEvent(desks.at(m_deskFocus), e);
            m_forwardingKey = false;
            return;
        default:
            return;
        }
    }
    switch (e->key()) {
    case Qt::Key_Escape:
        dismiss();
        return;
    case Qt::Key_Tab:
        if (e->modifiers() & Qt::MetaModifier) { dismiss(); return; } // Win+Tab toggles
        if (d && (n == 0 || m_sel >= n - 1)) { focusDesk(0); return; }
        if (n) setSelectedIndex((m_sel + 1) % n);
        return;
    case Qt::Key_Backtab:
        if (d && (n == 0 || m_sel <= 0)) { focusDesk(d - 1); return; }
        if (n) setSelectedIndex((m_sel - 1 + n) % n);
        return;
    case Qt::Key_Right:
    case Qt::Key_Down:
        if (n) setSelectedIndex(qMin(n - 1, m_sel + 1));
        return;
    case Qt::Key_Left:
    case Qt::Key_Up:
        if (n) setSelectedIndex(qMax(0, m_sel - 1));
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (m_sel >= 0 && m_sel < n) emit activateRequested(m_cards.at(m_sel)->key());
        return;
    case Qt::Key_Delete:
        if (m_sel >= 0 && m_sel < n) emit closeRequested(m_cards.at(m_sel)->key());
        return;
    default:
        QWidget::keyPressEvent(e);
    }
}

void TaskViewOverlay::mousePressEvent(QMouseEvent *e)
{
    // A click on the empty backdrop closes Task View (cards and the desktop strip eat their own clicks)
    if (e->button() == Qt::LeftButton)
        dismiss();
}

void TaskViewOverlay::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    if (!m_items.isEmpty())
        rebuildCards();
    else
        relayout();
}

// ---------------------------------------------------------------------------
// DesktopStripCard / VirtualDesktopStrip
// ---------------------------------------------------------------------------

namespace {
constexpr int kDeskPad = 8;
constexpr int kDeskNameH = 20;
constexpr int kDeskGap = 6;
const char kWinIdMime[] = "application/x-arento-winid";
} // namespace

DesktopStripCard::DesktopStripCard(int index, const DesktopInfo &info, bool dark, QWidget *parent)
    : QWidget(parent), m_index(index), m_info(info), m_dark(dark)
{
    if (m_index < 0)
        m_info.name = QStringLiteral("Nieuw bureaublad");
    setObjectName(m_index < 0 ? QStringLiteral("newDeskCard") : QStringLiteral("deskCard"));
    setAttribute(Qt::WA_Hover, true);
    setMouseTracking(true);
    // Tab reaches every card, also "Nieuw bureaublad" when the strip has scrolled it away
    setFocusPolicy(Qt::TabFocus);
    setAcceptDrops(m_index >= 0);
    setFixedSize(cardSize());
    setAccessibleName(m_info.name);
    setCursor(Qt::PointingHandCursor);
}

QRect DesktopStripCard::nameRect() const
{
    return QRect(kDeskPad, kDeskPad, width() - 2 * kDeskPad, kDeskNameH);
}

QRect DesktopStripCard::previewRect() const
{
    const int w = width() - 2 * kDeskPad;
    return QRect(kDeskPad, kDeskPad + kDeskNameH + kDeskGap, w, w * 9 / 16);
}

bool DesktopStripCard::isRenaming() const
{
    return m_renaming;
}

void DesktopStripCard::beginRename()
{
    if (isNewDesktopCard())
        return;
    if (!m_edit) {
        m_edit = new QLineEdit(this);
        m_edit->setFrame(false);
        m_edit->setStyleSheet(QStringLiteral(
            "QLineEdit { background: %1; color: %2; border: 1px solid %3; border-bottom: 2px solid %4;"
            " border-radius: 4px; padding: 0 4px; font-size: 12px; }")
            .arg(m_dark ? "#2d2d2d" : "#ffffff", m_dark ? "#ffffff" : "#1a1a1a",
                 m_dark ? "rgba(255,255,255,24)" : "rgba(0,0,0,24)", accentColor(m_dark).name()));
        // Enter and focus loss both end the rename (Enter through the event filter)
        connect(m_edit, &QLineEdit::editingFinished, this, [this] { finishRename(true); });
        m_edit->installEventFilter(this);
    }
    m_renaming = true;
    m_edit->setText(m_info.name);
    m_edit->setGeometry(nameRect().adjusted(-2, -2, 2, 2));
    m_edit->show();
    m_edit->selectAll();
    m_edit->setFocus(Qt::MouseFocusReason);
}

void DesktopStripCard::cancelRename()
{
    finishRename(false);
}

void DesktopStripCard::finishRename(bool commit)
{
    if (!m_renaming || !m_edit)
        return;
    m_renaming = false; // before hide(): moving focus away emits editingFinished again
    const QString name = m_edit->text().trimmed();
    if (m_edit->hasFocus())
        setFocus(Qt::OtherFocusReason); // Enter / Esc: the keyboard stays on this card
    m_edit->hide();
    if (commit && !name.isEmpty() && name != m_info.name) {
        m_info.name = name;
        setAccessibleName(name);
        update();
        emit renamed(m_index, name);
    }
}

void DesktopStripCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_hover || m_dropTarget) {
        p.setPen(Qt::NoPen);
        QColor dropFill = accentColor(m_dark);
        dropFill.setAlpha(40);
        p.setBrush(m_dropTarget ? dropFill : hoverFill(m_dark));
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 8, 8);
    }
    if (hasFocus() && !isRenaming()) {
        // Keyboard focus ring, like Windows 11's focus visual
        p.setPen(QPen(textColor(m_dark), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 8, 8);
    }

    // Name (hover on the name = rename affordance)
    const QRect nr = nameRect();
    if (m_hoverName && !isNewDesktopCard()) {
        p.setPen(Qt::NoPen);
        p.setBrush(m_dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 12));
        p.drawRoundedRect(QRectF(nr).adjusted(-2, -1, 2, 1), 4, 4);
    }
    QFont f = font();
    f.setPixelSize(12);
    p.setFont(f);
    p.setPen(textColor(m_dark));
    if (!isRenaming())
        p.drawText(nr.adjusted(2, 0, -2, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(f).elidedText(UiTranslate::text(m_info.name), Qt::ElideRight, nr.width() - 4));

    // Preview (6 px corners), "+" for the new-desktop card
    const QRectF pr = QRectF(previewRect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath clip;
    clip.addRoundedRect(pr, 6, 6);
    if (isNewDesktopCard()) {
        p.setPen(QPen(strokeColor(m_dark), 1));
        p.setBrush(m_hover ? (m_dark ? QColor(255, 255, 255, 21) : QColor(255, 255, 255, 200))
                           : (m_dark ? QColor(255, 255, 255, 12) : QColor(255, 255, 255, 150)));
        p.drawPath(clip);
        p.setPen(QPen(textColor(m_dark), 1.4, Qt::SolidLine, Qt::RoundCap));
        const QPointF c = pr.center();
        p.drawLine(c + QPointF(-9, 0), c + QPointF(9, 0));
        p.drawLine(c + QPointF(0, -9), c + QPointF(0, 9));
        return;
    }
    p.save();
    p.setClipPath(clip);
    if (!m_info.preview.isNull()) {
        const QPixmap scaled = m_info.preview.scaled(pr.size().toSize() * devicePixelRatioF(),
                                                     Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const QSizeF logical = QSizeF(scaled.size()) / devicePixelRatioF();
        p.drawPixmap(QRectF(pr.center() - QPointF(logical.width() / 2, logical.height() / 2), logical),
                     scaled, QRectF(scaled.rect()));
    } else {
        p.fillRect(pr, m_dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 14));
    }
    p.restore();
    if (m_info.current) {
        // Current desktop: accent outline around its preview
        p.setPen(QPen(accentColor(m_dark), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(previewRect()).adjusted(1, 1, -1, -1), 6, 6);
    } else {
        p.setPen(QPen(strokeColor(m_dark), 1));
        p.setBrush(Qt::NoBrush);
        p.drawPath(clip);
    }
}

void DesktopStripCard::enterEvent(QEnterEvent *e)
{
    m_hover = true;
    update();
    QWidget::enterEvent(e);
}

void DesktopStripCard::leaveEvent(QEvent *e)
{
    m_hover = false;
    m_hoverName = false;
    update();
    QWidget::leaveEvent(e);
}

void DesktopStripCard::mouseMoveEvent(QMouseEvent *e)
{
    const bool overName = nameRect().contains(e->position().toPoint());
    if (overName != m_hoverName) {
        m_hoverName = overName;
        setCursor(overName && !isNewDesktopCard() ? Qt::IBeamCursor : Qt::PointingHandCursor);
        update();
    }
    QWidget::mouseMoveEvent(e);
}

void DesktopStripCard::mousePressEvent(QMouseEvent *e)
{
    m_pressed = e->button() == Qt::LeftButton;
    e->accept();
}

void DesktopStripCard::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !m_pressed)
        return;
    m_pressed = false;
    const QPoint pos = e->position().toPoint();
    if (!rect().contains(pos))
        return;
    if (!isNewDesktopCard() && nameRect().contains(pos))
        beginRename(); // Windows 11: click the desktop name to rename it
    else
        emit activated(m_index);
}

bool DesktopStripCard::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_edit && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            // QLineEdit ignores Enter, which would then reach keyPressEvent() and activate
            // the desktop as well: consume it here
            finishRename(true);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void DesktopStripCard::keyPressEvent(QKeyEvent *e)
{
    if (!isRenaming() && e->modifiers() == Qt::NoModifier) {
        switch (e->key()) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Space:
            emit activated(m_index);
            return;
        case Qt::Key_F2:
            if (!isNewDesktopCard()) {
                beginRename();
                return;
            }
            break;
        default:
            break;
        }
    }
    QWidget::keyPressEvent(e);
}

void DesktopStripCard::focusInEvent(QFocusEvent *e)
{
    update();
    QWidget::focusInEvent(e);
}

void DesktopStripCard::focusOutEvent(QFocusEvent *e)
{
    update();
    QWidget::focusOutEvent(e);
}

void DesktopStripCard::contextMenuEvent(QContextMenuEvent *e)
{
    if (!isNewDesktopCard())
        emit contextMenuRequested(m_index, e->globalPos());
    e->accept();
}

void DesktopStripCard::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData() && e->mimeData()->hasFormat(kWinIdMime)) {
        m_dropTarget = true;
        update();
        e->acceptProposedAction();
    }
}

void DesktopStripCard::dragLeaveEvent(QDragLeaveEvent *e)
{
    m_dropTarget = false;
    update();
    QWidget::dragLeaveEvent(e);
}

void DesktopStripCard::dropEvent(QDropEvent *e)
{
    m_dropTarget = false;
    update();
    if (e->mimeData() && e->mimeData()->hasFormat(kWinIdMime)) {
        bool ok = false;
        const int wid = e->mimeData()->data(kWinIdMime).toInt(&ok);
        if (ok) {
            emit windowDropped(wid, m_index);
            e->acceptProposedAction();
        }
    }
}

VirtualDesktopStrip::VirtualDesktopStrip(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("vdeskStrip"));
    setAccessibleName(QStringLiteral("Bureaubladen"));
    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("vdeskScroll"));
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_scroll->setAlignment(Qt::AlignCenter);
    m_scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    m_scroll->viewport()->setAutoFillBackground(false);
    m_scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    m_content = new QWidget;
    m_content->setAutoFillBackground(false);
    m_scroll->setWidget(m_content);
    m_scroll->setWidgetResizable(false);
    resize(sizeHint());
}

QSize VirtualDesktopStrip::sizeHint() const
{
    return QSize(800, DesktopStripCard::cardSize().height() + 32);
}

void VirtualDesktopStrip::setDesktops(const QList<DesktopInfo> &desktops, bool dark)
{
    m_dark = dark;
    // Cards can emit the signal that leads here: free them from the event loop.
    for (QWidget *old : std::as_const(m_cards)) {
        old->hide();
        old->deleteLater();
    }
    m_cards.clear();
    if (m_newCard) {
        m_newCard->hide();
        m_newCard->deleteLater();
    }
    m_newCard = nullptr;
    for (int i = 0; i < desktops.size(); ++i) {
        auto *c = new DesktopStripCard(i, desktops.at(i), dark, m_content);
        c->installEventFilter(this);
        connect(c, &DesktopStripCard::activated, this, &VirtualDesktopStrip::desktopActivated);
        connect(c, &DesktopStripCard::renamed, this, &VirtualDesktopStrip::desktopRenamed);
        connect(c, &DesktopStripCard::windowDropped, this, &VirtualDesktopStrip::windowDropped);
        connect(c, &DesktopStripCard::contextMenuRequested, this, &VirtualDesktopStrip::contextMenuRequested);
        c->show();
        m_cards << c;
    }
    m_newCard = new DesktopStripCard(-1, DesktopInfo{}, dark, m_content);
    m_newCard->installEventFilter(this);
    connect(m_newCard, &DesktopStripCard::activated, this, [this] { emit newDesktopRequested(); });
    m_newCard->show();
    relayout();
    update();
}

void VirtualDesktopStrip::relayout()
{
    m_scroll->setGeometry(rect());
    QList<DesktopStripCard *> all = m_cards;
    if (m_newCard)
        all << m_newCard;
    if (all.isEmpty())
        return;
    const QSize cs = DesktopStripCard::cardSize();
    constexpr int gap = 8;
    const int total = int(all.size()) * cs.width() + (int(all.size()) - 1) * gap;
    // Centred when they fit; otherwise the content is wider than the strip and scrolls
    m_content->resize(qMax(width(), total + 16), cs.height() + 8);
    int x = qMax(8, (m_content->width() - total) / 2);
    for (auto *c : all) {
        c->move(x, 4);
        x += cs.width() + gap;
    }
    // A resize brings no new FocusIn: keep the card that has the keyboard in view
    for (auto *c : all) {
        if (c->hasFocus() || c->isRenaming())
            m_scroll->ensureWidgetVisible(c, 8, 0);
    }
}

void VirtualDesktopStrip::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    relayout();
}

bool VirtualDesktopStrip::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::FocusIn) {
        if (auto *card = qobject_cast<DesktopStripCard *>(watched))
            m_scroll->ensureWidgetVisible(card, 8, 0);
    }
    return QWidget::eventFilter(watched, event);
}

void VirtualDesktopStrip::paintEvent(QPaintEvent *)
{
    // Windows 11 draws the desktops on a slightly lighter band over the dimmed backdrop
    QPainter p(this);
    p.fillRect(rect(), m_dark ? QColor(255, 255, 255, 8) : QColor(255, 255, 255, 60));
    p.fillRect(QRect(0, 0, width(), 1), strokeColor(m_dark));
}
