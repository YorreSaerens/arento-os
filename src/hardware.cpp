#include "hardware.h"
#include "fluentfont.h"
#include "acrylic.h"
#include "popups.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QLabel>
#include <QPushButton>
#include <QProgressBar>
#include <QTimer>
#include <QProcess>
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QRegularExpression>

namespace Hardware {

QList<HardwareDevice> scanPciDevices()
{
    QList<HardwareDevice> out;
    QProcess p;
    p.start("lspci", {"-nnk"});
    if (!p.waitForFinished(2000))
        return out;

    const QString text = QString::fromUtf8(p.readAllStandardOutput());
    HardwareDevice cur;
    bool active = false;
    auto flush = [&] {
        if (active && !cur.category.isEmpty())
            out.append(cur);
        cur = HardwareDevice{};
        active = false;
    };

    for (const QString &rawLine : text.split('\n')) {
        if (rawLine.isEmpty()) continue;
        if (!rawLine[0].isSpace()) {
            flush();
            const QString info = rawLine.section(' ', 1);
            if (info.contains("VGA", Qt::CaseInsensitive) || info.contains("3D controller", Qt::CaseInsensitive)) {
                cur.category = "Grafische kaart (GPU)";
                cur.name = info.section(':', 1).trimmed();
                if (cur.name.contains("NVIDIA", Qt::CaseInsensitive))
                    cur.recommendedPkg = "nvidia-driver";
                else if (cur.name.contains(QRegularExpression("\\b(AMD|ATI|Radeon)\\b", QRegularExpression::CaseInsensitiveOption)))
                    cur.recommendedPkg = "firmware-amd-graphics mesa-vulkan-drivers";
                else if (cur.name.contains("Intel", Qt::CaseInsensitive))
                    cur.recommendedPkg = "mesa-vulkan-drivers intel-media-va-driver";
                active = true;
            } else if (info.contains("Network controller", Qt::CaseInsensitive) || info.contains("Ethernet controller", Qt::CaseInsensitive)) {
                cur.category = info.contains("Network", Qt::CaseInsensitive) ? "Wi-Fi adapter" : "Ethernet adapter";
                cur.name = info.section(':', 1).trimmed();
                if (cur.name.contains("Intel", Qt::CaseInsensitive))
                    cur.recommendedPkg = "firmware-iwlwifi";
                else if (cur.name.contains("Realtek", Qt::CaseInsensitive))
                    cur.recommendedPkg = "firmware-realtek";
                else if (cur.name.contains("Broadcom", Qt::CaseInsensitive))
                    cur.recommendedPkg = "firmware-brcm80211";
                active = true;
            } else if (info.contains("Audio device", Qt::CaseInsensitive) || info.contains("Multimedia audio", Qt::CaseInsensitive)) {
                cur.category = "Geluidsapparaat";
                cur.name = info.section(':', 1).trimmed();
                cur.recommendedPkg = "pipewire pipewire-audio wireplumber";
                active = true;
            }
        } else if (active) {
            const QString t = rawLine.trimmed();
            if (t.startsWith("Kernel driver in use:"))
                cur.driverInUse = t.mid(21).trimmed();
        }
    }
    flush();
    return out;
}

QStringList scanBluetoothBattery()
{
    QStringList out;
    QProcess p;
    p.start("upower", {"-d"});
    if (!p.waitForFinished(1200))
        return out;
    bool isExternalDevice = false;
    QString model;
    for (const QString &ln : QString::fromUtf8(p.readAllStandardOutput()).split('\n')) {
        if (ln.startsWith("Device:")) {
            const QString devPath = ln.mid(7).trimmed();
            // Skip internal laptop batteries, AC line power, and synthetic DisplayDevice
            isExternalDevice = !devPath.contains("battery_BAT", Qt::CaseInsensitive)
                               && !devPath.contains("line_power_", Qt::CaseInsensitive)
                               && !devPath.endsWith("DisplayDevice");
            model.clear();
            continue;
        }
        if (!isExternalDevice)
            continue;
        const QString t = ln.trimmed();
        if (t.startsWith("model:")) model = t.mid(6).trimmed();
        else if (t.startsWith("percentage:") && !model.isEmpty()) {
            out << QString("%1 — %2").arg(model, t.mid(11).trimmed());
            model.clear();
        }
    }
    return out;
}

bool hasBatteryChargeLimit()
{
    for (const QString &bat : QDir("/sys/class/power_supply").entryList({"BAT*"}, QDir::Dirs)) {
        if (QFile::exists("/sys/class/power_supply/" + bat + "/charge_control_end_threshold"))
            return true;
    }
    return false;
}

void setBatteryChargeLimit(int percent)
{
    const int clamped = qBound(20, percent, 100);
    QStringList targets;
    for (const QString &bat : QDir("/sys/class/power_supply").entryList({"BAT*"}, QDir::Dirs)) {
        const QString p = "/sys/class/power_supply/" + bat + "/charge_control_end_threshold";
        if (QFile::exists(p))
            targets << p;
    }
    if (targets.isEmpty())
        return;
    // Apply all battery thresholds in a single pkexec elevation prompt
    QStringList args = {"sh", "-c", "val=\"$1\"; shift; for f in \"$@\"; do printf '%s\\n' \"$val\" > \"$f\"; done",
                        "--", QString::number(clamped)};
    args << targets;
    QProcess::startDetached("pkexec", args);
}

} // namespace Hardware

