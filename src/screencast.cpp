#include "screencast.h"
#include "displaybackend.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QPainter>
#include <QDir>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>
#include <QSaveFile>

bool revalidateShareSource(ScreenCastSource &src, const QWidget *window)
{
    if (src.kind != ScreenCastSource::Kind::InternalWindow)
        return true;
    if (!window)
        return false;
    src.geometry = QRect(window->mapToGlobal(QPoint(0, 0)), window->size());
    return true;
}

ScreenCastPickerDialog::ScreenCastPickerDialog(const QList<ScreenCastSource> &sources, bool dark, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Scherm of venster delen (xdg-desktop-portal-wlr)");
    resize(680, 460);

    const QString bg = dark ? "#1e1e24" : "#f5f6fa";
    const QString cardBg = dark ? "#2a2a32" : "#ffffff";
    const QString fg = dark ? "#f3f3f3" : "#1a1a1a";
    const QString border = dark ? "#3f3f4a" : "#d4d4dc";

    setStyleSheet(QString(
        "QDialog { background: %1; color: %2; }"
        "QPushButton#srcCard { background: %3; border: 1px solid %4; border-radius: 10px; padding: 8px; text-align: left; color: %2; }"
        "QPushButton#srcCard:hover { border: 2px solid #ef4444; }")
        .arg(bg, fg, cardBg, border));

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(18, 16, 18, 16);
    vl->setSpacing(12);

    auto *hdr = new QLabel("<b>Kies welk scherm of venster u wilt delen</b><br>"
                           "<span style='color:#71717a;font-size:11px;'>Het gedeelde venster krijgt automatisch een rode rand ter bescherming van uw privacy.</span>", this);
    vl->addWidget(hdr);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *container = new QWidget(scroll);
    auto *grid = new QGridLayout(container);
    grid->setSpacing(12);

    int idx = 0;
    for (const auto &src : sources) {
        auto *btn = new QPushButton(container);
        btn->setObjectName("srcCard");
        btn->setMinimumSize(190, 148);
        btn->setCursor(Qt::PointingHandCursor);

        auto *bl = new QVBoxLayout(btn);
        bl->setContentsMargins(8, 8, 8, 8);
        bl->setSpacing(6);

        auto *thumb = new QLabel(btn);
        thumb->setAlignment(Qt::AlignCenter);
        thumb->setFixedHeight(92);
        thumb->setStyleSheet("background: rgba(128,128,128,24); border-radius: 6px;");
        thumb->setAttribute(Qt::WA_TransparentForMouseEvents);
        if (!src.thumbnail.isNull())
            thumb->setPixmap(src.thumbnail.scaled(170, 88, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        else
            thumb->setText(src.kind == ScreenCastSource::Kind::Screen ? "Beeldscherm" : "Venster");

        auto *lbl = new QLabel(src.title, btn);
        lbl->setStyleSheet("font-size: 12px; font-weight: 600; background: transparent;");
        lbl->setAttribute(Qt::WA_TransparentForMouseEvents);

        bl->addWidget(thumb);
        bl->addWidget(lbl);

        connect(btn, &QPushButton::clicked, this, [this, src] {
            m_selected = src;
            m_hasSelection = true;
            accept();
        });

        grid->addWidget(btn, idx / 3, idx % 3);
        ++idx;
    }

    scroll->setWidget(container);
    vl->addWidget(scroll, 1);

    auto *btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto *cancelBtn = new QPushButton("Annuleren", this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnRow->addWidget(cancelBtn);
    vl->addLayout(btnRow);
}

ScreenShareBorderOverlay::ScreenShareBorderOverlay(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                          | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    hide();

    // Separate clickable floating pill banner above all windows
    m_banner = new QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    m_banner->setAttribute(Qt::WA_TranslucentBackground, true);
    m_banner->setAttribute(Qt::WA_ShowWithoutActivating, true);
    m_banner->setObjectName("shareBanner");
    m_banner->setStyleSheet(
        "QWidget#shareBanner { background: rgba(220, 38, 38, 240); border-radius: 14px; }"
        "QLabel { color: white; font-size: 12px; font-weight: 600; background: transparent; }"
        "QPushButton { background: rgba(255,255,255,40); color: white; border: none; border-radius: 8px; padding: 3px 10px; font-size: 11px; font-weight: bold; }"
        "QPushButton:hover { background: rgba(255,255,255,70); }");
    auto *hl = new QHBoxLayout(m_banner);
    hl->setContentsMargins(12, 5, 8, 5);
    hl->setSpacing(10);
    m_bannerLbl = new QLabel("Schermdeling actief", m_banner);
    m_stopBtn = new QPushButton("Stoppen", m_banner);
    m_stopBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_stopBtn, &QPushButton::clicked, this, [this] {
        stopSharing();
        emit stopRequested();
    });
    hl->addWidget(m_bannerLbl);
    hl->addWidget(m_stopBtn);
    m_banner->hide();
}

namespace {
// Wayland clients cannot position toplevels themselves: place the window as a layer surface on
// the output holding the target. Without layer shell it falls back to a child of the desktop.
void placeOnWayland(QWidget *w, const QRect &global, bool clickThrough)
{
    QScreen *scr = QGuiApplication::screenAt(global.center());
    if (!scr) scr = QGuiApplication::primaryScreen();
    if (!scr) return;
    const bool wasVisible = w->isVisible();
    w->hide();
    w->resize(global.size());

    DisplayBackend::LayerSurfaceConfig cfg;
    cfg.role = DisplayBackend::LayerRole::Overlay;
    cfg.anchors = DisplayBackend::AnchorTop | DisplayBackend::AnchorLeft;
    cfg.exclusiveZone = -1; // margins are relative to the output, not to the work area
    cfg.keyboard = DisplayBackend::KeyboardInteractivity::None;
    cfg.scope = QStringLiteral("arento-screenshare");
    cfg.screen = scr;
    cfg.margins = ScreenCastPortal::layerMarginsFor(global, scr->geometry());

    if (DisplayBackend::configureLayerSurface(w, cfg)) {
        // configureLayerSurface() resets the window flags, so restore click-through
        if (clickThrough && w->windowHandle())
            w->windowHandle()->setFlag(Qt::WindowTransparentForInput, true);
    } else if (w->parentWidget()) {
        w->setWindowFlags(Qt::Widget);
        w->move(w->parentWidget()->mapFromGlobal(global.topLeft()));
    }
    if (wasVisible)
        w->show();
}
} // namespace

void ScreenShareBorderOverlay::startSharing(const ScreenCastSource &src)
{
    m_source = src;
    m_sharing = true;
    m_bannerLbl->setText(QString("Delen: %1").arg(src.title));
    m_banner->adjustSize();
    updateTargetGeometry(src.geometry);
    show();
    raise();
    m_banner->show();
    m_banner->raise();
}

void ScreenShareBorderOverlay::updateTargetGeometry(const QRect &rect)
{
    if (!m_sharing || !rect.isValid())
        return;
    const bool wayland = DisplayBackend::isWayland();
    if (wayland)
        placeOnWayland(this, rect, true);
    else
        setGeometry(rect);
    if (m_banner) {
        m_banner->adjustSize();
        // Clamp to the target's own screen: global coordinates need not start at (0, 0)
        QScreen *scr = QGuiApplication::screenAt(rect.center());
        const QPoint origin = scr ? scr->geometry().topLeft() : QPoint(0, 0);
        const QPoint pos(qMax(origin.x() + 8, rect.center().x() - m_banner->width() / 2),
                         qMax(origin.y() + 6, rect.top() + 6));
        if (wayland)
            placeOnWayland(m_banner, QRect(pos, m_banner->size()), false);
        else
            m_banner->move(pos);
        m_banner->raise();
    }
    update();
}

void ScreenShareBorderOverlay::stopSharing()
{
    m_sharing = false;
    hide();
    if (m_banner)
        m_banner->hide();
}

void ScreenShareBorderOverlay::paintEvent(QPaintEvent *)
{
    if (!m_sharing)
        return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    // Crisp 3px crimson-red privacy border around the shared window/screen
    p.setPen(QPen(QColor("#ef4444"), 3));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5), 6, 6);
}

namespace ScreenCastPortal {

QMargins layerMarginsFor(const QRect &global, const QRect &screenGeom)
{
    const QPoint rel = global.topLeft() - screenGeom.topLeft();
    return QMargins(rel.x(), rel.y(), 0, 0);
}

QString generatePortalWlrConfig()
{
    return QStringLiteral(
        "[screencast]\n"
        "max_fps=60\n"
        "chooser_type=simple\n"
        "chooser_cmd=/usr/local/bin/arento --screencast-picker\n");
}

bool ensurePortalWlrConfigured()
{
    const QString dir = QDir::homePath() + "/.config/xdg-desktop-portal-wlr";
    const QString cfgPath = dir + "/config";
    if (QFileInfo::exists(cfgPath))
        return true; // Never clobber an existing user-configured portal config
    QDir().mkpath(dir);
    QSaveFile f(cfgPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    f.write(generatePortalWlrConfig().toUtf8());
    return f.commit();
}

} // namespace ScreenCastPortal
