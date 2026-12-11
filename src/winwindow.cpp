#include "winwindow.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QMouseEvent>
#include <QMoveEvent>
#include <QPainter>
#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QMenu>
#include <QTabWidget>
#include <QTimer>
#include <QEvent>
#include <QPropertyAnimation>
#include <QParallelAnimationGroup>
#include <QGraphicsOpacityEffect>
#include <QGraphicsDropShadowEffect>
#include <QEasingCurve>
#include <QLineEdit>
#include <QTextEdit>
#include <QPlainTextEdit>
#include <QCloseEvent>
#include <QWindow>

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

    connect(m_minBtn, &QPushButton::clicked, this, [this] {
        if (m_standalone) showMinimized();
        else emit minimizeRequested(m_id);
    });
    connect(m_maxBtn, &QPushButton::clicked, this, &WinWindow::toggleMaximize);
    connect(m_closeBtn, &QPushButton::clicked, this, [this] {
        if (m_standalone) close();
        else emit closeRequested(m_id);
    });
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
    if (m_standalone)
        setWindowTitle(title);
    emit titleChanged(m_id, title);
}

void WinWindow::setStandalone(bool on)
{
    if (m_standalone == on)
        return;
    m_standalone = on;
    if (on) {
        setWindowFlag(Qt::FramelessWindowHint, true);
        // Rounded corners: the compositor (picom) shows what is outside the rounded rect.
        setAttribute(Qt::WA_TranslucentBackground, true);
        setWindowTitle(title());
    }
    applyStyle();
}

void WinWindow::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    applyStyle();
    update();
}

void WinWindow::setDarkTheme(bool dark)
{
    m_dark = dark;
    applyStyle();
    update();
}

void WinWindow::setMaterial(Acrylic::Material mat)
{
    if (m_material == mat)
        return;
    m_material = mat;
    applyStyle();
    update();
}

void WinWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Acrylic::SurfaceOptions opts;
    opts.material = m_material;
    opts.radius = effectiveCornerRadius();
    opts.dark = m_dark;
    opts.active = m_active;
    opts.opacity = 1.0;
    Acrylic::paintMaterial(p, this, rect(), opts);
}

void WinWindow::moveEvent(QMoveEvent *e)
{
    QWidget::moveEvent(e);
    if (m_active && (m_material == Acrylic::Material::Mica || m_material == Acrylic::Material::MicaAlt))
        update();
    // Live DPI rescale animation when dragged between screens with different scale factors (e.g. 4K 200% -> 1080p 100%)
    if (QScreen *scr = QGuiApplication::screenAt(mapToGlobal(rect().center()))) {
        const qreal dpr = qMax<qreal>(1.0, scr->devicePixelRatio());
        if (m_lastDpr > 0.0 && qAbs(dpr - m_lastDpr) > 0.05) {
            animateDpiTransition(m_lastDpr, dpr);
        } else {
            m_lastDpr = dpr;
        }
    }
}

void WinWindow::syncElevationShadow()
{
    // Do not interrupt an active opacity open/close/minimize animation
    if (qobject_cast<QGraphicsOpacityEffect *>(graphicsEffect()))
        return;

    if (!shouldShowShadow()) {
        if (qobject_cast<QGraphicsDropShadowEffect *>(graphicsEffect()))
            setGraphicsEffect(nullptr);
        return;
    }

    auto *shadow = qobject_cast<QGraphicsDropShadowEffect *>(graphicsEffect());
    if (!shadow) {
        shadow = new QGraphicsDropShadowEffect(this);
        setGraphicsEffect(shadow);
    }
    shadow->setBlurRadius(m_active ? 28.0 : 16.0);
    shadow->setOffset(0.0, m_active ? 8.0 : 4.0);
    shadow->setColor(QColor(0, 0, 0, m_active ? (m_dark ? 115 : 72) : (m_dark ? 65 : 38)));
}