// ============================================================================
// OsdPopup (Windows 11 Frosted Acrylic Volume / Brightness / Caps Lock HUD)
// ============================================================================
OsdPopup::OsdPopup(QWidget *parent)
    : QWidget(parent)
    , m_hideTimer(new QTimer(this))
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFixedSize(244, 54);
    hide();

    auto *hl = new QHBoxLayout(this);
    hl->setContentsMargins(16, 10, 16, 10);
    hl->setSpacing(10);

    m_icon = new QLabel(this);
    m_icon->setStyleSheet("font-size: 18px; background: transparent;");
    m_label = new QLabel(this);
    m_label->setStyleSheet("font-size: 12px; font-weight: bold; background: transparent;");
    m_bar = new QProgressBar(this);
    m_bar->setRange(0, 100);
    m_bar->setFixedHeight(6);
    m_bar->setTextVisible(false);
    m_bar->setStyleSheet("QProgressBar { background: rgba(128,128,128,60); border: none; border-radius: 3px; }"
                         "QProgressBar::chunk { background: #0067c0; border-radius: 3px; }");
    m_val = new QLabel(this);
    m_val->setFixedWidth(34);
    m_val->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_val->setStyleSheet("font-size: 12px; font-weight: bold; background: transparent;");

    hl->addWidget(m_icon);
    hl->addWidget(m_label);
    hl->addWidget(m_bar, 1);
    hl->addWidget(m_val);

    m_hideTimer->setSingleShot(true);
    m_hideTimer->setInterval(1600);
    connect(m_hideTimer, &QTimer::timeout, this, &QWidget::hide);
}

void OsdPopup::setDarkTheme(bool dark)
{
    m_dark = dark;
    const QString col = dark ? "#ffffff" : "#18181b";
    m_icon->setStyleSheet("font-size: 18px; background: transparent; color: " + col + ";");
    m_label->setStyleSheet("font-size: 12px; font-weight: bold; background: transparent; color: " + col + ";");
    m_val->setStyleSheet("font-size: 12px; font-weight: bold; background: transparent; color: " + col + ";");
    update();
}


namespace {
// Maps the legacy emoji icon text of the OSD to a Fluent glyph (Windows 11 look).
QString osdGlyphKey(const QString &iconText)
{
    if (iconText == QStringLiteral("\U0001F50A")) return QStringLiteral("volume");
    if (iconText == QStringLiteral("\U0001F509") || iconText == QStringLiteral("\U0001F508"))
        return QStringLiteral("volume_low");
    if (iconText == QStringLiteral("\U0001F507")) return QStringLiteral("volume_mute");
    if (iconText.startsWith(QChar(0x2600))) return QStringLiteral("brightness");
    return {};
}

void setOsdIcon(QLabel *label, const QString &iconText, bool dark)
{
    const QString key = osdGlyphKey(iconText);
    const QIcon ic = key.isEmpty() ? QIcon()
                                   : FluentFont::icon(key, 20, dark ? QColor("#ffffff") : QColor("#1a1a1a"));
    if (ic.isNull())
        label->setText(iconText);
    else
        label->setPixmap(ic.pixmap(20, 20));
}
} // namespace

