#include "winwindow.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QMouseEvent>
#include <QApplication>
#include <QTimer>
#include <QEvent>

WinWindow::WinWindow(int id, const QString &title, QWidget *content, QWidget *parent)
    : QWidget(parent)
    , m_id(id)
    , m_titleBar(new QWidget(this))
    , m_titleLabel(new QLabel(title, m_titleBar))
    , m_minBtn(new QPushButton("\u2014", m_titleBar))
    , m_maxBtn(new QPushButton("\u25A1", m_titleBar))
    , m_closeBtn(new QPushButton("\u2715", m_titleBar))
    , m_content(content)
    , m_snapHideTimer(new QTimer(this))
{
    setAttribute(Qt::WA_StyledBackground, true);
    setMinimumSize(460, 320);
    setMouseTracking(true);

    m_titleBar->setFixedHeight(36);
    m_titleBar->setObjectName("titleBar");
    m_titleLabel->setObjectName("titleLabel");

    m_minBtn->setObjectName("winBtn");
    m_maxBtn->setObjectName("winBtn");
    m_closeBtn->setObjectName("closeBtn");
    for (auto *btn : {m_minBtn, m_maxBtn, m_closeBtn}) {
        btn->setFixedSize(46, 36);
        btn->setFocusPolicy(Qt::NoFocus);
    }
    m_maxBtn->installEventFilter(this);

    auto *tbLayout = new QHBoxLayout(m_titleBar);
    tbLayout->setContentsMargins(14, 0, 0, 0);
    tbLayout->setSpacing(0);
    tbLayout->addWidget(m_titleLabel, 1);
    tbLayout->addWidget(m_minBtn);
    tbLayout->addWidget(m_maxBtn);
    tbLayout->addWidget(m_closeBtn);

    m_content->setParent(this);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(2, 2, 2, 2);
    root->setSpacing(0);
    root->addWidget(m_titleBar);
    root->addWidget(m_content, 1);

    m_snapHideTimer->setSingleShot(true);
    m_snapHideTimer->setInterval(260);
    connect(m_snapHideTimer, &QTimer::timeout, this, &WinWindow::hideSnapFlyout);

    connect(m_minBtn, &QPushButton::clicked, this, [this] { emit minimizeRequested(m_id); });
    connect(m_maxBtn, &QPushButton::clicked, this, &WinWindow::toggleMaximize);
    connect(m_closeBtn, &QPushButton::clicked, this, [this] { emit closeRequested(m_id); });
    connect(m_content, &QWidget::windowTitleChanged, this, &WinWindow::setTitle);

    qApp->installEventFilter(this);
    applyStyle();
}

WinWindow::~WinWindow()
{
    if (m_snapFlyout)
        m_snapFlyout->deleteLater();
}

void WinWindow::setTitleBarContent(QWidget *customWidget)
{
    if (!customWidget)
        return;
    m_titleBar->setFixedHeight(48);
    for (auto *btn : {m_minBtn, m_maxBtn, m_closeBtn})
        btn->setFixedSize(46, 48);
    m_titleLabel->hide();
    customWidget->setParent(m_titleBar);
    if (auto *hl = qobject_cast<QHBoxLayout *>(m_titleBar->layout())) {
        hl->setContentsMargins(10, 0, 0, 0);
        hl->insertWidget(0, customWidget, 1);
    }
}

QString WinWindow::title() const
{
    return m_titleLabel->text();
}

void WinWindow::setTitle(const QString &title)
{
    if (title.isEmpty())
        return;
    m_titleLabel->setText(title);
    emit titleChanged(m_id, title);
}

void WinWindow::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    applyStyle();
}

void WinWindow::setDarkTheme(bool dark)
{
    m_dark = dark;
    applyStyle();
}