void WinWindow::applyStyle()
{
    const QString titleColor = m_dark ? (m_active ? "#ffffff" : "#8a8a8a")
                                      : (m_active ? "#1a1a1a" : "#666666");
    const QString btnHover = m_dark ? "rgba(255, 255, 255, 18)" : "rgba(0, 0, 0, 14)";
    const int rad = effectiveCornerRadius();
    const QString radius = QString("%1px").arg(rad);

    setStyleSheet(QString(
        "WinWindow { background: transparent; border: none; border-radius: %1; }"
        "QWidget#titleBar { background: transparent; border-top-left-radius: %1; border-top-right-radius: %1; }"
        "QLabel#titleLabel { color: %2; font-size: 13px; background: transparent; }"
        "QPushButton#winBtn, QPushButton#closeBtn { color: %2; background: transparent; border: none; font-size: 13px; }"
        "QPushButton#winBtn:hover { background-color: %3; }"
        "QPushButton#closeBtn { border-top-right-radius: %1; }"
        "QPushButton#closeBtn:hover { background-color: #c42b1c; color: white; }")
        .arg(radius, titleColor, btnHover));
    syncElevationShadow();
}

void WinWindow::toggleMaximize()
{
    if (m_standalone) {
        // Let the window manager maximize: it respects the taskbar strut (_NET_WORKAREA)
        if (isMaximized()) showNormal();
        else showMaximized();
        return;
    }
    hideSnapFlyout();
    m_snapZone = SnapNone;
    QRect target;
    if (!m_maximized) {
        m_normalGeometry = geometry();
        m_maximized = true;
        m_maxBtn->setText("\u2750");
        target = m_workArea.isValid() ? m_workArea : geometry();
    } else {
        m_maximized = false;
        m_maxBtn->setText("\u25A1");
        target = m_normalGeometry.isValid() ? m_normalGeometry : geometry();
    }
    applyStyle();
    if (target.isValid() && target != geometry()) {
        auto *anim = new QPropertyAnimation(this, "geometry", this);
        anim->setDuration(150);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->setStartValue(geometry());
        anim->setEndValue(target);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    }
}

QRect WinWindow::snapRectFor(SnapZone zone) const
{
    if (!m_workArea.isValid())
        return geometry();
    const int x = m_workArea.x();
    const int y = m_workArea.y();
    const int w = m_workArea.width();
    const int h = m_workArea.height();

    switch (zone) {
    case SnapLeft:          return QRect(x, y, w / 2, h);
    case SnapRight:         return QRect(x + w / 2, y, w - w / 2, h);
    case SnapLeftTwoThirds: return QRect(x, y, (w * 2) / 3, h);
    case SnapRightOneThird: return QRect(x + (w * 2) / 3, y, w - (w * 2) / 3, h);
    case SnapTopLeft:       return QRect(x, y, w / 2, h / 2);
    case SnapTopRight:      return QRect(x + w / 2, y, w - w / 2, h / 2);
    case SnapBottomLeft:    return QRect(x, y + h / 2, w / 2, h - h / 2);
    case SnapBottomRight:   return QRect(x + w / 2, y + h / 2, w - w / 2, h - h / 2);
    case SnapLeftThird:     return QRect(x, y, w / 3, h);
    case SnapCenterThird:   return QRect(x + w / 3, y, w / 3, h);
    case SnapRightThird:    return QRect(x + (w * 2) / 3, y, w - (w * 2) / 3, h);
    default:                return geometry();
    }
}

void WinWindow::snapTo(SnapZone zone, bool emitSignal)
{
    hideSnapFlyout();
    if (!m_workArea.isValid() || zone == SnapNone)
        return;
    if (!m_maximized && m_snapZone == SnapNone)
        m_normalGeometry = geometry();
    m_maximized = false;
    m_snapZone = zone;
    m_maxBtn->setText("\u25A1");
    applyStyle();

    const QRect target = snapRectFor(zone);
    auto *anim = new QPropertyAnimation(this, "geometry", this);
    anim->setDuration(145);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    anim->setStartValue(geometry());
    anim->setEndValue(target);
    anim->start(QAbstractAnimation::DeleteWhenStopped);

    if (emitSignal)
        emit snapped(m_id, zone);
}

QRect WinWindow::computeScaleRect(const QRect &base, qreal factor)
{
    const qreal f = qBound<qreal>(0.1, factor, 2.0);
    const int nw = qMax(16, qRound(base.width() * f));
    const int nh = qMax(16, qRound(base.height() * f));
    const QPoint c = base.center();
    return QRect(c.x() - nw / 2, c.y() - nh / 2, nw, nh);
}

