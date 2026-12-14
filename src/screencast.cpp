#include "screencast.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QPainter>
#include <QDir>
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
    : QWidget(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    hide();

    // Separate clickable floating pill banner at top-center of parent
    m_banner = new QWidget(parent);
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
    // Sources carry global geometry; as a child widget the overlay is placed in its parent's coordinates
    QRect local = rect;
    if (!isWindow() && parentWidget())
        local.moveTopLeft(parentWidget()->mapFromGlobal(rect.topLeft()));
    setGeometry(local);
    if (m_banner) {
        m_banner->adjustSize();
        m_banner->move(qMax(8, local.center().x() - m_banner->width() / 2), qMax(6, local.top() + 6));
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

QString generatePortalWlrConfig()
{
    return QStringLiteral(
        "[screencast]\n"
        "max_fps=60\n"
        "chooser_type=default\n"
        "chooser_cmd=/usr/local/bin/arento --screencast-picker\n");
}

bool ensurePortalWlrConfigured()
{
    const QString dir = QDir::homePath() + "/.config/xdg-desktop-portal-wlr";
    QDir().mkpath(dir);
    QSaveFile f(dir + "/config");
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    f.write(generatePortalWlrConfig().toUtf8());
    return f.commit();
}

} // namespace ScreenCastPortal
