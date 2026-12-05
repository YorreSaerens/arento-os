#include "settings.h"
#include "icons.h"
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QListWidget>
#include <QStackedWidget>
#include <QScrollArea>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QProgressBar>
#include <QFileDialog>
#include <QSettings>
#include <QSysInfo>
#include <QThread>
#include <QFile>
#include <QDir>
#include <QDateTime>
#include <QGuiApplication>
#include <QScreen>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>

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

QWidget *makeInfoCard(const QString &title, const QString &value, QWidget *parent)
{
    auto *card = new QWidget(parent);
    card->setObjectName("card");
    auto *l = new QHBoxLayout(card);
    l->setContentsMargins(16, 12, 16, 12);
    auto *t = new QLabel(title, card);
    t->setStyleSheet("color: #3f3f46; font-size: 13px; background: transparent;");
    auto *v = new QLabel(value, card);
    v->setStyleSheet("color: #1a1a1a; font-size: 13px; font-weight: bold; background: transparent;");
    l->addWidget(t);
    l->addStretch();
    l->addWidget(v);
    return card;
}

QWidget *makeSettingToggleCard(const QString &title, const QString &sub, bool init, QWidget *parent, std::function<void(bool)> onChange = nullptr)
{
    auto *card = new QWidget(parent);
    card->setObjectName("card");
    auto *hl = new QHBoxLayout(card);
    hl->setContentsMargins(16, 12, 16, 12);
    auto *vl = new QVBoxLayout;
    vl->setSpacing(2);
    auto *t = new QLabel(QString("<b>%1</b>").arg(title), card);
    t->setStyleSheet("font-size: 13px; color: #1a1a1a; background: transparent;");
    auto *s = new QLabel(sub, card);
    s->setStyleSheet("font-size: 11px; color: #666666; background: transparent;");
    vl->addWidget(t);
    vl->addWidget(s);

    auto *st = new QLabel(init ? "Aan" : "Uit", card);
    st->setStyleSheet("font-size: 12px; color: #3f3f46; background: transparent;");
    auto *sw = new QPushButton(card);
    sw->setCheckable(true);
    sw->setChecked(init);
    sw->setFixedSize(44, 22);
    sw->setFocusPolicy(Qt::NoFocus);
    auto apply = [sw, st](bool on) {
        st->setText(on ? "Aan" : "Uit");
        sw->setStyleSheet(on
            ? "QPushButton { background: #0067c0; border: none; border-radius: 11px; }"
            : "QPushButton { background: #e4e4e7; border: 1px solid #8a8a93; border-radius: 11px; }");
    };
    apply(init);
    QObject::connect(sw, &QPushButton::toggled, card, [apply, onChange](bool on) {
        apply(on);
        if (onChange) onChange(on);
    });
    hl->addLayout(vl, 1);
    hl->addWidget(st);
    hl->addSpacing(8);
    hl->addWidget(sw);
    return card;
}

QLabel *makePageHeading(const QString &text, QWidget *parent)
{
    auto *h = new QLabel(text, parent);
    h->setStyleSheet("font-size: 24px; font-weight: bold; color: #1a1a1a; margin-bottom: 4px; background: transparent;");
    return h;
}
} // namespace

