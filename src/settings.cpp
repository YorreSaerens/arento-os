#include "settings.h"
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QListWidget>
#include <QStackedWidget>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QFileDialog>
#include <QSettings>
#include <QSysInfo>
#include <QThread>
#include <QFile>
#include <QTextStream>
#include <QGuiApplication>
#include <QScreen>
#include <QProcess>
#include <QStandardPaths>

namespace {
QString readTotalRam()
{
    QFile f("/proc/meminfo");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return "Onbekend";
    const QString content = QString::fromUtf8(f.readAll());
    for (const QString &line : content.split('\n')) {
        if (line.startsWith("MemTotal:")) {
            const auto parts = line.simplified().split(' ');
            if (parts.size() >= 2) {
                const double gb = parts[1].toDouble() / (1024.0 * 1024.0);
                return QString("%1 GB").arg(gb, 0, 'f', 1);
            }
        }
    }
    return "Onbekend";
}

QWidget *makeCard(const QString &title, const QString &value, QWidget *parent)
{
    auto *card = new QWidget(parent);
    card->setObjectName("card");
    auto *l = new QHBoxLayout(card);
    l->setContentsMargins(16, 12, 16, 12);
    auto *t = new QLabel(title, card);
    t->setStyleSheet("color: #52525b; font-size: 13px; background: transparent;");
    auto *v = new QLabel(value, card);
    v->setStyleSheet("color: #1a1a1a; font-size: 13px; font-weight: bold; background: transparent;");
    l->addWidget(t);
    l->addStretch();
    l->addWidget(v);
    return card;
}
} // namespace

SettingsApp::SettingsApp(QWidget *parent)
    : QWidget(parent)
    , m_nav(new QListWidget(this))
    , m_pages(new QStackedWidget(this))
{
    setWindowTitle("Instellingen");
    setStyleSheet(
        "SettingsApp { background: #f3f3f3; }"
        "QWidget { color: #1a1a1a; }"
        "QWidget#card { background: #ffffff; border: 1px solid #e5e5e5; border-radius: 8px; }"
        "QPushButton#actionBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 8px 16px; font-size: 13px; }"
        "QPushButton#actionBtn:hover { background: #1975c5; }"
        "QPushButton#secondaryBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d4; border-radius: 6px; padding: 8px 16px; font-size: 13px; }"
        "QPushButton#secondaryBtn:hover { background: #f0f0f0; }");

    m_nav->setFixedWidth(220);
    m_nav->addItems({"Startpagina", "Systeem", "Persoonlijke instellingen", "Beeldscherm & Geluid", "Over Arento OS"});

    m_pages->addWidget(createHomePage());
    m_pages->addWidget(createSystemPage());
    m_pages->addWidget(createPersonalizationPage());
    m_pages->addWidget(createDisplaySoundPage());
    m_pages->addWidget(createAboutPage());

    auto *leftCol = new QWidget(this);
    leftCol->setFixedWidth(230);
    leftCol->setStyleSheet("background: #f3f3f3; border-right: 1px solid #e5e5e5;");
    auto *ll = new QVBoxLayout(leftCol);
    ll->setContentsMargins(10, 14, 10, 10);
    ll->setSpacing(10);

    auto *userRow = new QHBoxLayout;
    auto *av = new QLabel("A", leftCol);
    av->setFixedSize(36, 36);
    av->setAlignment(Qt::AlignCenter);
    av->setStyleSheet("background: #e5e5e5; color: #1a1a1a; border-radius: 18px; font-weight: bold; font-size: 15px; border: none;");
    auto *ut = new QLabel("<b>Arento</b><br><span style='color:#666666;font-size:11px;'>Lokaal account</span>", leftCol);
    ut->setStyleSheet("border: none; background: transparent;");
    userRow->addWidget(av);
    userRow->addSpacing(8);
    userRow->addWidget(ut, 1);
    ll->addLayout(userRow);
    m_nav->setStyleSheet("QListWidget { background: transparent; border: none; outline: none; }"
                         "QListWidget::item { padding: 9px 12px; border-radius: 6px; margin-bottom: 3px; font-size: 13px; color: #1a1a1a; }"
                         "QListWidget::item:selected { background: #e8e8e8; color: #1a1a1a; border-left: 3px solid #0067c0; font-weight: bold; }"
                         "QListWidget::item:hover:!selected { background: rgba(0,0,0,8); }");
    ll->addWidget(m_nav, 1);

    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(leftCol);
    root->addWidget(m_pages, 1);

    connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    m_nav->setCurrentRow(0);
}

