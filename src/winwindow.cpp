#include "winwindow.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QMouseEvent>
#include <QApplication>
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

    auto *tbLayout = new QHBoxLayout(m_titleBar);
    tbLayout->setContentsMargins(14, 0, 0, 0);
    tbLayout->setSpacing(0);
    tbLayout->addWidget(m_titleLabel, 1);
    tbLayout->addWidget(m_minBtn);
    tbLayout->addWidget(m_maxBtn);
    tbLayout->addWidget(m_closeBtn);

    m_content->setParent(this);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(1, 1, 1, 1);
    root->setSpacing(0);
    root->addWidget(m_titleBar);
    root->addWidget(m_content, 1);

    connect(m_minBtn, &QPushButton::clicked, this, [this] { emit minimizeRequested(m_id); });
    connect(m_maxBtn, &QPushButton::clicked, this, &WinWindow::toggleMaximize);
    connect(m_closeBtn, &QPushButton::clicked, this, [this] { emit closeRequested(m_id); });
    connect(m_content, &QWidget::windowTitleChanged, this, &WinWindow::setTitle);

    qApp->installEventFilter(this);
    applyStyle();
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

void WinWindow::applyStyle()
{
    const QString borderColor = m_active ? "#b8b8b8" : "#d4d4d4";
    const QString tbBg = m_active ? "#f3f3f3" : "#e8e8e8";
    const QString titleColor = m_active ? "#1a1a1a" : "#666666";
    const QString radius = m_maximized ? "0px" : "8px";
    const QString border = m_maximized ? "none" : QString("1px solid %1").arg(borderColor);

    setStyleSheet(QString(
        "WinWindow { background-color: #ffffff; border: %1; border-radius: %2; }"
        "QWidget#titleBar { background-color: %3; border-top-left-radius: %2; border-top-right-radius: %2; }"
        "QLabel#titleLabel { color: %4; font-size: 13px; background: transparent; }"
        "QPushButton#winBtn, QPushButton#closeBtn { color: %4; background: transparent; border: none; font-size: 13px; }"
        "QPushButton#winBtn:hover { background-color: rgba(0, 0, 0, 14); }"
        "QPushButton#closeBtn { border-top-right-radius: %2; }"
        "QPushButton#closeBtn:hover { background-color: #c42b1c; color: white; }")
        .arg(border, radius, tbBg, titleColor));
}

void WinWindow::toggleMaximize()
{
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

void WinWindow::updateWorkArea(const QRect &workArea)
{
    m_workArea = workArea;
    if (m_maximized && m_workArea.isValid())
        setGeometry(m_workArea);
}

bool WinWindow::isInResizeCorner(const QPoint &localPos) const
{
    return !m_maximized && localPos.x() >= width() - 16 && localPos.y() >= height() - 16;
}

bool WinWindow::eventFilter(QObject *watched, QEvent *event)
{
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
    if (e->button() == Qt::LeftButton) {
        if (isInResizeCorner(e->pos())) {
            m_resizing = true;
            m_resizeStartGlobal = e->globalPosition().toPoint();
            m_resizeStartSize = size();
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
    if (m_resizing) {
        const QPoint delta = e->globalPosition().toPoint() - m_resizeStartGlobal;
        resize(qMax(minimumWidth(), m_resizeStartSize.width() + delta.x()),
               qMax(minimumHeight(), m_resizeStartSize.height() + delta.y()));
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
    setCursor(isInResizeCorner(e->pos()) ? Qt::SizeFDiagCursor : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(e);
}

void WinWindow::mouseReleaseEvent(QMouseEvent *e)
{
    m_dragging = false;
    m_resizing = false;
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