SettingsApp::SettingsApp(QWidget *parent)
    : QWidget(parent)
    , m_search(new QLineEdit(this))
    , m_nav(new QListWidget(this))
    , m_pages(new QStackedWidget(this))
{
    setWindowTitle("Instellingen");
    resize(1020, 650);
    setStyleSheet(
        "SettingsApp { background: #f3f3f3; }"
        "QWidget { color: #1a1a1a; }"
        "QWidget#card { background: #ffffff; border: 1px solid #e5e5e8; border-radius: 8px; }"
        "QPushButton#actionBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 8px 16px; font-size: 13px; }"
        "QPushButton#actionBtn:hover { background: #1975c5; }"
        "QPushButton#secondaryBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 8px 16px; font-size: 13px; }"
        "QPushButton#secondaryBtn:hover { background: #f0f0f4; }"
        "QProgressBar { background: #e5e5ea; border: none; border-radius: 4px; height: 8px; }"
        "QProgressBar::chunk { background: #0067c0; border-radius: 4px; }"
        "QScrollBar:vertical { background: #f3f3f3; width: 8px; }"
        "QScrollBar::handle:vertical { background: #c4c4cc; border-radius: 4px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }");

    // Top centered Windows 11 search header (matches screenshot 2!)
    auto *topBar = new QWidget(this);
    topBar->setFixedHeight(48);
    topBar->setStyleSheet("background: #f3f3f3; border-bottom: 1px solid #e5e5e8;");
    auto *tbl = new QHBoxLayout(topBar);
    tbl->setContentsMargins(16, 6, 16, 6);
    auto *backBtn = new QPushButton("\u2190  Instellingen", topBar);
    backBtn->setFocusPolicy(Qt::NoFocus);
    backBtn->setStyleSheet("QPushButton { background: transparent; border: none; color: #1a1a1a; font-size: 13px; padding: 4px 8px; border-radius: 6px; }"
                           "QPushButton:hover { background: rgba(0,0,0,10); }");
    connect(backBtn, &QPushButton::clicked, this, [this] { m_nav->setCurrentRow(0); });
    m_search->setParent(topBar);
    m_search->setFixedWidth(420);
    m_search->setPlaceholderText("Instelling zoeken");
    m_search->setStyleSheet("QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-bottom: 2px solid #0067c0; border-radius: 16px; padding: 6px 14px; font-size: 13px; }");
    tbl->addWidget(backBtn);
    tbl->addStretch();
    tbl->addWidget(m_search);
    tbl->addStretch();

    // Left sidebar with User Header + ALL 12 Windows 11 Settings sections
    auto *leftCol = new QWidget(this);
    leftCol->setFixedWidth(250);
    leftCol->setStyleSheet("background: #f3f3f3; border-right: 1px solid #e5e5e8;");
    auto *ll = new QVBoxLayout(leftCol);
    ll->setContentsMargins(12, 12, 12, 12);
    ll->setSpacing(10);

    auto *userRow = new QHBoxLayout;
    auto *av = new QLabel("A", leftCol);
    av->setFixedSize(40, 40);
    av->setAlignment(Qt::AlignCenter);
    av->setStyleSheet("background: #e2e2e8; color: #1a1a1a; border-radius: 20px; font-weight: bold; font-size: 16px; border: none;");
    auto *ut = new QLabel("<b>Arento</b><br><span style='color:#666666;font-size:11px;'>Lokaal account</span>", leftCol);
    ut->setStyleSheet("border: none; background: transparent;");
    userRow->addWidget(av);
    userRow->addSpacing(8);
    userRow->addWidget(ut, 1);
    ll->addLayout(userRow);

    struct NavItem { const char *name; QIcon icon; };
    const NavItem navItems[] = {
        {"Startpagina",                WinIcons::folder(18)},
        {"Systeem",                    WinIcons::thisPc(18)},
        {"Bluetooth en apparaten",     WinIcons::bluetooth(18, QColor("#0067c0"))},
        {"Netwerk en internet",        WinIcons::network(18, QColor("#0067c0"))},
        {"Persoonlijke instellingen",  WinIcons::weather(18)},
        {"Apps",                       WinIcons::taskView(18, QColor("#0067c0"))},
        {"Accounts",                   WinIcons::accessibility(18, QColor("#0067c0"))},
        {"Tijd en taal",               WinIcons::browser(18)},
        {"Gaming",                     WinIcons::terminal(18)},
        {"Toegankelijkheid",           WinIcons::accessibility(18, QColor("#0067c0"))},
        {"Privacy en beveiliging",     WinIcons::bell(18, QColor("#52525b"))},
        {"Arento Update",              WinIcons::settings(18)},
    };
    for (const auto &ni : navItems)
        new QListWidgetItem(ni.icon, ni.name, m_nav);

    m_nav->setIconSize(QSize(18, 18));
    m_nav->setStyleSheet("QListWidget { background: transparent; border: none; outline: none; }"
                         "QListWidget::item { padding: 8px 10px; border-radius: 6px; margin-bottom: 2px; font-size: 13px; color: #1a1a1a; }"
                         "QListWidget::item:selected { background: #e6e6eb; color: #1a1a1a; border-left: 3px solid #0067c0; font-weight: bold; }"
                         "QListWidget::item:hover:!selected { background: rgba(0,0,0,7); }");
    ll->addWidget(m_nav, 1);

    m_pages->addWidget(wrapScroll(createHomePage()));            // 0
    m_pages->addWidget(wrapScroll(createSystemPage()));          // 1
    m_pages->addWidget(wrapScroll(createBluetoothPage()));       // 2
    m_pages->addWidget(wrapScroll(createNetworkPage()));         // 3
    m_pages->addWidget(wrapScroll(createPersonalizationPage())); // 4
    m_pages->addWidget(wrapScroll(createAppsPage()));            // 5
    m_pages->addWidget(wrapScroll(createAccountsPage()));        // 6
    m_pages->addWidget(wrapScroll(createTimeLanguagePage()));    // 7
    m_pages->addWidget(wrapScroll(createGamingPage()));          // 8
    m_pages->addWidget(wrapScroll(createAccessibilityPage()));   // 9
    m_pages->addWidget(wrapScroll(createPrivacyPage()));         // 10
    m_pages->addWidget(wrapScroll(createUpdatePage()));          // 11

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(topBar);

    auto *bodyRow = new QHBoxLayout;
    bodyRow->setContentsMargins(0, 0, 0, 0);
    bodyRow->setSpacing(0);
    bodyRow->addWidget(leftCol);
    bodyRow->addWidget(m_pages, 1);
    outer->addLayout(bodyRow, 1);

    connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &t) {
        const QString q = t.trimmed().toLower();
        for (int i = 0; i < m_nav->count(); ++i) {
            auto *it = m_nav->item(i);
            it->setHidden(!q.isEmpty() && !it->text().toLower().contains(q));
        }
    });
    m_nav->setCurrentRow(0);
}