QRect WinWindow::computeDpiRescaledRect(const QRect &currentGeom, qreal fromScale, qreal toScale)
{
    if (!currentGeom.isValid() || fromScale <= 0.0 || toScale <= 0.0)
        return currentGeom;
    const qreal ratio = qBound<qreal>(0.4, fromScale / toScale, 2.5);
    const int nw = qBound(320, qRound(currentGeom.width() * ratio), 3840);
    const int nh = qBound(200, qRound(currentGeom.height() * ratio), 2160);
    const QPoint c = currentGeom.center();
    return QRect(c.x() - nw / 2, c.y() - nh / 2, nw, nh);
}

void WinWindow::animateDpiTransition(qreal fromScale, qreal toScale)
{
    m_lastDpr = toScale;
    const QRect target = computeDpiRescaledRect(geometry(), fromScale, toScale);
    if (!target.isValid() || target == geometry())
        return;
    auto *anim = new QPropertyAnimation(this, "geometry", this);
    anim->setDuration(160);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    anim->setStartValue(geometry());
    anim->setEndValue(target);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void WinWindow::togglePictureInPicture(const QRect &workArea)
{
    const QRect area = workArea.isValid() ? workArea : m_workArea;
    if (!m_pipMode) {
        m_prePipGeom = geometry();
        m_pipMode = true;
        m_maximized = false;
        m_snapZone = SnapNone;
        setMinimumSize(280, 170);
        m_titleBar->setFixedHeight(26);
        for (auto *btn : {m_minBtn, m_maxBtn, m_closeBtn})
            btn->setFixedSize(32, 26);
        const int pw = 360, ph = 210;
        const QRect pipRect = area.isValid()
            ? QRect(area.right() - pw - 18, area.bottom() - ph - 18, pw, ph)
            : QRect(geometry().x(), geometry().y(), pw, ph);
        applyStyle();
        auto *anim = new QPropertyAnimation(this, "geometry", this);
        anim->setDuration(160);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->setStartValue(geometry());
        anim->setEndValue(pipRect);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    } else {
        m_pipMode = false;
        setMinimumSize(460, 320);
        m_titleBar->setFixedHeight(36);
        for (auto *btn : {m_minBtn, m_maxBtn, m_closeBtn})
            btn->setFixedSize(46, 36);
        applyStyle();
        if (m_prePipGeom.isValid()) {
            auto *anim = new QPropertyAnimation(this, "geometry", this);
            anim->setDuration(160);
            anim->setEasingCurve(QEasingCurve::OutCubic);
            anim->setStartValue(geometry());
            anim->setEndValue(m_prePipGeom);
            anim->start(QAbstractAnimation::DeleteWhenStopped);
        }
    }
    emit pipToggled(m_id, m_pipMode);
}

void WinWindow::addTabbedContent(const QString &tabTitle, QWidget *otherContent)
{
    if (!otherContent)
        return;
    if (!m_tabContainer) {
        m_tabContainer = new QTabWidget(this);
        m_tabContainer->setTabsClosable(true);
        m_tabContainer->setDocumentMode(true);
        if (auto *vl = qobject_cast<QVBoxLayout *>(layout())) {
            vl->removeWidget(m_content);
            m_tabContainer->addTab(m_content, m_titleLabel->text());
            vl->addWidget(m_tabContainer, 1);
        }
        connect(m_tabContainer, &QTabWidget::tabCloseRequested, this, [this](int idx) {
            if (!m_tabContainer || m_tabContainer->count() <= 1)
                return;
            QWidget *w = m_tabContainer->widget(idx);
            m_tabContainer->removeTab(idx);
            if (!w)
                return;
            if (w == m_content) {
                // The window's original content closed: a remaining tab takes its place, so
                // contentWidget() (used by "Samenvoegen als tabblad") never returns a closed widget
                disconnect(w, &QWidget::windowTitleChanged, this, &WinWindow::setTitle);
                QWidget *next = m_tabContainer->currentWidget();
                if (!next)
                    next = m_tabContainer->widget(0);
                m_content = next;
                if (m_content) {
                    // The tab text is fixed at merge time; the app's own title may have changed since
                    const QString current = m_content->windowTitle();
                    setTitle(current.isEmpty() ? m_tabContainer->tabText(m_tabContainer->indexOf(m_content))
                                               : current);
                    connect(m_content, &QWidget::windowTitleChanged, this, &WinWindow::setTitle);
                }
            }
            // A closed tab is gone, just like a closed window: it is deleted with its app
            w->deleteLater();
        });
    }
    otherContent->setParent(m_tabContainer);
    const int newIdx = m_tabContainer->addTab(otherContent, tabTitle.isEmpty() ? QStringLiteral("Tabblad") : tabTitle);
    m_tabContainer->setCurrentIndex(newIdx);
}

int WinWindow::tabCount() const
{
    return m_tabContainer ? m_tabContainer->count() : 1;
}

void WinWindow::animateOpen()
{
    const QRect finalGeom = geometry();
    const QRect startGeom = computeScaleRect(finalGeom, 0.96);

    auto *eff = new QGraphicsOpacityEffect(this);
    eff->setOpacity(0.0);
    setGraphicsEffect(eff);
    setGeometry(startGeom);
    show();

    auto *grp = new QParallelAnimationGroup(this);
    auto *gAnim = new QPropertyAnimation(this, "geometry", grp);
    gAnim->setDuration(150);
    gAnim->setEasingCurve(QEasingCurve::OutCubic);
    gAnim->setStartValue(startGeom);
    gAnim->setEndValue(finalGeom);

    auto *oAnim = new QPropertyAnimation(eff, "opacity", grp);
    oAnim->setDuration(150);
    oAnim->setEasingCurve(QEasingCurve::OutCubic);
    oAnim->setStartValue(0.0);
    oAnim->setEndValue(1.0);

    grp->addAnimation(gAnim);
    grp->addAnimation(oAnim);
    connect(grp, &QParallelAnimationGroup::finished, this, [this] {
        setGraphicsEffect(nullptr);
        syncElevationShadow();
    });
    grp->start(QAbstractAnimation::DeleteWhenStopped);
}

void WinWindow::animateClose(std::function<void()> onFinished)
{
    if (m_closing)
        return;
    m_closing = true;
    hideSnapFlyout();

    const QRect cur = geometry();
    const QRect endGeom = computeScaleRect(cur, 0.96);

    auto *eff = new QGraphicsOpacityEffect(this);
    eff->setOpacity(1.0);
    setGraphicsEffect(eff);

    auto *grp = new QParallelAnimationGroup(this);
    auto *gAnim = new QPropertyAnimation(this, "geometry", grp);
    gAnim->setDuration(150);
    gAnim->setEasingCurve(QEasingCurve::InCubic);
    gAnim->setStartValue(cur);
    gAnim->setEndValue(endGeom);

    auto *oAnim = new QPropertyAnimation(eff, "opacity", grp);
    oAnim->setDuration(150);
    oAnim->setEasingCurve(QEasingCurve::InCubic);
    oAnim->setStartValue(1.0);
    oAnim->setEndValue(0.0);

    grp->addAnimation(gAnim);
    grp->addAnimation(oAnim);
    connect(grp, &QParallelAnimationGroup::finished, this, [onFinished] {
        if (onFinished) onFinished();
    });
    grp->start(QAbstractAnimation::DeleteWhenStopped);
}

void WinWindow::animateMinimizeTo(const QRect &taskbarRect)
{
    if (!isVisible())
        return;
    hideSnapFlyout();
    m_preMinimizeGeom = geometry();

    const QRect target = taskbarRect.isValid()
        ? QRect(taskbarRect.center().x() - 60, taskbarRect.top() - 10, 120, 40)
        : QRect(x() + width() / 2 - 60, y() + height(), 120, 40);

    auto *eff = new QGraphicsOpacityEffect(this);
    eff->setOpacity(1.0);
    setGraphicsEffect(eff);

    auto *grp = new QParallelAnimationGroup(this);
    auto *gAnim = new QPropertyAnimation(this, "geometry", grp);
    gAnim->setDuration(175);
    gAnim->setEasingCurve(QEasingCurve::InCubic);
    gAnim->setStartValue(m_preMinimizeGeom);
    gAnim->setEndValue(target);

    auto *oAnim = new QPropertyAnimation(eff, "opacity", grp);
    oAnim->setDuration(160);
    oAnim->setEasingCurve(QEasingCurve::InCubic);
    oAnim->setStartValue(1.0);
    oAnim->setEndValue(0.0);

    grp->addAnimation(gAnim);
    grp->addAnimation(oAnim);
    connect(grp, &QParallelAnimationGroup::finished, this, [this] {
        hide();
        setGraphicsEffect(nullptr);
        if (m_preMinimizeGeom.isValid())
            setGeometry(m_preMinimizeGeom);
    });
    grp->start(QAbstractAnimation::DeleteWhenStopped);
}

void WinWindow::animateRestoreFrom(const QRect &taskbarRect)
{
    const QRect finalGeom = m_preMinimizeGeom.isValid() ? m_preMinimizeGeom : geometry();
    const QRect startGeom = taskbarRect.isValid()
        ? QRect(taskbarRect.center().x() - 60, taskbarRect.top() - 10, 120, 40)
        : QRect(finalGeom.center().x() - 60, finalGeom.bottom(), 120, 40);

    auto *eff = new QGraphicsOpacityEffect(this);
    eff->setOpacity(0.0);
    setGraphicsEffect(eff);
    setGeometry(startGeom);
    show();
    raise();

    auto *grp = new QParallelAnimationGroup(this);
    auto *gAnim = new QPropertyAnimation(this, "geometry", grp);
    gAnim->setDuration(185);
    gAnim->setEasingCurve(QEasingCurve::OutCubic);
    gAnim->setStartValue(startGeom);
    gAnim->setEndValue(finalGeom);

    auto *oAnim = new QPropertyAnimation(eff, "opacity", grp);
    oAnim->setDuration(170);
    oAnim->setEasingCurve(QEasingCurve::OutCubic);
    oAnim->setStartValue(0.0);
    oAnim->setEndValue(1.0);

    grp->addAnimation(gAnim);
    grp->addAnimation(oAnim);
    connect(grp, &QParallelAnimationGroup::finished, this, [this] {
        setGraphicsEffect(nullptr);
        syncElevationShadow();
    });
    grp->start(QAbstractAnimation::DeleteWhenStopped);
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
    if (m_standalone && e->button() == Qt::LeftButton && windowHandle()) {
        const int edges = hitTestEdges(e->pos());
        if (edges != EdgeNone) {
            Qt::Edges qe;
            if (edges & EdgeLeft) qe |= Qt::LeftEdge;
            if (edges & EdgeRight) qe |= Qt::RightEdge;
            if (edges & EdgeTop) qe |= Qt::TopEdge;
            if (edges & EdgeBottom) qe |= Qt::BottomEdge;
            windowHandle()->startSystemResize(qe);
            e->accept();
            return;
        }
        if (m_titleBar->geometry().contains(e->pos())) {
            // Hand over to the WM only once the mouse really moves: a WM move grab
            // would swallow the second click of a double-click (maximize).
            m_pendingSystemMove = true;
            m_dragOffset = e->pos();
            e->accept();
            return;
        }
    }
    if (!m_standalone && e->button() == Qt::RightButton && m_titleBar->geometry().contains(e->pos())) {
        QMenu menu(this);
        auto *pipAct = menu.addAction("Picture-in-Picture (PiP)");
        pipAct->setCheckable(true);
        pipAct->setChecked(m_pipMode);
        connect(pipAct, &QAction::triggered, this, [this] { togglePictureInPicture(m_workArea); });

        auto *stickyAct = menu.addAction("Dit venster op alle bureaubladen tonen");
        stickyAct->setCheckable(true);
        stickyAct->setChecked(m_onAllDesktops);
        connect(stickyAct, &QAction::triggered, this, [this] { emit allDesktopsToggled(m_id); });

        menu.addAction("Samenvoegen als tabblad...", this, [this] { emit tabMergeRequested(m_id); });
        menu.exec(e->globalPosition().toPoint());
        e->accept();
        return;
    }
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
            m_lastDragX = mapToParent(e->pos()).x();
            m_lastShakeDir = 0;
            m_shakeReversals = 0;
            m_shakeTimer.restart();
            e->accept();
            return;
        }
    }
    QWidget::mousePressEvent(e);
}