void OsdPopup::showLevel(const QString &iconText, const QString &label, int percent, const QSize &desktopSize)
{
    setOsdIcon(m_icon, iconText, m_dark);
    m_label->setText(label);
    m_label->setVisible(!label.isEmpty());
    m_bar->setValue(qBound(0, percent, 100));
    m_bar->show();
    m_val->setText(QString::number(qBound(0, percent, 100)));
    m_val->show();
    move(PopupHost::desktopOrigin(this) + QPoint((desktopSize.width() - width()) / 2, desktopSize.height() - 122));
    PopupHost::syncPlacement(this);
    show();
    raise();
    m_hideTimer->start();
}

void OsdPopup::showState(const QString &iconText, const QString &label, const QSize &desktopSize)
{
    setOsdIcon(m_icon, iconText, m_dark);
    m_label->setText(label);
    m_label->show();
    m_bar->hide();
    m_val->hide();
    move(PopupHost::desktopOrigin(this) + QPoint((desktopSize.width() - width()) / 2, desktopSize.height() - 122));
    PopupHost::syncPlacement(this);
    show();
    raise();
    m_hideTimer->start();
}

void OsdPopup::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Acrylic::paintSurface(p, this, rect(), 12, m_dark, false);
}

// ============================================================================
// DriverManagerApp (Stuurprogrammabeheer)
// ============================================================================
DriverManagerApp::DriverManagerApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Stuurprogrammabeheer");
    resize(800, 560);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(20, 16, 20, 14);
    vl->setSpacing(12);

    auto *hdr = new QHBoxLayout();
    hdr->addWidget(new QLabel("<b style='font-size:20px;'>Stuurprogrammabeheer (Drivers)</b>", this));
    hdr->addStretch();
    auto *scanBtn = new QPushButton("Hardware opnieuw scannen", this);
    scanBtn->setFocusPolicy(Qt::NoFocus);
    connect(scanBtn, &QPushButton::clicked, this, &DriverManagerApp::refreshDevices);
    hdr->addWidget(scanBtn);
    vl->addLayout(hdr);

    auto *sub = new QLabel("Detecteert automatisch je grafische kaart (NVIDIA/AMD/Intel), Wi-Fi, audio en printers voor 1-klik stuurprogramma-installatie.", this);
    sub->setWordWrap(true);
    sub->setStyleSheet("font-size: 12px; color: #71717a;");
    vl->addWidget(sub);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_listBox = new QWidget(scroll);
    auto *lvl = new QVBoxLayout(m_listBox);
    lvl->setContentsMargins(0, 0, 0, 0);
    lvl->setSpacing(10);
    scroll->setWidget(m_listBox);
    vl->addWidget(scroll, 1);

    // Quick Hardware Stack Bundles
    auto *bundleRow = new QHBoxLayout();
    bundleRow->setSpacing(8);
    auto makeBundle = [&](const QString &title, const QString &pkgs) {
        auto *b = new QPushButton(title, this);
        b->setObjectName("primaryBtn");
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QPushButton::clicked, this, [this, title, pkgs] {
            m_status->setText("Installeren: " + title + "...");
            QProcess::startDetached("x-terminal-emulator", {"-e", "sh", "-c",
                QString("sudo apt-get update && sudo apt-get install -y %1; read -p 'Klaar. Druk op Enter...'").arg(pkgs)});
        });
        return b;
    };
    bundleRow->addWidget(makeBundle("PipeWire Audio + Bluetooth", "pipewire pipewire-audio wireplumber bluez"));
    bundleRow->addWidget(makeBundle("Driverless Printers & Scanners", "cups cups-browsed sane-utils"));
    bundleRow->addWidget(makeBundle("Firmwarepakket", "firmware-linux-free brightnessctl"));
    auto *fwBtn = new QPushButton("Firmware-updates (fwupd)", this);
    fwBtn->setFocusPolicy(Qt::NoFocus);
    connect(fwBtn, &QPushButton::clicked, this, [this] {
        m_status->setText("Firmware-updates controleren via LVFS (fwupdmgr)...");
        QProcess::startDetached("x-terminal-emulator", {"-e", "sh", "-c", "fwupdmgr refresh --force; fwupdmgr get-updates; read -p 'Druk op Enter...'"});
    });
    bundleRow->addWidget(fwBtn);
    vl->addLayout(bundleRow);

    // Secure Boot MOK check for NVIDIA kernel modules
    QProcess sb;
    sb.start("mokutil", {"--sb-state"});
    if (sb.waitForFinished(600) && QString::fromUtf8(sb.readAllStandardOutput()).contains("SecureBoot enabled", Qt::CaseInsensitive)) {
        auto *sbWarn = new QLabel("<b>Secure Boot actief:</b> Bij installatie van propriëtaire NVIDIA-drivers is een eenmalige MOK-sleutelregistratie bij herstart vereist.", this);
        sbWarn->setWordWrap(true);
        sbWarn->setStyleSheet("background: #fef3c7; color: #92400e; border: 1px solid #f59e0b; border-radius: 6px; padding: 6px 10px; font-size: 11px;");
        vl->addWidget(sbWarn);
    }

    m_status = new QLabel("Klaar.", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    refreshDevices();
    setDarkTheme(false);
}