QWidget *SettingsApp::wrapScroll(QWidget *content)
{
    auto *sc = new QScrollArea(this);
    sc->setWidgetResizable(true);
    sc->setFrameShape(QFrame::NoFrame);
    sc->setStyleSheet("QScrollArea { background: #f3f3f3; }");
    sc->setWidget(content);
    return sc;
}

QWidget *SettingsApp::createHomePage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(14);
    layout->addWidget(makePageHeading("Startpagina", page));

    // Top summary bar matching screenshot 2
    auto *topRow = new QHBoxLayout;
    topRow->setSpacing(16);
    auto *thumb = new QLabel(page);
    thumb->setFixedSize(112, 68);
    thumb->setStyleSheet("background: #0b5cad; border: 3px solid #1a1a1a; border-radius: 6px;");
    if (QFile::exists("/usr/local/share/arento/wallpaper.jpg"))
        thumb->setPixmap(QPixmap("/usr/local/share/arento/wallpaper.jpg").scaled(106, 62, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));

    auto *pcInfo = new QLabel(QString("<b style='font-size:15px;'>%1</b><br><span style='color:#666;'>Arento OS v0.4-alpha • Gratis geactiveerd</span><br><span style='color:#0067c0;font-size:12px;'>Naam wijzigen</span>").arg(QSysInfo::machineHostName()), page);
    auto *wifiInfo = new QLabel("<b>Netwerk</b><br><span style='color:#16a34a;'>Verbonden</span>", page);
    auto *updInfo = new QLabel("<b>Arento Update</b><br><span style='color:#666;'>Up-to-date</span>", page);
    topRow->addWidget(thumb);
    topRow->addWidget(pcInfo, 2);
    topRow->addWidget(wifiInfo, 1);
    topRow->addWidget(updInfo, 1);
    layout->addLayout(topRow);

    auto *recCard = new QWidget(page);
    recCard->setObjectName("card");
    auto *rl = new QVBoxLayout(recCard);
    rl->setContentsMargins(16, 14, 16, 14);
    rl->setSpacing(8);
    rl->addWidget(new QLabel("<b style='font-size:14px;'>Aanbevolen instellingen</b><br><span style='color:#666;font-size:12px;'>Recente en veelgebruikte instellingen</span>", recCard));
    struct Shortcut { const char *label; int tab; };
    const Shortcut scs[] = {
        {"Geïnstalleerde apps   \u203A", 5},
        {"Persoonlijke instellingen && achtergrond   \u203A", 4},
        {"Systeem, Beeldscherm && Opslag   \u203A", 1},
        {"Arento Update   \u203A", 11},
    };
    for (const auto &sc : scs) {
        auto *b = new QPushButton(sc.label, recCard);
        b->setStyleSheet("QPushButton { background: #f9f9fb; color: #1a1a1a; border: 1px solid #ececf0; border-radius: 6px; padding: 11px 14px; text-align: left; font-size: 13px; }"
                         "QPushButton:hover { background: #efefef; }");
        const int tab = sc.tab;
        connect(b, &QPushButton::clicked, this, [this, tab] { m_nav->setCurrentRow(tab); });
        rl->addWidget(b);
    }
    layout->addWidget(recCard);
    layout->addWidget(makeInfoCard("Bluetooth-apparaten", "Apparaten beheren, toevoegen en verwijderen", page));
    layout->addWidget(makeInfoCard("Licentie & activatie", "GNU GPLv3 — Altijd gratis, geen key nodig", page));
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createSystemPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(10);
    layout->addWidget(makePageHeading("Systeem", page));

    QString resText = "Onbekend";
    if (auto *scr = QGuiApplication::primaryScreen())
        resText = QString("%1 x %2").arg(scr->geometry().width()).arg(scr->geometry().height());
    layout->addWidget(makeInfoCard("Beeldschermresolutie", resText, page));

    // Live Volume card
    auto *volCard = new QWidget(page);
    volCard->setObjectName("card");
    auto *vl = new QVBoxLayout(volCard);
    vl->setContentsMargins(16, 12, 16, 12);
    auto *vLbl = new QLabel("<b>Geluid — Volume: 75%</b>", volCard);
    auto *vSl = new QSlider(Qt::Horizontal, volCard);
    vSl->setRange(0, 100);
    vSl->setValue(75);
    connect(vSl, &QSlider::valueChanged, this, [vLbl](int v) {
        vLbl->setText(QString("<b>Geluid — Volume: %1%</b>").arg(v));
        QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@", QString("%1%").arg(v)});
    });
    vl->addWidget(vLbl);
    vl->addWidget(vSl);
    layout->addWidget(volCard);

    // Real Disk Storage card via QStorageInfo
    QStorageInfo st = QStorageInfo::root();
    const double totGb = st.bytesTotal() / (1024.0 * 1024.0 * 1024.0);
    const double usedGb = (st.bytesTotal() - st.bytesAvailable()) / (1024.0 * 1024.0 * 1024.0);
    const int pct = totGb > 0 ? int(100.0 * usedGb / totGb) : 0;
    auto *diskCard = new QWidget(page);
    diskCard->setObjectName("card");
    auto *dl = new QVBoxLayout(diskCard);
    dl->setContentsMargins(16, 12, 16, 12);
    dl->addWidget(new QLabel(QString("<b>Opslag (/)</b> — %1 GB gebruikt van %2 GB (%3%)").arg(usedGb, 0, 'f', 1).arg(totGb, 0, 'f', 1).arg(pct), diskCard));
    auto *dBar = new QProgressBar(diskCard);
    dBar->setRange(0, 100);
    dBar->setValue(pct);
    dBar->setTextVisible(false);
    dl->addWidget(dBar);
    layout->addWidget(diskCard);

    layout->addWidget(makeInfoCard("Apparaatnaam", QSysInfo::machineHostName(), page));
    layout->addWidget(makeInfoCard("Besturingssysteem", "Arento OS v0.3-alpha (Debian Linux)", page));
    layout->addWidget(makeInfoCard("Kernel", QString("%1 %2").arg(QSysInfo::kernelType(), QSysInfo::kernelVersion()), page));
    layout->addWidget(makeInfoCard("Architectuur & CPU-kernen", QString("%1 (%2 kernen)").arg(QSysInfo::currentCpuArchitecture()).arg(QThread::idealThreadCount()), page));
    layout->addWidget(makeInfoCard("Geheugen (RAM)", readTotalRam(), page));
    layout->addWidget(makeInfoCard("Auteur & Licentie", "Yorre Saerens — GNU GPLv3", page));
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createBluetoothPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(10);
    layout->addWidget(makePageHeading("Bluetooth en apparaten", page));
    layout->addWidget(makeSettingToggleCard("Bluetooth", "Draadloze apparaten detecteren en verbinden", true, page, [](bool on) {
        QProcess::startDetached("bluetoothctl", {"power", on ? "on" : "off"});
    }));
    layout->addWidget(makeInfoCard("Printers en scanners", "Standaard CUPS-afdrukservice actief", page));
    layout->addWidget(makeInfoCard("Muis", "Standaard aanwijzersnelheid en scrollen", page));
    layout->addWidget(makeInfoCard("Toetsenbord", "Belgisch (punt) / Nederlands / VS", page));
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createNetworkPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(10);
    layout->addWidget(makePageHeading("Netwerk en internet", page));
    layout->addWidget(makeInfoCard("Internetstatus", "Verbonden (NetworkManager actief)", page));
    layout->addWidget(makeSettingToggleCard("Wi-Fi", "Verbinding maken met draadloze netwerken", true, page, [](bool on) {
        QProcess::startDetached("nmcli", {"radio", "wifi", on ? "on" : "off"});
    }));
    layout->addWidget(makeSettingToggleCard("Vliegtuigstand", "Alle draadloze communicatie uitschakelen", false, page, [](bool on) {
        QProcess::startDetached("nmcli", {"radio", "all", on ? "off" : "on"});
    }));
    layout->addWidget(makeInfoCard("Ethernet", "Bekabelde verbinding", page));
    layout->addWidget(makeInfoCard("VPN & Proxy", "Geen proxy geconfigureerd", page));
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createPersonalizationPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(14);
    layout->addWidget(makePageHeading("Persoonlijke instellingen", page));

    layout->addWidget(new QLabel("<b>Achtergrondkleur of wallpaper</b>", page));
    struct Swatch { const char *name; const char *hex; };
    const Swatch swatches[] = {
        {"Arento Blauw", "#0b5cad"}, {"Nachtblauw", "#101828"}, {"Bosgroen", "#14453d"},
        {"Dieppaars",    "#3b1d5e"}, {"Antraciet",  "#24292f"}, {"Bordeaux", "#5c1a24"},
    };
    auto *grid = new QGridLayout;
    grid->setSpacing(10);
    int idx = 0;
    for (const auto &s : swatches) {
        auto *btn = new QPushButton(s.name, page);
        btn->setFixedHeight(52);
        btn->setStyleSheet(QString(
            "QPushButton { background-color: %1; color: white; border: 2px solid #d4d4d8; border-radius: 8px; font-size: 13px; font-weight: bold; }"
            "QPushButton:hover { border: 2px solid #0067c0; }").arg(s.hex));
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
        const QString path = QFileDialog::getOpenFileName(this, "Kies een afbeelding", dir, "Afbeeldingen (*.png *.jpg *.jpeg *.bmp *.webp)");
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

    layout->addWidget(new QLabel("<b>Kleurmodus (Taakbalk)</b>", page));
    auto *themeRow = new QHBoxLayout;
    auto *lightBtn = new QPushButton("Licht (standaard)", page);
    lightBtn->setObjectName("secondaryBtn");
    auto *darkBtn = new QPushButton("Donker", page);
    darkBtn->setObjectName("secondaryBtn");
    connect(lightBtn, &QPushButton::clicked, this, [this] {
        QSettings("Arento", "ArentoOS").setValue("theme/dark", false);
        emit themeChanged(false);
    });
    connect(darkBtn, &QPushButton::clicked, this, [this] {
        QSettings("Arento", "ArentoOS").setValue("theme/dark", true);
        emit themeChanged(true);
    });
    themeRow->addWidget(lightBtn);
    themeRow->addWidget(darkBtn);
    themeRow->addStretch();
    layout->addLayout(themeRow);
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createAppsPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(8);
    layout->addWidget(makePageHeading("Apps", page));
    layout->addWidget(new QLabel("<b>Geïnstalleerde desktop-apps</b>", page));

    QDir appDir("/usr/share/applications");
    const auto files = appDir.entryList({"*.desktop"}, QDir::Files, QDir::Name);
    int shown = 0;
    for (const QString &fn : files) {
        if (shown >= 12) break;
        QString name = fn;
        name.chop(8);
        layout->addWidget(makeInfoCard(name, "Geïnstalleerd", page));
        ++shown;
    }
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createAccountsPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(10);
    layout->addWidget(makePageHeading("Accounts", page));
    layout->addWidget(makeInfoCard("Gebruiker", qEnvironmentVariable("USER", "arento"), page));
    layout->addWidget(makeInfoCard("Accounttype", "Lokaal beheerdersaccount (geen cloud-account vereist)", page));
    layout->addWidget(makeInfoCard("Aanmeldingsopties", "Automatisch aanmelden ingeschakeld", page));
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createTimeLanguagePage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(10);
    layout->addWidget(makePageHeading("Tijd en taal", page));
    layout->addWidget(makeInfoCard("Huidige datum en tijd", QDateTime::currentDateTime().toString("dddd d MMMM yyyy — HH:mm"), page));
    layout->addWidget(makeInfoCard("Regio & taal", "Nederlands (België / Nederland)", page));

    auto *kbRow = new QHBoxLayout;
    for (const auto &p : QList<QPair<QString, QString>>{{"België (AZERTY)", "be"}, {"Nederland", "nl"}, {"VS Internationaal", "us"}}) {
        auto *b = new QPushButton(p.first, page);
        b->setObjectName("secondaryBtn");
        const QString code = p.second;
        connect(b, &QPushButton::clicked, this, [code] { QProcess::startDetached("setxkbmap", {code}); });
        kbRow->addWidget(b);
    }
    kbRow->addStretch();
    layout->addLayout(kbRow);
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createGamingPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(10);
    layout->addWidget(makePageHeading("Gaming", page));
    layout->addWidget(makeSettingToggleCard("Game-modus", "Optimaliseer je pc voor gaming door achtergrondactiviteit te beperken", true, page));
    layout->addWidget(makeInfoCard("Windows .exe compatibiliteit", "Wine 8.0 geïnstalleerd & actief in Verkenner", page));
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createAccessibilityPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(8);
    layout->addWidget(makePageHeading("Toegankelijkheid", page));
    layout->addWidget(makeSettingToggleCard("Vergrootglas", "Woorden en afbeeldingen op het scherm vergroten", false, page));
    layout->addWidget(makeSettingToggleCard("Verteller", "Ingebouwde schermlezer", false, page));
    layout->addWidget(makeSettingToggleCard("Kleurfilters", "Kleuren eenvoudiger onderscheiden", false, page));
    layout->addWidget(makeSettingToggleCard("Liveondertitels", "Spraak in realtime ondertitelen", false, page));
    layout->addWidget(makeSettingToggleCard("Mono-audio", "Linker- en rechterkanaal samenvoegen", false, page));
    layout->addWidget(makeSettingToggleCard("Plaktoetsen", "Toetscombinaties één voor één indrukken", false, page));
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createPrivacyPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(8);
    layout->addWidget(makePageHeading("Privacy en beveiliging", page));
    layout->addWidget(makeInfoCard("Arento-beveiliging", "Geen telemetrie, geen advertentie-ID's, 100% lokaal", page));
    layout->addWidget(makeSettingToggleCard("Locatietoegang", "Apps toestaan uw locatie te gebruiken", false, page));
    layout->addWidget(makeSettingToggleCard("Camera", "Apps toegang geven tot de camera", true, page));
    layout->addWidget(makeSettingToggleCard("Microfoon", "Apps toegang geven tot de microfoon", true, page));
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createUpdatePage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(30, 24, 30, 24);
    layout->setSpacing(12);
    layout->addWidget(makePageHeading("Arento Update", page));

    auto *statusLbl = new QLabel("<b>U bent helemaal bijgewerkt</b><br><span style='color:#666;'>Klik hieronder om op pakketupdates te controleren.</span>", page);
    auto *checkBtn = new QPushButton("Naar updates zoeken", page);
    checkBtn->setObjectName("actionBtn");
    checkBtn->setFixedWidth(200);
    connect(checkBtn, &QPushButton::clicked, this, [statusLbl] {
        statusLbl->setText("<b>Controleren op updates...</b>");
        QProcess proc;
        proc.start("apt", {"list", "--upgradable"});
        proc.waitForFinished(3000);
        const auto lines = QString::fromUtf8(proc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
        const int avail = qMax(0, lines.size() - 1);
        if (avail == 0)
            statusLbl->setText("<b>U bent helemaal bijgewerkt</b><br><span style='color:#16a34a;'>Geen openstaande updates gevonden.</span>");
        else
            statusLbl->setText(QString("<b>%1 update(s) beschikbaar</b><br><span style='color:#666;'>Voer 'sudo apt upgrade' uit in de Terminal om bij te werken.</span>").arg(avail));
    });
    layout->addWidget(statusLbl);
    layout->addWidget(checkBtn);
    layout->addWidget(makeInfoCard("Huidige versie", "Arento OS v0.4-alpha (GNU GPLv3)", page));
    layout->addStretch();
    return page;
}