void WinWindow::applyStyle()
{
    const QString bg = m_dark ? "#191919" : "#ffffff";
    const QString borderColor = m_dark ? (m_active ? "#484848" : "#303030")
                                       : (m_active ? "#b8b8b8" : "#d4d4d4");
    const QString tbBg = m_dark ? (m_active ? "#202020" : "#1a1a1a")
                                : (m_active ? "#f3f3f3" : "#e8e8e8");
    const QString titleColor = m_dark ? (m_active ? "#ffffff" : "#8a8a8a")
                                      : (m_active ? "#1a1a1a" : "#666666");
    const QString btnHover = m_dark ? "rgba(255, 255, 255, 18)" : "rgba(0, 0, 0, 14)";
    const QString radius = m_maximized ? "0px" : "8px";
    const QString border = m_maximized ? "none" : QString("1px solid %1").arg(borderColor);

    setStyleSheet(QString(
        "WinWindow { background-color: %1; border: %2; border-radius: %3; }"
        "QWidget#titleBar { background-color: %4; border-top-left-radius: %3; border-top-right-radius: %3; }"
        "QLabel#titleLabel { color: %5; font-size: 13px; background: transparent; }"
        "QPushButton#winBtn, QPushButton#closeBtn { color: %5; background: transparent; border: none; font-size: 13px; }"
        "QPushButton#winBtn:hover { background-color: %6; }"
        "QPushButton#closeBtn { border-top-right-radius: %3; }"
        "QPushButton#closeBtn:hover { background-color: #c42b1c; color: white; }")
        .arg(bg, border, radius, tbBg, titleColor, btnHover));
}

void WinWindow::toggleMaximize()
{
    hideSnapFlyout();
    if (!m_maximized) {
        m_normalGeometry = geometry();
        m_maximized = true;
        m_maxBtn->setText("\u2750");
        if (m_workArea.isValid())
            setGeometry(m_workArea);
    } else {
        m_maximized = false;
        m_maxBtn->setText("\u25A1");
        if (m_normalGeometry.isValid())
            setGeometry(m_normalGeometry);
    }
    applyStyle();
}

void WinWindow::snapTo(SnapZone zone)
{
    hideSnapFlyout();
    if (!m_workArea.isValid() || zone == SnapNone)
        return;
    if (!m_maximized && !m_normalGeometry.isValid())
        m_normalGeometry = geometry();
    m_maximized = false;
    m_maxBtn->setText("\u25A1");

    const int x = m_workArea.x();
    const int y = m_workArea.y();
    const int w = m_workArea.width();
    const int h = m_workArea.height();

    switch (zone) {
    case SnapLeft:          setGeometry(x, y, w / 2, h); break;
    case SnapRight:         setGeometry(x + w / 2, y, w - w / 2, h); break;
    case SnapLeftTwoThirds: setGeometry(x, y, (w * 2) / 3, h); break;
    case SnapRightOneThird: setGeometry(x + (w * 2) / 3, y, w - (w * 2) / 3, h); break;
    case SnapTopLeft:       setGeometry(x, y, w / 2, h / 2); break;
    case SnapTopRight:      setGeometry(x + w / 2, y, w - w / 2, h / 2); break;
    case SnapBottomLeft:    setGeometry(x, y + h / 2, w / 2, h - h / 2); break;
    case SnapBottomRight:   setGeometry(x + w / 2, y + h / 2, w - w / 2, h - h / 2); break;
    default: break;
    }
    applyStyle();
}

