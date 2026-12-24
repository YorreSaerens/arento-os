#include "winwindow.h"
#include "windowsnap.h"
#include "icons.h"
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
#include <QPainterPath>
#include <QPaintEvent>
#include <cmath>
#include <memory>

WinWindow::WinWindow(int id, const QString &title, QWidget *content, QWidget *parent)
    : QWidget(parent)
    , m_id(id)
    , m_titleBar(new QWidget(this))
    , m_titleLabel(new QLabel(title, m_titleBar))
    , m_minBtn(new QPushButton(m_titleBar))
    , m_maxBtn(new QPushButton(m_titleBar))
    , m_closeBtn(new QPushButton(m_titleBar))
    , m_content(content)
    , m_snapHideTimer(new QTimer(this))
{
    setAttribute(Qt::WA_StyledBackground, true);
    setMinimumSize(460, 320);
    setMouseTracking(true);

    m_titleBar->setFixedHeight(kTitleBarHeight);
    m_titleBar->setObjectName("titleBar");
    m_titleLabel->setObjectName("titleLabel");
    m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);

    // 16 px app icon (hidden until the window knows its app)
    m_iconLabel = new QLabel(m_titleBar);
    m_iconLabel->setObjectName("titleIcon");
    m_iconLabel->setFixedSize(16, 16);
    m_iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_iconLabel->hide();

    // Caption buttons are painted by paintCaptionButton() (Windows 11 glyphs, red close hover)
    m_minBtn->setObjectName("winBtn");
    m_maxBtn->setObjectName("winBtn");
    m_closeBtn->setObjectName("closeBtn");
    m_minBtn->setAccessibleName("Minimaliseren");
    m_minBtn->setToolTip("Minimaliseren");
    m_maxBtn->setAccessibleName("Maximaliseren");
    m_maxBtn->setToolTip("Maximaliseren");
    m_closeBtn->setAccessibleName("Sluiten");
    m_closeBtn->setToolTip("Sluiten");
    for (auto *btn : {m_minBtn, m_maxBtn, m_closeBtn}) {
        btn->setFixedSize(kCaptionButtonWidth, kTitleBarHeight);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setAttribute(Qt::WA_Hover, true); // repaint on enter/leave
    }
    m_maxBtn->installEventFilter(this);

    auto *tbLayout = new QHBoxLayout(m_titleBar);
    tbLayout->setContentsMargins(12, 0, 0, 0);
    tbLayout->setSpacing(0);
    tbLayout->addWidget(m_iconLabel, 0, Qt::AlignVCenter);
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
    m_customTitleContent = true;
    m_titleBar->setFixedHeight(48);
    for (auto *btn : {m_minBtn, m_maxBtn, m_closeBtn})
        btn->setFixedSize(kCaptionButtonWidth, 48);
    m_titleLabel->hide();
    // Explorer tabs / the Settings header bring their own identity: no app icon in front
    m_iconLabel->hide();
    customWidget->setParent(m_titleBar);
    if (auto *hl = qobject_cast<QHBoxLayout *>(m_titleBar->layout())) {
        hl->setContentsMargins(10, 0, 0, 0);
        hl->insertWidget(0, customWidget, 1);
    }
}

void WinWindow::clearTitleBarContent()
{
    if (!m_customTitleContent)
        return;
    m_customTitleContent = false;
    if (!m_pipMode) { // picture-in-picture keeps its own compact sizes
        m_titleBar->setFixedHeight(kTitleBarHeight);
        for (auto *btn : {m_minBtn, m_maxBtn, m_closeBtn})
            btn->setFixedSize(kCaptionButtonWidth, kTitleBarHeight);
    }
    if (auto *hl = qobject_cast<QHBoxLayout *>(m_titleBar->layout()))
        hl->setContentsMargins(12, 0, 0, 0);
    m_titleLabel->show();
    applyTitleIcon(m_titleIcon); // shows the app icon again and restyles the title padding
}

void WinWindow::setTitleIcon(const QIcon &icon)
{
    m_explicitIcon = !icon.isNull();
    applyTitleIcon(icon);
}

void WinWindow::applyTitleIcon(const QIcon &icon)
{
    m_titleIcon = icon;
    const bool show = !icon.isNull() && !m_customTitleContent;
    if (show)
        m_iconLabel->setPixmap(icon.pixmap(QSize(16, 16), devicePixelRatioF()));
    else
        m_iconLabel->clear();
    m_iconLabel->setVisible(show);
    if (m_standalone && !icon.isNull())
        setWindowIcon(icon);
    applyStyle();
}

