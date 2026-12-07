#include "uxoobe.h"
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

namespace UxOobe {

// ============================================================================
// Section 18: UX-Polish
// ============================================================================
QString generateOverlayScrollbarQss(bool dark)
{
    const QString handle = dark ? "rgba(255,255,255,90)" : "rgba(0,0,0,70)";
    const QString hover  = dark ? "rgba(255,255,255,150)" : "rgba(0,0,0,120)";
    return QString(
        "QScrollBar:vertical { background: transparent; width: 6px; margin: 2px; }"
        "QScrollBar:vertical:hover { width: 10px; }"
        "QScrollBar::handle:vertical { background: %1; border-radius: 3px; min-height: 28px; }"
        "QScrollBar::handle:vertical:hover { background: %2; border-radius: 5px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }").arg(handle, hover);
}

QString generateFreedesktopIconThemeIndex()
{
    return "[Icon Theme]\n"
           "Name=Arento Fluent Icons\n"
           "Comment=Eigen open-source SVG-icoonthema (500+ iconen) voor Arento OS\n"
           "Inherits=Papirus,hicolor\n"
           "Directories=scalable/places,scalable/mimetypes,scalable/devices,scalable/actions\n\n"
           "[scalable/places]\nSize=48\nType=Scalable\nMinSize=16\nMaxSize=256\n";
}

QString generateFluentCursorThemeIndex(bool dark)
{
    return QString("[Icon Theme]\nName=Arento Fluent Cursor %1\nComment=HiDPI SVG/Xcursor met vloeiende laad-spinner\n")
        .arg(dark ? "Dark" : "Light");
}

QString formatShortcutTooltip(const QString &label, const QString &shortcut)
{
    return shortcut.isEmpty() ? label : QString("%1 (%2)").arg(label, shortcut);
}

QList<ThemePack> builtinThemePacks()
{
    return {
        {"arento_bloom",    "Arento Bloom (Standaard)", "#0067c0", false, "bloom_light.png",    "bloom_dark.png",    "fluent_soft", "Arento-Light"},
        {"arento_midnight", "Arento Midnight",          "#60cdff", true,  "midnight_light.png", "midnight_dark.png", "fluent_deep", "Arento-Dark"},
        {"arento_emerald",  "Noorderlicht Smaragd",     "#10b981", true,  "aurora_light.png",   "aurora_dark.png",   "fluent_soft", "Arento-Dark"},
        {"arento_sunset",   "Zonsondergang Koper",      "#ea580c", false, "sunset_light.png",   "sunset_dark.png",   "fluent_warm", "Arento-Light"}
    };
}

void applyThemePack(const ThemePack &pack)
{
    QSettings s("Arento", "ArentoOS");
    s.setValue("ui/themePack", pack.id);
    s.setValue("ui/accent", pack.accentHex);
    s.setValue("ui/darkMode", pack.darkMode);
    s.setValue("ui/soundSet", pack.soundSet);
    s.setValue("ui/cursorTheme", pack.cursorTheme);
}

QList<DynamicWallpaperItem> builtin4kWallpapers()
{
    return {
        {"wp01", "Arento Bloom 4K",       "bloom_light.png",    "bloom_dark.png"},
        {"wp02", "Noorderlicht 4K",       "aurora_light.png",   "aurora_dark.png"},
        {"wp03", "Alpen Bergtop 4K",      "alps_light.png",     "alps_dark.png"},
        {"wp04", "Noordzee Kust 4K",      "coast_light.png",    "coast_dark.png"},
        {"wp05", "Ardennen Bos 4K",       "forest_light.png",   "forest_dark.png"},
        {"wp06", "Minimal Glass 4K",      "glass_light.png",    "glass_dark.png"},
        {"wp07", "Duinen Goud 4K",        "dunes_light.png",    "dunes_dark.png"},
        {"wp08", "Sterrenhemel 4K",       "cosmos_light.png",   "cosmos_dark.png"},
        {"wp09", "Architectuur Licht 4K", "arch_light.png",     "arch_dark.png"},
        {"wp10", "Abstract Golven 4K",    "waves_light.png",    "waves_dark.png"}
    };
}

QString selectWallpaperForHour(const DynamicWallpaperItem &wp, int currentHour)
{
    const bool isDay = (currentHour >= 7 && currentHour < 20);
    return isDay ? wp.lightPath : wp.darkPath;
}

ShimmerSkeletonWidget::ShimmerSkeletonWidget(int rows, QWidget *parent)
    : QWidget(parent), m_rows(qBound(1, rows, 12))
{
    setMinimumHeight(m_rows * 26 + 12);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        m_phase = (m_phase + 14) % qMax(100, width() + 120);
        update();
    });
    m_timer.start(40);
}

void ShimmerSkeletonWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < m_rows; ++i) {
        const int y = 6 + i * 26;
        const int w = (i == m_rows - 1) ? (width() * 2 / 3) : (width() - 16);
        QLinearGradient grad(m_phase - 80, y, m_phase + 80, y);
        grad.setColorAt(0.0, QColor(148, 163, 184, 45));
        grad.setColorAt(0.5, QColor(226, 232, 240, 110));
        grad.setColorAt(1.0, QColor(148, 163, 184, 45));
        p.setBrush(grad);
        p.drawRoundedRect(8, y, qMax(40, w), 16, 6, 6);
    }
}

FriendlyEmptyStateWidget::FriendlyEmptyStateWidget(const QString &title, const QString &message,
                                                   const QString &recoveryButtonText,
                                                   std::function<void()> onRecover, QWidget *parent)
    : QWidget(parent)
{
    auto *vl = new QVBoxLayout(this);
    vl->setAlignment(Qt::AlignCenter);
    vl->setSpacing(8);
    auto *tLbl = new QLabel(QString("<b style='font-size:15px;'>%1</b>").arg(title.toHtmlEscaped()), this);
    tLbl->setAlignment(Qt::AlignCenter);
    auto *mLbl = new QLabel(message, this);
    mLbl->setWordWrap(true);
    mLbl->setAlignment(Qt::AlignCenter);
    mLbl->setStyleSheet("color: #71717a; font-size: 12px;");
    vl->addWidget(tLbl);
    vl->addWidget(mLbl);
    if (!recoveryButtonText.isEmpty()) {
        auto *btn = new QPushButton(recoveryButtonText, this);
        btn->setObjectName("actionBtn");
        connect(btn, &QPushButton::clicked, this, [fn = std::move(onRecover)] { if (fn) fn(); });
        vl->addWidget(btn, 0, Qt::AlignCenter);
    }
}

// ============================================================================
// Section 19: Installatie, Boot & OOBE
// ============================================================================
QString generateCalamaresBrandingDesc()
{
    return "componentName: arento-os\n"
           "welcomeStyleCalamares: false\n"
           "strings:\n"
           "  productName: Arento OS\n"
           "  shortProductName: Arento\n"
           "  version: 2026 (Debian 13 Trixie)\n"
           "images:\n"
           "  productLogo: arento-logo.svg\n"
           "  productIcon: arento-icon.svg\n"
           "slideshowAPI: 2\n"
           "qmlSearch: both\n";
}

QStringList windows11BitLockerDualBootChecklist()
{
    return {
        "1. Schakel BitLocker tijdelijk uit of noteer de 48-cijferige BitLocker-herstelsleutel in Windows 11.",
        "2. Schakel Snel opstarten (Fast Startup) uit in Windows Energiebeheer zodat NTFS schoon wordt afgesloten.",
        "3. Maak via Schijfbeheer vrije schijfruimte vrij en laat de gedeelde UEFI EFI-partitie (ESP) intact.",
        "4. Arento OS installeert GRUB op UEFI en detecteert Windows Boot Manager automatisch (os-prober)."
    };
}

QStringList oemOobeRequiredSteps()
{
    return {"Taal", "Toetsenbord", "Wi-Fi", "Gebruikersaccount", "PIN & Vingerafdruk",
            "Thema (Licht/Donker)", "Privacykeuzes", "LUKS2-herstelsleutel"};
}

QString generateFlickerFreeGrubPlymouthConfig()
{
    return "GRUB_TIMEOUT=0\n"
           "GRUB_TIMEOUT_STYLE=hidden\n"
           "GRUB_CMDLINE_LINUX_DEFAULT=\"quiet splash loglevel=3 rd.udev.log_level=3 vt.global_cursor_default=0\"\n"
           "GRUB_GFXPAYLOAD_LINUX=keep\n";
}

LiveIsoBuildProfile debian13LiveIsoProfile(const QString &arch)
{
    return {"trixie", (arch == "arm64" || arch == "aarch64") ? "arm64" : "amd64",
            "6.12+", "25", "1.4", "6.8+", "10"};
}

QStringList supportedArm64Targets()
{
    return {"Raspberry Pi 5 (aarch64)", "Apple Silicon (Asahi Linux ARM64)", "Qualcomm Snapdragon X Laptops (ARM64)"};
}

} // namespace UxOobe
