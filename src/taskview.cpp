#include "taskview.h"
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
#include <QGuiApplication>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QContextMenuEvent>

namespace {
constexpr int kPad = 8;        // inner padding of a card
constexpr int kHeaderH = 24;   // icon + title row
constexpr int kGap = 6;        // header -> preview
constexpr int kMinCardW = 180;
constexpr int kMaxCardW = 440;
constexpr int kBottomReserve = 150; // virtual-desktop strip in Task View

QColor textColor(bool dark) { return dark ? QColor(0xf3, 0xf3, 0xf3) : QColor(0x1a, 0x1a, 0x1a); }
} // namespace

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

void WindowThumbCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);

    if (m_selected) {
        p.setPen(QPen(m_dark ? QColor(255, 255, 255) : QColor(0x1a, 0x1a, 0x1a), 3));
        p.setBrush(m_dark ? QColor(255, 255, 255, 20) : QColor(0, 0, 0, 12));
        p.drawRoundedRect(r, 8, 8);
    } else if (m_hover) {
        p.setPen(Qt::NoPen);
        p.setBrush(m_dark ? QColor(255, 255, 255, 16) : QColor(0, 0, 0, 10));
        p.drawRoundedRect(r, 8, 8);
    }

    // Header: app icon + title (+ close button)
    const bool showClose = m_selected || m_hover;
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
        if (m_hoverClose) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0xc4, 0x2b, 0x1c));
            p.drawRoundedRect(cr, 4, 4);
        }
        p.setPen(QPen(m_hoverClose ? QColor(Qt::white) : textColor(m_dark), 1.2));
        const QPointF c = QRectF(cr).center();
        p.drawLine(c + QPointF(-5, -5), c + QPointF(5, 5));
        p.drawLine(c + QPointF(5, -5), c + QPointF(-5, 5));
    }

    // Preview
    const QRect tr = thumbRect();
    QPainterPath clip;
    clip.addRoundedRect(QRectF(tr), 4, 4);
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
    p.setPen(QPen(m_dark ? QColor(255, 255, 255, 28) : QColor(0, 0, 0, 24), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(tr).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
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
    const bool overClose = closeRect().contains(e->position().toPoint());
    if (overClose != m_hoverClose) {
        m_hoverClose = overClose;
        update();
    }
    // Built-in windows can be dragged onto a virtual-desktop card (Task View)
    if (m_pressed && (e->buttons() & Qt::LeftButton) && m_item.key.startsWith(QLatin1String("i:"))
        && (e->position().toPoint() - m_pressPos).manhattanLength() >= 8) {
        m_pressed = false;
        auto *drag = new QDrag(this);
        auto *mime = new QMimeData;
        mime->setData("application/x-arento-winid", m_item.key.mid(2).toLatin1());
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
    } else if (e->button() == Qt::MiddleButton) {
        emit closeRequested(m_item.key); // middle click closes, like Windows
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
    if (closeRect().contains(pos) && (m_selected || m_hover))
        emit closeRequested(m_item.key);
    else
        emit activated(m_item.key);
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
    int bottom = area.top();
    for (const QRect &r : rects)
        bottom = qMax(bottom, r.bottom());
    return bottom <= area.bottom();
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
    qDeleteAll(m_cards);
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
    m_backdrop = isVisible() ? m_backdrop : blurredScreenBackdrop(area);
    setGeometry(area);
    relayout();
    show();
    raise();
    activateWindow();
    setFocus(Qt::OtherFocusReason);
    grabKeyboard(); // override-redirect windows only get keys through a grab
    m_refresh->start();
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
    // Acrylic: blurred copy of the screen + theme tint (no compositor blur needed)
    if (!m_backdrop.isNull()) {
        p.drawPixmap(rect(), m_backdrop);
        p.fillRect(rect(), m_dark ? QColor(20, 20, 24, 170) : QColor(232, 232, 236, 185));
    } else {
        p.fillRect(rect(), m_dark ? QColor(24, 24, 28, 245) : QColor(236, 236, 240, 248));
    }
}

void TaskViewOverlay::keyPressEvent(QKeyEvent *e)
{
    const int n = m_cards.size();
    switch (e->key()) {
    case Qt::Key_Escape:
        dismiss();
        return;
    case Qt::Key_Tab:
        if (e->modifiers() & Qt::MetaModifier) { dismiss(); return; } // Win+Tab toggles
        if (n) setSelectedIndex((m_sel + 1) % n);
        return;
    case Qt::Key_Backtab:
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