bool WinWindow::event(QEvent *e)
{
    // The shell tags every window with its app id right after creating it: use the app's
    // icon for the title bar (same mapping as Start, search and the taskbar).
    if (e->type() == QEvent::DynamicPropertyChange && !m_explicitIcon) {
        const auto *pe = static_cast<QDynamicPropertyChangeEvent *>(e);
        if (pe->propertyName() == QByteArrayLiteral("arentoAppId")) {
            const QString appId = property("arentoAppId").toString();
            if (!appId.isEmpty())
                applyTitleIcon(WinIcons::forAppId(appId, 32));
        }
    }
    return QWidget::event(e);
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
        // `arento --app=<id>` sets the app's icon as application icon: show it in the title bar
        if (!m_explicitIcon && !QApplication::windowIcon().isNull())
            applyTitleIcon(QApplication::windowIcon());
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

QColor WinWindow::titleBarColor() const
{
    // Windows 11 Mica reads as a neutral, almost untinted grey (no wallpaper colour cast).
    // Mica Alt (tabbed apps like Explorer) is a step darker in light mode / deeper in dark mode.
    const bool alt = (m_material == Acrylic::Material::MicaAlt);
    if (m_dark) {
        if (!m_active)
            return QColor(0x2b, 0x2b, 0x2b);
        return alt ? QColor(0x1c, 0x1c, 0x1c) : QColor(0x20, 0x20, 0x20);
    }
    if (!m_active)
        return QColor(0xf7, 0xf7, 0xf7);
    return alt ? QColor(0xeb, 0xeb, 0xeb) : QColor(0xf3, 0xf3, 0xf3);
}

QColor WinWindow::clientAreaColor() const
{
    // An app with a colour of its own up to the edge, such as the Terminal
    if (const QColor own = m_content ? m_content->property("arentoFrameColor").value<QColor>() : QColor(); own.isValid())
        return own;
    return m_dark ? QColor(0x27, 0x27, 0x27) : QColor(0xf9, 0xf9, 0xf9);
}

QColor WinWindow::titleTextColor() const
{
    if (m_dark)
        return m_active ? QColor(0xff, 0xff, 0xff) : QColor(0x7a, 0x7a, 0x7a);
    return m_active ? QColor(0x1a, 0x1a, 0x1a) : QColor(0x99, 0x99, 0x99);
}

void WinWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int rad = effectiveCornerRadius();
    const QRectF r(rect());
    QPainterPath shape;
    if (rad > 0)
        shape.addRoundedRect(r, rad, rad);
    else
        shape.addRect(r);

    // Client area, then the title band on top of it (same rounded outline)
    p.fillPath(shape, clientAreaColor());
    const int titleBottom = m_titleBar->geometry().bottom() + 1;
    p.save();
    p.setClipPath(shape);
    p.fillRect(QRect(0, 0, width(), titleBottom), titleBarColor());
    p.restore();

    // Hairline window border (none when maximized, like Windows 11)
    if (!m_maximized) {
        const QColor rim = m_dark ? QColor(255, 255, 255, m_active ? 28 : 18)
                                  : QColor(0, 0, 0, m_active ? 30 : 20);
        p.setPen(QPen(rim, 1.0));
        p.setBrush(Qt::NoBrush);
        const QRectF rr = r.adjusted(0.5, 0.5, -0.5, -0.5);
        if (rad > 0)
            p.drawRoundedRect(rr, rad, rad);
        else
            p.drawRect(rr);
    }
}