QWidget *SettingsApp::createHomePage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(28, 24, 28, 24);
    layout->setSpacing(14);

    auto *heading = new QLabel("Startpagina", page);
    heading->setStyleSheet("font-size: 24px; font-weight: bold;");
    layout->addWidget(heading);

    // Top summary bar: PC name + Wi-Fi + Updates (just like Windows 11 Startpagina)
    auto *topRow = new QHBoxLayout;
    topRow->setSpacing(16);
    auto *pcInfo = new QLabel(QString("<b style='font-size:15px;'>%1</b><br><span style='color:#9ca3af;'>Arento OS • 100% gratis geactiveerd</span>").arg(QSysInfo::machineHostName()), page);
    auto *wifiInfo = new QLabel("<b>Netwerk</b><br><span style='color:#4ade80;'>Verbonden</span>", page);
    auto *updInfo = new QLabel("<b>Systeemupdates</b><br><span style='color:#9ca3af;'>Up-to-date</span>", page);
    topRow->addWidget(pcInfo, 2);
    topRow->addWidget(wifiInfo, 1);
    topRow->addWidget(updInfo, 1);
    layout->addLayout(topRow);

    auto *recCard = new QWidget(page);
    recCard->setObjectName("card");
    auto *rl = new QVBoxLayout(recCard);
    rl->setContentsMargins(16, 14, 16, 14);
    rl->setSpacing(8);
    rl->addWidget(new QLabel("<b style='font-size:14px;'>Aanbevolen instellingen</b>", recCard));
    struct Shortcut { const char *label; int tab; };
    const Shortcut scs[] = {
        {"Persoonlijke instellingen && achtergrond   \u203A", 2},
        {"Beeldscherm && Geluid   \u203A", 3},
        {"Systeeminformatie (CPU, RAM, Kernel)   \u203A", 1},
    };
    for (const auto &sc : scs) {
        auto *b = new QPushButton(sc.label, recCard);
        b->setStyleSheet("QPushButton { background: #f9f9f9; color: #1a1a1a; border: 1px solid #ececec; border-radius: 6px; padding: 10px 14px; text-align: left; font-size: 13px; }"
                         "QPushButton:hover { background: #efefef; }");
        const int tab = sc.tab;
        connect(b, &QPushButton::clicked, this, [this, tab] { m_nav->setCurrentRow(tab); });
        rl->addWidget(b);
    }
    layout->addWidget(recCard);
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createPersonalizationPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(28, 24, 28, 24);
    layout->setSpacing(16);

    auto *heading = new QLabel("Persoonlijke instellingen", page);
    heading->setStyleSheet("font-size: 22px; font-weight: bold;");
    layout->addWidget(heading);

    auto *sub = new QLabel("Kies een bureaubladkleur", page);
    sub->setStyleSheet("color: #bbbbbb; font-size: 13px;");
    layout->addWidget(sub);

    struct Swatch { const char *name; const char *hex; };
    const Swatch swatches[] = {
        {"Windows Blauw", "#0b5cad"},
        {"Nachtblauw",    "#101828"},
        {"Bosgroen",      "#14453d"},
        {"Dieppaars",     "#3b1d5e"},
        {"Antraciet",     "#24292f"},
        {"Bordeaux",      "#5c1a24"},
    };

    auto *grid = new QGridLayout;
    grid->setSpacing(12);
    int idx = 0;
    for (const auto &s : swatches) {
        auto *btn = new QPushButton(s.name, page);
        btn->setFixedHeight(56);
        btn->setStyleSheet(QString(
            "QPushButton { background-color: %1; color: white; border: 2px solid #444; border-radius: 8px; font-size: 13px; font-weight: bold; }"
            "QPushButton:hover { border: 2px solid #4cc2ff; }").arg(s.hex));
        const QString hex = s.hex;
        connect(btn, &QPushButton::clicked, this, [this, hex] {
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("desktop/color", hex);
            cfg.remove("desktop/wallpaper");
            emit backgroundColorChanged(hex);
        });
        grid->addWidget(btn, idx / 3, idx % 3);
        ++idx;
    }
    layout->addLayout(grid);

    auto *wpRow = new QHBoxLayout;
    auto *resetBloom = new QPushButton("Standaard Bloom-wallpaper", page);
    resetBloom->setObjectName("secondaryBtn");
    connect(resetBloom, &QPushButton::clicked, this, [this] {
        const QString def = "/usr/local/share/arento/wallpaper.jpg";
        QSettings cfg("Arento", "ArentoOS");
        cfg.remove("desktop/color");
        cfg.setValue("desktop/wallpaper", def);
        emit wallpaperChanged(def);
    });
    auto *chooseWp = new QPushButton("Eigen afbeelding kiezen...", page);
    chooseWp->setObjectName("actionBtn");
    connect(chooseWp, &QPushButton::clicked, this, [this] {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        const QString path = QFileDialog::getOpenFileName(
            this, "Kies een afbeelding", dir, "Afbeeldingen (*.png *.jpg *.jpeg *.bmp *.webp)");
        if (!path.isEmpty()) {
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("desktop/wallpaper", path);
            emit wallpaperChanged(path);
        }
    });
    wpRow->addWidget(resetBloom);
    wpRow->addWidget(chooseWp);
    wpRow->addStretch();
    layout->addLayout(wpRow);

    auto *themeLbl = new QLabel("Kleurmodus (Taakbalk & Thema)", page);
    themeLbl->setStyleSheet("color: #52525b; font-size: 13px; margin-top: 8px;");
    layout->addWidget(themeLbl);

    auto *themeRow = new QHBoxLayout;
    auto *lightBtn = new QPushButton("Licht (Windows 11)", page);
    lightBtn->setObjectName("secondaryBtn");
    auto *darkBtn = new QPushButton("Donker", page);
    darkBtn->setObjectName("secondaryBtn");
    connect(lightBtn, &QPushButton::clicked, this, [this] {
        QSettings cfg("Arento", "ArentoOS");
        cfg.setValue("theme/dark", false);
        emit themeChanged(false);
    });
    connect(darkBtn, &QPushButton::clicked, this, [this] {
        QSettings cfg("Arento", "ArentoOS");
        cfg.setValue("theme/dark", true);
        emit themeChanged(true);
    });
    themeRow->addWidget(lightBtn);
    themeRow->addWidget(darkBtn);
    themeRow->addStretch();
    layout->addLayout(themeRow);

    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createSystemPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(28, 24, 28, 24);
    layout->setSpacing(10);

    auto *heading = new QLabel("Systeem", page);
    heading->setStyleSheet("font-size: 22px; font-weight: bold; margin-bottom: 6px;");
    layout->addWidget(heading);

    layout->addWidget(makeCard("Apparaatnaam", QSysInfo::machineHostName(), page));
    layout->addWidget(makeCard("Besturingssysteem", "Arento OS (op Debian Linux)", page));
    layout->addWidget(makeCard("Kernel", QString("%1 %2").arg(QSysInfo::kernelType(), QSysInfo::kernelVersion()), page));
    layout->addWidget(makeCard("Architectuur", QSysInfo::currentCpuArchitecture(), page));
    layout->addWidget(makeCard("CPU-kernen", QString::number(QThread::idealThreadCount()), page));
    layout->addWidget(makeCard("Geheugen (RAM)", readTotalRam(), page));
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createDisplaySoundPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(28, 24, 28, 24);
    layout->setSpacing(14);

    auto *heading = new QLabel("Beeldscherm & Geluid", page);
    heading->setStyleSheet("font-size: 22px; font-weight: bold;");
    layout->addWidget(heading);

    QString resText = "Onbekend";
    if (auto *scr = QGuiApplication::primaryScreen()) {
        const QSize sz = scr->geometry().size();
        resText = QString("%1 x %2").arg(sz.width()).arg(sz.height());
    }
    layout->addWidget(makeCard("Schermresolutie", resText, page));

    auto *volCard = new QWidget(page);
    volCard->setObjectName("card");
    auto *vl = new QVBoxLayout(volCard);
    vl->setContentsMargins(16, 14, 16, 14);
    auto *volLabel = new QLabel("Volume: 75%", volCard);
    volLabel->setStyleSheet("color: #1a1a1a; font-size: 13px; background: transparent;");
    auto *slider = new QSlider(Qt::Horizontal, volCard);
    slider->setRange(0, 100);
    slider->setValue(75);
    connect(slider, &QSlider::valueChanged, this, [volLabel](int val) {
        volLabel->setText(QString("Volume: %1%").arg(val));
        QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@", QString("%1%").arg(val)});
    });
    auto *muteBtn = new QPushButton("Dempen aan/uit", volCard);
    muteBtn->setObjectName("secondaryBtn");
    connect(muteBtn, &QPushButton::clicked, this, [] {
        QProcess::startDetached("pactl", {"set-sink-mute", "@DEFAULT_SINK@", "toggle"});
    });
    vl->addWidget(volLabel);
    vl->addWidget(slider);
    vl->addWidget(muteBtn, 0, Qt::AlignLeft);
    layout->addWidget(volCard);

    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createAboutPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(28, 24, 28, 24);
    layout->setSpacing(10);

    auto *heading = new QLabel("Over Arento OS", page);
    heading->setStyleSheet("font-size: 22px; font-weight: bold; margin-bottom: 6px;");
    layout->addWidget(heading);

    layout->addWidget(makeCard("Versie", "0.2-alpha", page));
    layout->addWidget(makeCard("UI-framework", QString("Qt %1 (C++17)").arg(qVersion()), page));
    layout->addWidget(makeCard("Licentie", "GNU GPLv3 (altijd gratis & open source)", page));
    layout->addWidget(makeCard("Auteur", "Yorre Saerens", page));

    auto *desc = new QLabel(
        "Arento OS is een zelfgeschreven, gratis desktopomgeving bovenop Linux, "
        "ontworpen om de overstap naar een vrij besturingssysteem zonder dure licenties eenvoudig te maken.", page);
    desc->setWordWrap(true);
    desc->setStyleSheet("color: #bbbbbb; font-size: 13px; margin-top: 8px;");
    layout->addWidget(desc);
    layout->addStretch();
    return page;
}