void WinWindow::showSnapFlyout()
{
    if (!parentWidget())
        return;
    if (!m_snapFlyout) {
        m_snapFlyout = new QWidget(parentWidget());
        m_snapFlyout->setObjectName("snapFlyout");
        m_snapFlyout->setFixedSize(236, 92);
        m_snapFlyout->installEventFilter(this);

        auto *hl = new QHBoxLayout(m_snapFlyout);
        hl->setContentsMargins(10, 10, 10, 10);
        hl->setSpacing(10);

        auto makeZoneBtn = [&](const QString &tip, SnapZone z) {
            auto *b = new QPushButton(m_snapFlyout);
            b->setObjectName("snapZone");
            b->setToolTip(tip);
            b->setFocusPolicy(Qt::NoFocus);
            b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            connect(b, &QPushButton::clicked, this, [this, z] { snapTo(z); });
            return b;
        };

        // Layout 1: 50 / 50
        auto *g1 = new QGridLayout();
        g1->setSpacing(3);
        g1->addWidget(makeZoneBtn("Links (50%)", SnapLeft), 0, 0);
        g1->addWidget(makeZoneBtn("Rechts (50%)", SnapRight), 0, 1);
        hl->addLayout(g1, 1);

        // Layout 2: 66 / 33
        auto *g2 = new QGridLayout();
        g2->setSpacing(3);
        g2->addWidget(makeZoneBtn("Links breed (66%)", SnapLeftTwoThirds), 0, 0, 1, 2);
        g2->addWidget(makeZoneBtn("Rechts smal (33%)", SnapRightOneThird), 0, 2, 1, 1);
        hl->addLayout(g2, 1);

        // Layout 3: 4 quadrants
        auto *g3 = new QGridLayout();
        g3->setSpacing(3);
        g3->addWidget(makeZoneBtn("Linksboven", SnapTopLeft), 0, 0);
        g3->addWidget(makeZoneBtn("Rechtsboven", SnapTopRight), 0, 1);
        g3->addWidget(makeZoneBtn("Linksonder", SnapBottomLeft), 1, 0);
        g3->addWidget(makeZoneBtn("Rechtsonder", SnapBottomRight), 1, 1);
        hl->addLayout(g3, 1);
    }

    const QString bg = m_dark ? "rgba(38,38,38,248)" : "rgba(248,249,251,248)";
    const QString bd = m_dark ? "#4a4a4a" : "#d4d4d8";
    const QString zBg = m_dark ? "#3b3b3b" : "#dfe3ea";
    m_snapFlyout->setStyleSheet(QString(
        "QWidget#snapFlyout { background: %1; border: 1px solid %2; border-radius: 10px; }"
        "QPushButton#snapZone { background: %3; border: 1px solid %2; border-radius: 4px; }"
        "QPushButton#snapZone:hover { background: #0067c0; border-color: #0067c0; }")
        .arg(bg, bd, zBg));

    const QPoint btnPos = m_maxBtn->mapTo(parentWidget(), QPoint(m_maxBtn->width() / 2, m_maxBtn->height() + 4));
    const int fx = qBound(8, btnPos.x() - m_snapFlyout->width() / 2, parentWidget()->width() - m_snapFlyout->width() - 8);
    const int fy = qBound(8, btnPos.y(), parentWidget()->height() - m_snapFlyout->height() - 60);
    m_snapFlyout->move(fx, fy);
    m_snapFlyout->show();
    m_snapFlyout->raise();
}

void WinWindow::hideSnapFlyout()
{
    if (m_snapFlyout)
        m_snapFlyout->hide();
}

void WinWindow::updateWorkArea(const QRect &workArea)
{
    m_workArea = workArea;
    if (m_maximized && m_workArea.isValid())
        setGeometry(m_workArea);
}

int WinWindow::hitTestEdges(const QPoint &localPos) const
{
    if (m_maximized)
        return EdgeNone;
    constexpr int m = 8;
    int edges = EdgeNone;
    if (localPos.x() <= m) edges |= EdgeLeft;
    else if (localPos.x() >= width() - m) edges |= EdgeRight;
    if (localPos.y() <= m) edges |= EdgeTop;
    else if (localPos.y() >= height() - m) edges |= EdgeBottom;
    return edges;
}

void WinWindow::updateCursorForEdges(int edges)
{
    if ((edges == (EdgeLeft | EdgeTop)) || (edges == (EdgeRight | EdgeBottom)))
        setCursor(Qt::SizeFDiagCursor);
    else if ((edges == (EdgeRight | EdgeTop)) || (edges == (EdgeLeft | EdgeBottom)))
        setCursor(Qt::SizeBDiagCursor);
    else if (edges & (EdgeLeft | EdgeRight))
        setCursor(Qt::SizeHorCursor);
    else if (edges & (EdgeTop | EdgeBottom))
        setCursor(Qt::SizeVerCursor);
    else
        setCursor(Qt::ArrowCursor);
}