void DriverManagerApp::refreshDevices()
{
    auto *vl = qobject_cast<QVBoxLayout *>(m_listBox->layout());
    if (!vl) return;
    while (QLayoutItem *it = vl->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }

    const auto devs = Hardware::scanPciDevices();
    for (const auto &d : devs) {
        auto *card = new QWidget(m_listBox);
        card->setObjectName("drvCard");
        auto *hl = new QHBoxLayout(card);
        hl->setContentsMargins(16, 12, 16, 12);
        hl->setSpacing(12);

        auto *info = new QVBoxLayout();
        info->setSpacing(3);
        info->addWidget(new QLabel(QString("<b>%1</b>  —  %2").arg(d.category, d.name), card));
        auto *drv = new QLabel(QString("Actief kernel-stuurprogramma: <b>%1</b>")
            .arg(d.driverInUse.isEmpty() ? "Standaard / niet geladen" : d.driverInUse), card);
        drv->setStyleSheet("font-size: 11px; color: #71717a;");
        info->addWidget(drv);
        hl->addLayout(info, 1);

        if (!d.recommendedPkg.isEmpty()) {
            auto *ib = new QPushButton("Driver installeren", card);
            ib->setObjectName("primaryBtn");
            ib->setFocusPolicy(Qt::NoFocus);
            const QString pkg = d.recommendedPkg;
            connect(ib, &QPushButton::clicked, this, [this, pkg] {
                m_status->setText("Stuurprogramma installeren: " + pkg);
                QProcess::startDetached("x-terminal-emulator", {"-e", "sh", "-c",
                    QString("sudo apt-get update && sudo apt-get install -y %1; read -p 'Klaar. Druk op Enter...'").arg(pkg)});
            });
            hl->addWidget(ib);
        } else if (!d.driverInUse.isEmpty()) {
            auto *ok = new QLabel("Geïnstalleerd", card);
            ok->setStyleSheet("background: #dcfce7; color: #15803d; border-radius: 5px; padding: 4px 10px; font-size: 11px; font-weight: bold;");
            hl->addWidget(ok);
        } else {
            auto *warn = new QLabel("Geen driver geladen", card);
            warn->setStyleSheet("background: #fef3c7; color: #b45309; border-radius: 5px; padding: 4px 10px; font-size: 11px; font-weight: bold;");
            hl->addWidget(warn);
        }
        vl->addWidget(card);
    }
    vl->addStretch();
    m_status->setText(QString("%1 PCI-hardwareapparaat/apparaten gedetecteerd.").arg(devs.size()));
}

void DriverManagerApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(dark
        ? "DriverManagerApp { background: #191919; color: #f3f3f3; } QWidget#drvCard { background: #242428; border: 1px solid #383840; border-radius: 10px; }"
          "QPushButton { background: #2d2d34; color: #f3f3f3; border: 1px solid #40404a; border-radius: 6px; padding: 6px 12px; font-size: 12px; }"
          "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; font-weight: bold; }"
        : "DriverManagerApp { background: #f3f4f6; color: #1a1a1a; } QWidget#drvCard { background: #ffffff; border: 1px solid #e2e4e9; border-radius: 10px; }"
          "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 6px 12px; font-size: 12px; }"
          "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; font-weight: bold; }");
}