void WinWindow::paintCaptionButton(QPushButton *btn)
{
    QPainter p(btn);
    p.setRenderHint(QPainter::Antialiasing, true);
    const bool isClose = (btn == m_closeBtn);
    const bool hovered = btn->underMouse();
    const bool pressed = btn->isDown();
    const QRectF r(btn->rect());

    QColor bg(Qt::transparent);
    QColor ink = titleTextColor();
    if (isClose && (hovered || pressed)) {
        bg = pressed ? QColor(0xc8, 0x40, 0x31) : QColor(0xc4, 0x2b, 0x1c);
        ink = QColor(0xff, 0xff, 0xff);
    } else if (pressed) {
        bg = m_dark ? QColor(255, 255, 255, 11) : QColor(0, 0, 0, 6);
    } else if (hovered) {
        bg = m_dark ? QColor(255, 255, 255, 15) : QColor(0, 0, 0, 10);
    }
    if (hovered && !isClose && !m_active)
        ink = m_dark ? QColor(0xff, 0xff, 0xff) : QColor(0x1a, 0x1a, 0x1a);

    if (bg.alpha() > 0) {
        // The close button follows the window's rounded top-right corner
        const qreal cr = isClose ? qMax(0, effectiveCornerRadius() - 2) : 0;
        QPainterPath path;
        if (cr > 0) {
            path.moveTo(r.left(), r.top());
            path.lineTo(r.right() - cr, r.top());
            path.arcTo(QRectF(r.right() - 2 * cr, r.top(), 2 * cr, 2 * cr), 90.0, -90.0);
            path.lineTo(r.right(), r.bottom());
            path.lineTo(r.left(), r.bottom());
            path.closeSubpath();
        } else {
            path.addRect(r);
        }
        p.fillPath(path, bg);
    }

    // 10 px Windows 11 caption glyphs, 1 px strokes
    QPen pen(ink, 1.0);
    pen.setCapStyle(Qt::FlatCap);
    pen.setJoinStyle(Qt::MiterJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    const qreal cx = std::floor(r.center().x()) + 0.5;
    const qreal cy = std::floor(r.center().y()) + 0.5;
    const qreal s = 5.0;
    if (btn == m_minBtn) {
        p.drawLine(QPointF(cx - s, cy), QPointF(cx + s, cy));
    } else if (btn == m_maxBtn) {
        if (m_maximized) {
            // Restore: front square bottom-left, back square peeking out top-right
            p.drawRoundedRect(QRectF(cx - s, cy - s + 2.0, 8.0, 8.0), 1.0, 1.0);
            QPainterPath back;
            back.moveTo(cx - s + 2.0, cy - s + 2.0);
            back.lineTo(cx - s + 2.0, cy - s);
            back.lineTo(cx + s, cy - s);
            back.lineTo(cx + s, cy + s - 2.0);
            back.lineTo(cx + s - 2.0, cy + s - 2.0);
            p.drawPath(back);
        } else {
            p.drawRoundedRect(QRectF(cx - s, cy - s, 2.0 * s, 2.0 * s), 1.0, 1.0);
        }
    } else {
        p.drawLine(QPointF(cx - s, cy - s), QPointF(cx + s, cy + s));
        p.drawLine(QPointF(cx - s, cy + s), QPointF(cx + s, cy - s));
    }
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
    // Title: 12 px regular, 12 px after the app icon (dimmed when the window is inactive)
    const bool iconShown = !m_titleIcon.isNull() && !m_customTitleContent;
    setStyleSheet(QString(
        "WinWindow { background: transparent; border: none; }"
        "QWidget#titleBar { background: transparent; }"
        "QLabel#titleIcon { background: transparent; }"
        "QLabel#titleLabel { color: %1; font-size: 12px; font-weight: normal; background: transparent;"
        "  padding-left: %2px; }"
        "QPushButton#winBtn, QPushButton#closeBtn { background: transparent; border: none; }")
        .arg(titleTextColor().name(), QString::number(iconShown ? 12 : 2)));
    m_minBtn->update();
    m_maxBtn->update();
    m_closeBtn->update();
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
    const bool wasSnapped = m_snapZone != SnapNone;
    m_snapZone = SnapNone;
    QRect target;
    if (!m_maximized) {
        if (!wasSnapped || !m_normalGeometry.isValid())
            m_normalGeometry = geometry(); // a half or quarter is not the size to go back to
        m_maximized = true;
        m_maxBtn->setToolTip("Vorige grootte");
        target = m_workArea.isValid() ? m_workArea : geometry();
    } else {
        m_maximized = false;
        m_maxBtn->setToolTip("Maximaliseren");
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

void WinWindow::restoreNormal()
{
    if (m_standalone) {
        showNormal();
        return;
    }
    if (m_maximized) {
        toggleMaximize();
        return;
    }
    if (m_snapZone == SnapNone)
        return;
    hideSnapFlyout();
    m_snapZone = SnapNone;
    applyStyle();
    if (!m_normalGeometry.isValid())
        return;
    auto *anim = new QPropertyAnimation(this, "geometry", this);
    anim->setDuration(150);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    anim->setStartValue(geometry());
    anim->setEndValue(m_normalGeometry);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

QRect WinWindow::snapRectFor(SnapZone zone) const
{
    if (!m_workArea.isValid())
        return geometry();
    return zone == SnapNone ? geometry() : WindowSnap::zoneRect(m_workArea, zone);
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
    m_maxBtn->setToolTip("Maximaliseren");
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
        const int barHeight = m_customTitleContent ? 48 : kTitleBarHeight;
        m_titleBar->setFixedHeight(barHeight);
        for (auto *btn : {m_minBtn, m_maxBtn, m_closeBtn})
            btn->setFixedSize(kCaptionButtonWidth, barHeight);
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
        connect(m_tabContainer, &QTabWidget::currentChanged, this, [this](int idx) {
            if (!m_tabContainer || idx < 0)
                return;
            QWidget *cur = m_tabContainer->widget(idx);
            if (!cur || cur == m_content)
                return;
            if (m_content)
                disconnect(m_content, &QWidget::windowTitleChanged, this, &WinWindow::setTitle);
            m_content = cur;
            const QString t = m_content->windowTitle();
            setTitle(t.isEmpty() ? m_tabContainer->tabText(idx) : t);
            connect(m_content, &QWidget::windowTitleChanged, this, &WinWindow::setTitle);
        });
        connect(m_tabContainer, &QTabWidget::tabCloseRequested, this, [this](int idx) {
            if (!m_tabContainer || m_tabContainer->count() <= 1)
                return;
            QWidget *w = m_tabContainer->widget(idx);
            if (!w)
                return;
            if (!w->close())
                return;
            m_tabContainer->removeTab(idx);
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

bool WinWindow::closeHostTab(QWidget *child)
{
    if (!m_tabContainer || m_tabContainer->count() <= 1 || !child)
        return false;
    for (int i = 0; i < m_tabContainer->count(); ++i) {
        QWidget *page = m_tabContainer->widget(i);
        if (page == child || page->isAncestorOf(child)) {
            emit m_tabContainer->tabCloseRequested(i);
            return true;
        }
    }
    return false;
}

int WinWindow::tabCount() const
{
    return m_tabContainer ? m_tabContainer->count() : 1;
}

// Ends any open/restore fade: the window must always end fully opaque and repainted, also when it was
// never activated/exposed or the event loop was too busy to deliver the animation's last frame.
void WinWindow::settleOpaque()
{
    if (m_closing)
        return;
    if (qobject_cast<QGraphicsOpacityEffect *>(graphicsEffect()))
        setGraphicsEffect(nullptr);
    if (isWindow() && windowOpacity() < 1.0)
        setWindowOpacity(1.0);
    syncElevationShadow();
    update();
    if (isVisible())
        repaint();
}

// Top-level windows (standalone apps, X11 compositing) fade via windowOpacity: a QGraphicsOpacityEffect
// on a translucent top-level can leave a stale, half-transparent backing store until the next activation.
static QPropertyAnimation *makeFadeAnimation(WinWindow *w, QParallelAnimationGroup *grp, qreal from)
{
    if (w->isWindow()) {
        w->setWindowOpacity(from);
        return new QPropertyAnimation(w, "windowOpacity", grp);
    }
    auto *eff = new QGraphicsOpacityEffect(w);
    eff->setOpacity(from);
    w->setGraphicsEffect(eff);
    return new QPropertyAnimation(eff, "opacity", grp);
}

void WinWindow::animateOpen()
{
    const QRect finalGeom = geometry();
    const QRect startGeom = computeScaleRect(finalGeom, 0.96);
    const quint64 seq = ++m_animSeq;

    auto *grp = new QParallelAnimationGroup(this);
    auto *oAnim = makeFadeAnimation(this, grp, 0.0);
    setGeometry(startGeom);
    show();

    auto *gAnim = new QPropertyAnimation(this, "geometry", grp);
    gAnim->setDuration(150);
    gAnim->setEasingCurve(QEasingCurve::OutCubic);
    gAnim->setStartValue(startGeom);
    gAnim->setEndValue(finalGeom);

    oAnim->setDuration(150);
    oAnim->setEasingCurve(QEasingCurve::OutCubic);
    oAnim->setStartValue(0.0);
    oAnim->setEndValue(1.0);

    grp->addAnimation(gAnim);
    grp->addAnimation(oAnim);
    connect(grp, &QParallelAnimationGroup::finished, this, [this, seq] {
        if (seq != m_animSeq)
            return;
        ++m_animSeq; // finished normally: the safety-net timer must not snap the window back later
        settleOpaque();
    });
    grp->start(QAbstractAnimation::DeleteWhenStopped);
    // Safety net: force the final opaque state even if the last frame never arrives
    QTimer::singleShot(250, this, [this, seq, finalGeom] {
        if (seq != m_animSeq || m_closing)
            return;
        if (geometry() != finalGeom && !m_dragging && m_resizeEdges == EdgeNone && !m_maximized
            && m_snapZone == SnapNone)
            setGeometry(finalGeom);
        settleOpaque();
    });
}

void WinWindow::animateClose(std::function<void()> onFinished)
{
    if (m_closing)
        return;
    m_closing = true;
    ++m_animSeq;
    hideSnapFlyout();

    const QRect cur = geometry();
    const QRect endGeom = computeScaleRect(cur, 0.96);

    auto *grp = new QParallelAnimationGroup(this);
    auto *oAnim = makeFadeAnimation(this, grp, 1.0);
    auto *gAnim = new QPropertyAnimation(this, "geometry", grp);
    gAnim->setDuration(150);
    gAnim->setEasingCurve(QEasingCurve::InCubic);
    gAnim->setStartValue(cur);
    gAnim->setEndValue(endGeom);

    oAnim->setDuration(150);
    oAnim->setEasingCurve(QEasingCurve::InCubic);
    oAnim->setStartValue(1.0);
    oAnim->setEndValue(0.0);

    grp->addAnimation(gAnim);
    grp->addAnimation(oAnim);
    auto done = std::make_shared<bool>(false);
    auto finish = [done, onFinished] {
        if (*done)
            return;
        *done = true;
        if (onFinished) onFinished();
    };
    connect(grp, &QParallelAnimationGroup::finished, this, finish);
    grp->start(QAbstractAnimation::DeleteWhenStopped);
    // Safety net: a stalled animation must not leave a half-transparent window behind
    QTimer::singleShot(250, this, finish);
}

void WinWindow::animateMinimizeTo(const QRect &taskbarRect)
{
    if (!isVisible())
        return;
    hideSnapFlyout();
    m_preMinimizeGeom = geometry();
    const quint64 seq = ++m_animSeq;

    const QRect target = taskbarRect.isValid()
        ? QRect(taskbarRect.center().x() - 60, taskbarRect.top() - 10, 120, 40)
        : QRect(x() + width() / 2 - 60, y() + height(), 120, 40);

    auto *grp = new QParallelAnimationGroup(this);
    auto *oAnim = makeFadeAnimation(this, grp, 1.0);
    auto *gAnim = new QPropertyAnimation(this, "geometry", grp);
    gAnim->setDuration(175);
    gAnim->setEasingCurve(QEasingCurve::InCubic);
    gAnim->setStartValue(m_preMinimizeGeom);
    gAnim->setEndValue(target);

    oAnim->setDuration(160);
    oAnim->setEasingCurve(QEasingCurve::InCubic);
    oAnim->setStartValue(1.0);
    oAnim->setEndValue(0.0);

    grp->addAnimation(gAnim);
    grp->addAnimation(oAnim);
    auto finish = [this, seq] {
        if (seq != m_animSeq)
            return;
        ++m_animSeq; // run once (animation end or safety net)
        hide();
        setGraphicsEffect(nullptr);
        if (isWindow())
            setWindowOpacity(1.0);
        if (m_preMinimizeGeom.isValid())
            setGeometry(m_preMinimizeGeom);
    };
    connect(grp, &QParallelAnimationGroup::finished, this, finish);
    grp->start(QAbstractAnimation::DeleteWhenStopped);
    QTimer::singleShot(275, this, finish);
}

void WinWindow::animateRestoreFrom(const QRect &taskbarRect)
{
    const QRect finalGeom = m_preMinimizeGeom.isValid() ? m_preMinimizeGeom : geometry();
    const QRect startGeom = taskbarRect.isValid()
        ? QRect(taskbarRect.center().x() - 60, taskbarRect.top() - 10, 120, 40)
        : QRect(finalGeom.center().x() - 60, finalGeom.bottom(), 120, 40);
    const quint64 seq = ++m_animSeq;
    setProperty("arentoRestoreTarget", finalGeom); // read while the animation runs
    setProperty("arentoRestoreSeq", quint64(seq));
    auto clearTarget = [this, seq] {
        // Only the restore that set it clears it: a newer restore keeps its own target
        if (property("arentoRestoreSeq").toULongLong() == seq) {
            setProperty("arentoRestoreTarget", QVariant());
            setProperty("arentoRestoreSeq", QVariant());
        }
    };

    auto *grp = new QParallelAnimationGroup(this);
    auto *oAnim = makeFadeAnimation(this, grp, 0.0);
    setGeometry(startGeom);
    show();
    raise();

    auto *gAnim = new QPropertyAnimation(this, "geometry", grp);
    gAnim->setDuration(185);
    gAnim->setEasingCurve(QEasingCurve::OutCubic);
    gAnim->setStartValue(startGeom);
    gAnim->setEndValue(finalGeom);

    oAnim->setDuration(170);
    oAnim->setEasingCurve(QEasingCurve::OutCubic);
    oAnim->setStartValue(0.0);
    oAnim->setEndValue(1.0);

    grp->addAnimation(gAnim);
    grp->addAnimation(oAnim);
    connect(grp, &QParallelAnimationGroup::finished, this, [this, seq, clearTarget] {
        clearTarget();
        if (seq != m_animSeq)
            return;
        ++m_animSeq; // finished normally: the safety-net timer must not snap the window back later
        settleOpaque();
    });
    grp->start(QAbstractAnimation::DeleteWhenStopped);
    QTimer::singleShot(285, this, [this, seq, finalGeom, clearTarget] {
        clearTarget();
        if (seq != m_animSeq || m_closing)
            return;
        if (geometry() != finalGeom && !m_dragging && m_resizeEdges == EdgeNone)
            setGeometry(finalGeom);
        settleOpaque();
    });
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
    if (event->type() == QEvent::Paint
        && (watched == m_minBtn || watched == m_maxBtn || watched == m_closeBtn)) {
        paintCaptionButton(static_cast<QPushButton *>(watched));
        return true;
    }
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
            // Restore synchronously without animation so drag-unmaximize does not
            // fight a 150ms geometry animation and computes drag offset on the restored width.
            const double ratio = width() > 0 ? double(m_dragOffset.x()) / width() : 0.5;
            m_maximized = false;
            m_snapZone = SnapNone;
            m_maxBtn->setToolTip("Maximaliseren");
            const QSize restoredSize = m_normalGeometry.isValid() ? m_normalGeometry.size() : size();
            resize(restoredSize);
            applyStyle();
            m_dragOffset.setX(qBound(0, int(restoredSize.width() * ratio),
                                     qMax(0, restoredSize.width() - 1)));
        }
        if (m_snapZone != SnapNone) {
            m_snapZone = SnapNone;
            applyStyle();
            update();
        }
        const QPoint parentPos = mapToParent(e->pos());
        QPoint next = parentPos - m_dragOffset;
        if (m_workArea.isValid()) {
            const int maxY = qMax(m_workArea.top(), m_workArea.bottom() - m_titleBar->height() + 1);
            next.setY(qBound(m_workArea.top(), next.y(), maxY));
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
            if (parentPos.x() <= m_workArea.left() + 10)
                snapTo(SnapLeft);
            else if (parentPos.x() >= m_workArea.right() - 10)
                snapTo(SnapRight);
            else if (parentPos.y() <= m_workArea.top() + 4 && !m_maximized)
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
        m_maxBtn->setToolTip(m_maximized ? "Vorige grootte" : "Maximaliseren");
        applyStyle();
        update();
    } else if (e->type() == QEvent::ActivationChange) {
        setActive(isActiveWindow());
    }
}

bool WinWindow::canCloseAllContent()
{
    if (m_tabContainer) {
        for (int i = m_tabContainer->count() - 1; i >= 0; --i) {
            QWidget *tab = m_tabContainer->widget(i);
            if (tab && !tab->close()) {
                m_tabContainer->setCurrentIndex(i);
                return false;
            }
        }
        return true;
    }
    if (m_content && !m_content->close())
        return false;
    return true;
}

void WinWindow::closeEvent(QCloseEvent *e)
{
    // Give every app tab (or single content widget) a chance to refuse (e.g. unsaved changes)
    if (!canCloseAllContent()) {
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
    // An app may ask to hold the focus itself, so that no control shows a focus ring on opening
    if (!target && scope && scope->property("arentoFocusSelf").toBool())
        target = scope;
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