bool WinWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_maxBtn) {
        if (event->type() == QEvent::Enter) {
            m_snapHideTimer->stop();
            showSnapFlyout();
        } else if (event->type() == QEvent::Leave) {
            m_snapHideTimer->start();
        }
    } else if (m_snapFlyout && watched == m_snapFlyout) {
        if (event->type() == QEvent::Enter)
            m_snapHideTimer->stop();
        else if (event->type() == QEvent::Leave)
            m_snapHideTimer->start();
    }

    if (event->type() == QEvent::MouseButtonPress && watched->isWidgetType()) {
        auto *w = static_cast<QWidget *>(watched);
        if (w == this || isAncestorOf(w))
            emit activated(m_id);
    }
    return QWidget::eventFilter(watched, event);
}

void WinWindow::mousePressEvent(QMouseEvent *e)
{
    emit activated(m_id);
    hideSnapFlyout();
    if (e->button() == Qt::LeftButton) {
        const int edges = hitTestEdges(e->pos());
        if (edges != EdgeNone) {
            m_resizeEdges = edges;
            m_resizeStartGlobal = e->globalPosition().toPoint();
            m_resizeStartGeom = geometry();
            e->accept();
            return;
        }
        if (m_titleBar->geometry().contains(e->pos())) {
            m_dragging = true;
            m_dragOffset = e->pos();
            e->accept();
            return;
        }
    }
    QWidget::mousePressEvent(e);
}

void WinWindow::mouseMoveEvent(QMouseEvent *e)
{
    if (m_resizeEdges != EdgeNone) {
        const QPoint delta = e->globalPosition().toPoint() - m_resizeStartGlobal;
        QRect g = m_resizeStartGeom;
        if (m_resizeEdges & EdgeRight)
            g.setRight(qMax(g.left() + minimumWidth() - 1, m_resizeStartGeom.right() + delta.x()));
        if (m_resizeEdges & EdgeBottom)
            g.setBottom(qMax(g.top() + minimumHeight() - 1, m_resizeStartGeom.bottom() + delta.y()));
        if (m_resizeEdges & EdgeLeft) {
            const int newLeft = qMin(m_resizeStartGeom.right() - minimumWidth() + 1, m_resizeStartGeom.left() + delta.x());
            g.setLeft(newLeft);
        }
        if (m_resizeEdges & EdgeTop) {
            const int newTop = qMin(m_resizeStartGeom.bottom() - minimumHeight() + 1, m_resizeStartGeom.top() + delta.y());
            g.setTop(newTop);
        }
        setGeometry(g);
        e->accept();
        return;
    }
    if (m_dragging) {
        if (m_maximized) {
            const double ratio = width() > 0 ? double(m_dragOffset.x()) / width() : 0.5;
            toggleMaximize();
            m_dragOffset.setX(int(width() * ratio));
        }
        QPoint next = mapToParent(e->pos()) - m_dragOffset;
        if (m_workArea.isValid()) {
            next.setY(qBound(0, next.y(), m_workArea.height() - m_titleBar->height()));
        }
        move(next);
        e->accept();
        return;
    }
    updateCursorForEdges(hitTestEdges(e->pos()));
    QWidget::mouseMoveEvent(e);
}

void WinWindow::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_dragging && m_workArea.isValid()) {
        const QPoint parentPos = mapToParent(e->pos());
        if (parentPos.x() <= 10)
            snapTo(SnapLeft);
        else if (parentPos.x() >= m_workArea.width() - 10)
            snapTo(SnapRight);
        else if (parentPos.y() <= 4 && !m_maximized)
            toggleMaximize();
    }
    m_dragging = false;
    m_resizeEdges = EdgeNone;
    QWidget::mouseReleaseEvent(e);
}

void WinWindow::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_titleBar->geometry().contains(e->pos())) {
        toggleMaximize();
        e->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(e);
}