void WinWindow::mouseMoveEvent(QMouseEvent *e)
{
    if (m_pendingSystemMove) {
        if ((e->buttons() & Qt::LeftButton)
            && (e->pos() - m_dragOffset).manhattanLength() >= QApplication::startDragDistance()) {
            m_pendingSystemMove = false;
            if (windowHandle())
                windowHandle()->startSystemMove();
        }
        e->accept();
        return;
    }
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
        if (m_snapZone != SnapNone) {
            m_snapZone = SnapNone;
            applyStyle();
            update();
        }
        const QPoint parentPos = mapToParent(e->pos());
        QPoint next = parentPos - m_dragOffset;
        if (m_workArea.isValid()) {
            next.setY(qBound(0, next.y(), m_workArea.height() - m_titleBar->height()));
        }
        move(next);

        // Aero Shake detection: 3 rapid horizontal reversals within 650ms
        const int dx = parentPos.x() - m_lastDragX;
        if (qAbs(dx) >= 20) {
            const int dir = dx > 0 ? 1 : -1;
            if (m_shakeTimer.elapsed() > 650) {
                m_shakeReversals = 0;
                m_shakeTimer.restart();
            }
            if (m_lastShakeDir != 0 && dir != m_lastShakeDir) {
                ++m_shakeReversals;
                m_shakeTimer.restart();
                if (m_shakeReversals >= 3) {
                    m_shakeReversals = 0;
                    m_lastShakeDir = 0;
                    emit aeroShakeTriggered(m_id);
                }
            }
            m_lastShakeDir = dir;
            m_lastDragX = parentPos.x();
        }

        emit dragMoved(m_id, parentPos);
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
        bool handled = false;
        emit dragFinished(m_id, parentPos, &handled);
        if (!handled) {
            if (parentPos.x() <= 10)
                snapTo(SnapLeft);
            else if (parentPos.x() >= m_workArea.width() - 10)
                snapTo(SnapRight);
            else if (parentPos.y() <= 4 && !m_maximized)
                toggleMaximize();
        }
    }
    m_dragging = false;
    m_pendingSystemMove = false;
    m_resizeEdges = EdgeNone;
    QWidget::mouseReleaseEvent(e);
}

void WinWindow::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_titleBar->geometry().contains(e->pos())) {
        m_pendingSystemMove = false;
        toggleMaximize();
        e->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(e);
}

void WinWindow::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (!m_standalone)
        return;
    if (e->type() == QEvent::WindowStateChange) {
        m_maximized = isMaximized();
        m_maxBtn->setText(m_maximized ? "❐" : "□");
        applyStyle();
        update();
    } else if (e->type() == QEvent::ActivationChange) {
        setActive(isActiveWindow());
    }
}

void WinWindow::closeEvent(QCloseEvent *e)
{
    // Give the app a chance to refuse (e.g. unsaved changes) before the process window closes
    if (m_standalone && m_content && !m_content->close()) {
        e->ignore();
        return;
    }
    QWidget::closeEvent(e);
}

void WinWindow::rememberFocus()
{
    QWidget *fw = QApplication::focusWidget();
    if (fw && fw != this && isAncestorOf(fw) && !(m_titleBar && m_titleBar->isAncestorOf(fw)))
        m_lastFocus = fw;
}

void WinWindow::focusContent()
{
    auto usable = [this](QWidget *w) {
        return w && w->isEnabled() && w->isVisibleTo(this) && w->focusPolicy() != Qt::NoFocus
            && !(m_titleBar && m_titleBar->isAncestorOf(w));
    };
    QWidget *target = usable(m_lastFocus.data()) ? m_lastFocus.data() : nullptr;
    QWidget *scope = m_content;
    if (m_tabContainer && m_tabContainer->currentWidget())
        scope = m_tabContainer->currentWidget();
    if (!target && scope) {
        const auto kids = scope->findChildren<QWidget *>();
        // 1. Prefer an editable text input (Notepad editor, search/address boxes, terminal input)
        for (QWidget *w : kids) {
            if (!usable(w)) continue;
            if (auto *pe = qobject_cast<QPlainTextEdit *>(w)) { if (!pe->isReadOnly()) { target = w; break; } }
            else if (auto *te = qobject_cast<QTextEdit *>(w)) { if (!te->isReadOnly()) { target = w; break; } }
            else if (auto *le = qobject_cast<QLineEdit *>(w)) { if (!le->isReadOnly()) { target = w; break; } }
        }
        // 2. Otherwise the first tab-focusable widget
        if (!target) {
            for (QWidget *w : kids) {
                if (usable(w) && (w->focusPolicy() & Qt::TabFocus)) { target = w; break; }
            }
        }
        if (!target)
            target = scope;
    }
    if (target)
        target->setFocus(Qt::ActiveWindowFocusReason);
}
