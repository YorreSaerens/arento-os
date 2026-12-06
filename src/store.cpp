#include "store.h"
#include "icons.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QProgressBar>
#include <QProcess>
#include <QStyle>
#include <QStandardPaths>
#include <QAction>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QPixmap>

StoreAppV2::StoreAppV2(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Arento Store");
    resize(1040, 680);

    m_catalog = {
        {"zen", "Zen Browser", "Zen Team", "Internet", "MPL 2.0", "4,9",
         "Snelle, rustige open-source browser op Firefox-basis",
         "Zen Browser combineert het moderne design van Arc met de privacy en snelheid van Firefox. Verticale tabbladen, werkruimtes, split-view en 100% open source.",
         "#f97316", "Z", "zen-browser", "app.zen_browser.zen", "", true},

        {"onlyoffice", "ONLYOFFICE Desktop", "Ascensio System", "Kantoor", "AGPLv3", "4,8",
         "Modern Microsoft Office-alternatief (.docx, .xlsx, .pptx)",
         "Volledige kantoorsuite voor documenten, spreadsheets, presentaties en PDF-formulieren met hoge compatibiliteit voor Microsoft Office-bestanden.",
         "#ea580c", "O", "onlyoffice-desktopeditors", "org.onlyoffice.desktopeditors", "", true},

        {"localsend", "LocalSend", "Tien Do Nam", "Hulpmiddelen", "Apache 2.0", "4,9",
         "Open-source AirDrop: bestanden delen via Wi-Fi",
         "Deel foto's, video's en mappen razendsnel tussen Arento OS, Windows, macOS, Android en iPhone over je lokale netwerk — zonder cloud of account.",
         "#0d9488", "LS", "localsend_app", "org.localsend.localsend_app", "", true},

        {"kdeconnect", "KDE Connect", "KDE Community", "Hulpmiddelen", "GPLv2+", "4,8",
         "Koppel je smartphone aan je pc (meldingen & klembord)",
         "Ontvang telefoonmeldingen op je bureaublad, deel je klembord automatisch, stuur bestanden en gebruik je telefoon als touchpad of afstandsbediening.",
         "#0284c7", "KC", "kdeconnect-app", "", "kdeconnect", true},

        {"keepassxc", "KeePassXC", "KeePassXC Team", "Hulpmiddelen", "GPLv3", "4,9",
         "Veilige offline wachtwoordbeheerder",
         "Sla al je wachtwoorden versleuteld op in een lokale kluis zonder verplichte cloud. Ondersteunt auto-type, TOTP 2FA en browser-integratie.",
         "#16a34a", "KP", "keepassxc", "org.keepassxc.KeePassXC", "", false},

        {"haruna", "Haruna Mediaspeler", "George Florea Bănuș", "Media", "GPLv3", "4,8",
         "Moderne Qt-mediaspeler op basis van mpv",
         "Strakke, snelle video- en audiospeler met hardware-versnelling, ondertitels, afspeellijsten en YouTube-ondersteuning.",
         "#4f46e5", "H", "haruna", "org.kde.haruna", "", false},

        {"vlc", "VLC Mediaspeler", "VideoLAN", "Media", "GPLv2+", "4,9",
         "Speelt vrijwel elk video- en audioformaat af",
         "De bekende gratis open-source mediaspeler van VideoLAN die elk lokaal bestand, schijf en netwerkstream afspeelt zonder extra codecs.",
         "#f59e0b", "VLC", "vlc", "org.videolan.VLC", "", false},

        {"obs", "OBS Studio", "OBS Project", "Media", "GPLv2+", "4,9",
         "Scherm opnemen en livestreamen — wereldstandaard",
         "Professionele open-source software voor video-opnames en livestreaming naar YouTube, Twitch en meer met scènes, bronnen en filters.",
         "#18181b", "OBS", "obs", "com.obsproject.Studio", "", true},

        {"krita", "Krita", "KDE / Krita Foundation", "Creatief", "GPLv3", "4,9",
         "Professioneel digitaal tekenen en schilderen",
         "Krachtige teken- en schilderapp voor concept art, illustraties, strips en animatie met geavanceerde penselen en tekentablet-ondersteuning.",
         "#9333ea", "Kr", "krita", "org.kde.krita", "", false},

        {"inkscape", "Inkscape", "Inkscape Project", "Creatief", "GPLv2+", "4,8",
         "Vectorillustraties, SVG en logo-ontwerp",
         "Het toonaangevende open-source alternatief voor Adobe Illustrator voor logo's, pictogrammen, diagrammen en drukwerk.",
         "#27272a", "In", "inkscape", "org.inkscape.Inkscape", "", false},

        {"kdenlive", "Kdenlive", "KDE Community", "Creatief", "GPLv3", "4,7",
         "Krachtige video-editor met meerdere sporen",
         "Niet-lineaire video-editor met kleurcorrectie, overgangen, titels, keyframes en ondersteuning voor vrijwel elk videoformaat.",
         "#2563eb", "Kd", "kdenlive", "org.kde.kdenlive", "", false},

        {"blender", "Blender", "Blender Foundation", "Creatief", "GPLv2+", "4,9",
         "Professioneel 3D-modelleren, animatie en rendering",
         "Complete 3D-creatiesuite voor modelleren, sculpten, rigging, animatie, simulatie, Cycles-rendering en videomontage.",
         "#ea580c", "Bl", "blender", "org.blender.Blender", "", false},

        {"gimp", "GIMP", "GIMP Team", "Creatief", "GPLv3", "4,7",
         "Geavanceerde fotobewerking en retoucheren",
         "Uitgebreide open-source beeldbewerker voor fotoretouche, lagen, maskers, kleurcorrectie en plug-ins.",
         "#52525b", "G", "gimp", "org.gimp.GIMP", "", false},

        {"qbittorrent", "qBittorrent", "qBittorrent Project", "Internet", "GPLv2+", "4,9",
         "Snelle, reclamevrije open-source torrent-client",
         "Lichtgewicht torrent-client met ingebouwde zoekmachine, RSS-ondersteuning, bandbreedtelimieten en nul advertenties.",
         "#0284c7", "qB", "qbittorrent", "org.qbittorrent.qBittorrent", "", false},

        {"filezilla", "FileZilla", "Tim Kosse", "Internet", "GPLv2+", "4,6",
         "Betrouwbare FTP- en SFTP-client voor servers",
         "Beheer bestanden op externe servers en websites via FTP, FTPS en SFTP met een overzichtelijk tweepaneel-venster.",
         "#b91c1c", "FZ", "filezilla", "org.filezillaproject.Filezilla", "", false},

        {"vscodium", "VSCodium", "VSCodium Community", "Ontwikkeling", "MIT", "4,9",
         "100% open-source VS Code zonder telemetrie",
         "De volledige VS Code-ervaring gebouwd vanuit de open-source broncode zonder Microsoft-telemetrie of trackers.",
         "#0ea5e9", "VC", "codium", "com.vscodium.codium", "", true},

        {"zed", "Zed", "Zed Industries", "Ontwikkeling", "GPLv3", "4,8",
         "Razendsnelle moderne code-editor in Rust",
         "Next-generation code-editor geschreven in Rust met GPU-versnelling, razendsnelle opstarttijd en ingebouwde samenwerking.",
         "#1d4ed8", "Zd", "zed", "dev.zed.Zed", "", false},

        {"dbeaver", "DBeaver Community", "DBeaver Corp", "Ontwikkeling", "Apache 2.0", "4,8",
         "Universele database-tool voor SQL & NoSQL",
         "Verbind met PostgreSQL, MySQL, MariaDB, SQLite, SQL Server en meer met ER-diagrammen en krachtige SQL-editor.",
         "#78350f", "DB", "dbeaver", "io.dbeaver.DBeaverCommunity", "", false},

        {"bottles", "Bottles", "Bottles Devs", "Gaming", "GPLv3", "4,8",
         "Draai Windows .exe-apps en games via Wine/DXVK",
         "Beheer geïsoleerde Windows-omgevingen met 1 klik voor games en Windows-software, inclusief DXVK en VKD3D.",
         "#0369a1", "Bt", "bottles", "com.usebottles.bottles", "", true},

        {"heroic", "Heroic Games Launcher", "Heroic Team", "Gaming", "GPLv3", "4,8",
         "Open-source launcher voor Epic Games & GOG",
         "Speel je Epic Games, GOG en Amazon Games bibliotheek direct op Arento OS met Wine & Proton ondersteuning.",
         "#0f766e", "HG", "heroic", "com.heroicgameslauncher.hgl", "", false},

        {"prism", "Prism Launcher", "Prism Community", "Gaming", "GPLv3", "4,9",
         "Beste open-source Minecraft-launcher (mods & instances)",
         "Beheer meerdere Minecraft-versies en modpacks (Modrinth/CurseForge) snel en veilig. Vereist een geldig Minecraft-account.",
         "#15803d", "Pr", "prismlauncher", "org.prismlauncher.PrismLauncher", "", false},

        {"steam", "Steam", "Valve", "Gaming", "Proprietary (Flathub)", "4,9",
         "PC-games & Proton voor duizenden Windows-games",
         "Installeer Steam via Flathub en speel duizenden Windows- en Linux-games met Valve Proton.",
         "#1e3a5f", "St", "steam", "com.valvesoftware.Steam", "", false},

        {"discord", "Discord", "Discord Inc.", "Gaming", "Proprietary (Flathub)", "4,7",
         "Spraak-, video- en tekstchat voor communities",
         "Chat, bel en stream met vrienden en communities via de officiële Flathub-app.",
         "#5865f2", "Dc", "discord", "com.discordapp.Discord", "", false},
    };

    refreshInstalledCache();

    // Main outer layout: Left slim Store rail + Right top search & scrollable content
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // 1. Left Windows 11 Microsoft Store Rail (76px)
    auto *rail = new QWidget(this);
    rail->setObjectName("storeRail");
    rail->setFixedWidth(78);
    auto *rl = new QVBoxLayout(rail);
    rl->setContentsMargins(6, 14, 6, 14);
    rl->setSpacing(6);

    struct RailItem { const char *label; const char *iconKey; };
    const RailItem items[] = {
        {"Start",       "start"},
        {"Apps",        "apps"},
        {"Gaming",      "game"},
        {"Bibliotheek", "storage"},
    };
    for (int i = 0; i < 4; ++i) {
        auto *b = new QPushButton(rail);
        b->setObjectName("railBtn");
        b->setFixedHeight(58);
        b->setFocusPolicy(Qt::NoFocus);
        b->setCursor(Qt::PointingHandCursor);
        auto *bl = new QVBoxLayout(b);
        bl->setContentsMargins(2, 6, 2, 6);
        bl->setSpacing(3);
        auto *ic = new QLabel(b);
        ic->setAlignment(Qt::AlignCenter);
        ic->setPixmap(WinIcons::fluentGlyph(items[i].iconKey, 20, QColor("#0067c0")).pixmap(20, 20));
        ic->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto *tx = new QLabel(items[i].label, b);
        tx->setAlignment(Qt::AlignCenter);
        tx->setStyleSheet("font-size: 10px; background: transparent;");
        tx->setAttribute(Qt::WA_TransparentForMouseEvents);
        bl->addWidget(ic);
        bl->addWidget(tx);
        connect(b, &QPushButton::clicked, this, [this, i] { selectNav(i); });
        m_navBtns << b;
        rl->addWidget(b);
        if (i == 2) rl->addStretch();
    }

    // 2. Right area: Top Search Bar + Scrollable Page
    auto *rightWrap = new QWidget(this);
    auto *rwl = new QVBoxLayout(rightWrap);
    rwl->setContentsMargins(0, 0, 0, 0);
    rwl->setSpacing(0);

    auto *topBar = new QWidget(rightWrap);
    topBar->setObjectName("storeTopBar");
    topBar->setFixedHeight(54);
    auto *tbl = new QHBoxLayout(topBar);
    tbl->setContentsMargins(20, 8, 20, 8);
    auto *brandIcon = new QLabel(topBar);
    brandIcon->setPixmap(WinIcons::store(26).pixmap(26, 26));
    brandIcon->setStyleSheet("background: transparent;");
    auto *brand = new QLabel("<b>Arento Store</b>", topBar);
    brand->setStyleSheet("font-size: 15px; background: transparent;");
    m_search = new QLineEdit(topBar);
    m_search->setObjectName("storeSearch");
    m_search->setFixedWidth(440);
    m_search->setPlaceholderText("Zoeken naar apps, games of elk pakket op Flathub...");
    m_search->addAction(WinIcons::search(14, QColor("#5f5f5f")), QLineEdit::LeadingPosition);
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        const QString q = m_search->text().trimmed();
        if (!q.isEmpty()) showSearchPage(q);
    });
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &t) {
        const QString q = t.trimmed();
        if (q.isEmpty()) selectNav(m_activeNav);
        else showSearchPage(q);
    });

    tbl->addWidget(brandIcon);
    tbl->addSpacing(6);
    tbl->addWidget(brand);
    tbl->addStretch();
    tbl->addWidget(m_search);
    tbl->addStretch();

    m_scroll = new QScrollArea(rightWrap);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);

    rwl->addWidget(topBar);
    rwl->addWidget(m_scroll, 1);

    outer->addWidget(rail);
    outer->addWidget(rightWrap, 1);

    setDarkTheme(false);
    selectNav(0);

    // Ensure Flathub AppStream icon cache exists on fresh installs so every app gets its real logo
    const QString iconDir = QDir::homePath() + "/.local/share/flatpak/appstream/flathub/x86_64/active/icons/128x128";
    if (!QDir(iconDir).exists() && !QStandardPaths::findExecutable("flatpak").isEmpty()) {
        auto *syncProc = new QProcess(this);
        connect(syncProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, syncProc](int code, QProcess::ExitStatus) {
            syncProc->deleteLater();
            if (code == 0 && m_search->text().trimmed().isEmpty())
                selectNav(m_activeNav);
        });
        syncProc->start("flatpak", {"update", "--user", "--appstream"});
    }
}

void StoreAppV2::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(
            "StoreAppV2, QScrollArea, QWidget#storePage { background: #1c1c20; color: #f3f3f3; }"
            "QWidget#storeRail { background: #17171a; border-right: 1px solid #2b2b32; }"
            "QWidget#storeTopBar { background: #1c1c20; border-bottom: 1px solid #2b2b32; }"
            "QLineEdit#storeSearch { background: #26262c; color: #ffffff; border: 1px solid #3c3c46; border-radius: 17px; padding: 6px 14px; font-size: 13px; }"
            "QLineEdit#storeSearch:focus { border-bottom: 2px solid #60cdff; }"
            "QPushButton#railBtn { background: transparent; border: none; border-radius: 8px; color: #d4d4d8; }"
            "QPushButton#railBtn:hover { background: rgba(255,255,255,14); }"
            "QPushButton#railBtn[active='true'] { background: #2a2a32; color: #60cdff; font-weight: bold; }"
            "QPushButton#appCard { background: #26262c; border: 1px solid rgba(255,255,255,14); border-radius: 10px; text-align: left; }"
            "QPushButton#appCard:hover { background: #2f2f38; border-color: #60cdff; }"
            "QWidget#detailCard { background: #26262c; border: 1px solid rgba(255,255,255,14); border-radius: 12px; }"
            "QPushButton#catPill { background: #28282f; color: #f3f3f3; border: 1px solid #3c3c46; border-radius: 15px; padding: 6px 14px; font-size: 12px; }"
            "QPushButton#catPill[active='true'] { background: #60cdff; color: #000000; border: none; font-weight: bold; }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 7px 16px; font-size: 12px; font-weight: 600; }"
            "QPushButton#primaryBtn:hover { background: #1975c5; }"
            "QPushButton#secBtn { background: #32323a; color: #f3f3f3; border: 1px solid #454550; border-radius: 6px; padding: 7px 14px; font-size: 12px; }"
            "QPushButton#dangerBtn { background: #c42b1c; color: white; border: none; border-radius: 6px; padding: 7px 14px; font-size: 12px; font-weight: 600; }"
            "QLabel#muted { color: #a1a1aa; font-size: 11px; }"
            "QLabel#licensePill { background: rgba(96,205,255,28); color: #60cdff; border-radius: 4px; padding: 2px 6px; font-size: 10px; font-weight: bold; }");
    } else {
        setStyleSheet(
            "StoreAppV2, QScrollArea, QWidget#storePage { background: #f3f3f6; color: #1a1a1a; }"
            "QWidget#storeRail { background: #ececf0; border-right: 1px solid #dedee4; }"
            "QWidget#storeTopBar { background: #f3f3f6; border-bottom: 1px solid #e2e2e8; }"
            "QLineEdit#storeSearch { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 17px; padding: 6px 14px; font-size: 13px; }"
            "QLineEdit#storeSearch:focus { border-bottom: 2px solid #0067c0; }"
            "QPushButton#railBtn { background: transparent; border: none; border-radius: 8px; color: #3f3f46; }"
            "QPushButton#railBtn:hover { background: rgba(0,0,0,10); }"
            "QPushButton#railBtn[active='true'] { background: #ffffff; color: #0067c0; font-weight: bold; }"
            "QPushButton#appCard { background: #ffffff; border: 1px solid rgba(0,0,0,14); border-radius: 10px; text-align: left; }"
            "QPushButton#appCard:hover { background: #f8fbff; border-color: #0067c0; }"
            "QWidget#detailCard { background: #ffffff; border: 1px solid rgba(0,0,0,14); border-radius: 12px; }"
            "QPushButton#catPill { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 15px; padding: 6px 14px; font-size: 12px; }"
            "QPushButton#catPill[active='true'] { background: #0067c0; color: #ffffff; border: none; font-weight: bold; }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 7px 16px; font-size: 12px; font-weight: 600; }"
            "QPushButton#primaryBtn:hover { background: #1975c5; }"
            "QPushButton#secBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 7px 14px; font-size: 12px; }"
            "QPushButton#dangerBtn { background: #c42b1c; color: white; border: none; border-radius: 6px; padding: 7px 14px; font-size: 12px; font-weight: 600; }"
            "QLabel#muted { color: #5f5f68; font-size: 11px; }"
            "QLabel#licensePill { background: #e5f1fb; color: #0067c0; border-radius: 4px; padding: 2px 6px; font-size: 10px; font-weight: bold; }");
    }
}

void StoreAppV2::refreshInstalledCache()
{
    m_installedFlatpaks.clear();
    QProcess p;
    p.start("flatpak", {"list", "--app", "--columns=application"});
    if (p.waitForFinished(1500)) {
        for (const QString &ln : QString::fromUtf8(p.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts))
            m_installedFlatpaks.insert(ln.trimmed());
    }
}

bool StoreAppV2::isInstalled(const StoreEntry &e) const
{
    if (!e.bin.isEmpty() && !QStandardPaths::findExecutable(e.bin).isEmpty())
        return true;
    if (!e.flatpakId.isEmpty() && m_installedFlatpaks.contains(e.flatpakId))
        return true;
    return false;
}

void StoreAppV2::launchEntry(const StoreEntry &e)
{
    if (!e.flatpakId.isEmpty() && m_installedFlatpaks.contains(e.flatpakId))
        QProcess::startDetached("flatpak", {"run", e.flatpakId});
    else if (!e.bin.isEmpty())
        QProcess::startDetached(e.bin, {});
}

void StoreAppV2::installEntry(const StoreEntry &e, QProgressBar *bar, QLabel *statusLbl, QPushButton *actionBtn)
{
    if (!e.flatpakId.isEmpty()) {
        // Real in-app Flatpak installation with live progress bar — no ugly terminal!
        bar->setRange(0, 0); // indeterminate pulse
        bar->show();
        statusLbl->setText(QString("%1 downloaden en installeren via Flathub...").arg(e.name));
        actionBtn->setEnabled(false);

        auto *proc = new QProcess(this);
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, proc, e, bar, statusLbl, actionBtn](int code, QProcess::ExitStatus st) {
            bar->hide();
            actionBtn->setEnabled(true);
            refreshInstalledCache();
            if (st == QProcess::NormalExit && code == 0) {
                statusLbl->setText(QString("%1 is geïnstalleerd!").arg(e.name));
                emit toastRequested("Arento Store", QString("%1 is geïnstalleerd en klaar voor gebruik.").arg(e.name));
                showDetailPage(e);
            } else {
                statusLbl->setText("Installatie mislukt. Controleer je internetverbinding.");
            }
            proc->deleteLater();
        });
        proc->start("bash", {"-c", QString("flatpak remote-add --if-not-exists --user flathub https://dl.flathub.org/repo/flathub.flatpakrepo && flatpak install -y --user flathub %1").arg(e.flatpakId)});
    } else if (!e.aptPkg.isEmpty()) {
        statusLbl->setText(QString("%1 installeren via APT...").arg(e.name));
        emit toastRequested("Arento Store", QString("%1 installeren via APT...").arg(e.name));
        QProcess::startDetached("x-terminal-emulator", {"-e", QString("sudo apt update && sudo apt install -y %1 && echo 'Klaar!' || echo 'Mislukt'; read -p 'Druk op Enter...'").arg(e.aptPkg)});
    }
}

void StoreAppV2::uninstallEntry(const StoreEntry &e, QProgressBar *bar, QLabel *statusLbl, QPushButton *actionBtn)
{
    if (!e.flatpakId.isEmpty() && m_installedFlatpaks.contains(e.flatpakId)) {
        bar->setRange(0, 0);
        bar->show();
        statusLbl->setText(QString("%1 verwijderen...").arg(e.name));
        actionBtn->setEnabled(false);
        auto *proc = new QProcess(this);
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, proc, e, bar, statusLbl, actionBtn](int code, QProcess::ExitStatus st) {
            bar->hide();
            actionBtn->setEnabled(true);
            refreshInstalledCache();
            if (st == QProcess::NormalExit && code == 0) {
                emit toastRequested("Arento Store", QString("%1 is verwijderd.").arg(e.name));
                showDetailPage(e);
            } else {
                statusLbl->setText("Verwijderen mislukt.");
            }
            proc->deleteLater();
        });
        proc->start("flatpak", {"uninstall", "-y", "--user", e.flatpakId});
    } else if (!e.aptPkg.isEmpty()) {
        QProcess::startDetached("x-terminal-emulator", {"-e", QString("sudo apt remove -y %1; read -p 'Druk op Enter...'").arg(e.aptPkg)});
    }
}

void StoreAppV2::selectNav(int idx)
{
    m_activeNav = idx;
    for (int i = 0; i < m_navBtns.size(); ++i) {
        m_navBtns[i]->setProperty("active", i == idx);
        m_navBtns[i]->style()->unpolish(m_navBtns[i]);
        m_navBtns[i]->style()->polish(m_navBtns[i]);
    }
    refreshInstalledCache();
    if (idx == 0) showHomePage();
    else if (idx == 1) showAppsPage();
    else if (idx == 2) showGamingPage();
    else showLibraryPage();
}

void StoreAppV2::setContentWidget(QWidget *w)
{
    w->setObjectName("storePage");
    m_scroll->setWidget(w);
}

QLabel *StoreAppV2::makeAppIconBadge(const StoreEntry &e, int size, QWidget *parent)
{
    auto *ic = new QLabel(parent);
    ic->setFixedSize(size, size);
    ic->setAlignment(Qt::AlignCenter);
    ic->setAttribute(Qt::WA_TransparentForMouseEvents);

    QPixmap realIcon;
    const QString home = QDir::homePath();

    // 1. Official Flathub AppStream 128x128 / 64x64 icons & installed Flatpak exports
    if (!e.flatpakId.isEmpty()) {
        const QStringList candidates = {
            home + "/.local/share/flatpak/appstream/flathub/x86_64/active/icons/128x128/" + e.flatpakId + ".png",
            home + "/.local/share/flatpak/appstream/flathub/x86_64/active/icons/64x64/" + e.flatpakId + ".png",
            "/var/lib/flatpak/appstream/flathub/x86_64/active/icons/128x128/" + e.flatpakId + ".png",
            "/var/lib/flatpak/appstream/flathub/x86_64/active/icons/64x64/" + e.flatpakId + ".png",
            home + "/.local/share/flatpak/exports/share/icons/hicolor/128x128/apps/" + e.flatpakId + ".png",
            home + "/.local/share/flatpak/exports/share/icons/hicolor/scalable/apps/" + e.flatpakId + ".svg",
        };
        for (const QString &p : candidates) {
            if (QFile::exists(p)) {
                QPixmap loaded(p);
                if (!loaded.isNull()) {
                    realIcon = loaded;
                    break;
                }
            }
        }
    }

    // 2. Fallback to system icon theme (e.g. KDE Connect, Firefox, GIMP, etc.)
    if (realIcon.isNull()) {
        const QStringList themeNames = {e.flatpakId, e.bin, e.aptPkg, e.id};
        for (const QString &name : themeNames) {
            if (name.isEmpty()) continue;
            const QIcon ti = QIcon::fromTheme(name);
            if (!ti.isNull()) {
                realIcon = ti.pixmap(size, size);
                if (!realIcon.isNull()) break;
            }
        }
    }

    if (!realIcon.isNull()) {
        const int pad = qMax(2, size / 14);
        ic->setPixmap(realIcon.scaled(size - pad * 2, size - pad * 2,
                                      Qt::KeepAspectRatio, Qt::SmoothTransformation));
        ic->setStyleSheet("background: transparent;");
        return ic;
    }

    // 3. Offline / uncached fallback: colorful Fluent monogram badge
    ic->setText(e.monogram);
    ic->setStyleSheet(QString("background: %1; color: white; border-radius: %2px; font-size: %3px; font-weight: bold;")
        .arg(e.colorHex).arg(size / 4).arg(qMax(12, size / 3)));
    return ic;
}

QWidget *StoreAppV2::makeAppCard(const StoreEntry &e, QWidget *parent)
{
    auto *card = new QPushButton(parent);
    card->setObjectName("appCard");
    card->setMinimumHeight(104);
    card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    card->setFocusPolicy(Qt::NoFocus);
    card->setCursor(Qt::PointingHandCursor);

    auto *hl = new QHBoxLayout(card);
    hl->setContentsMargins(14, 12, 14, 12);
    hl->setSpacing(12);

    hl->addWidget(makeAppIconBadge(e, 52, card));

    auto *mid = new QVBoxLayout();
    mid->setSpacing(3);
    auto *titleRow = new QHBoxLayout();
    auto *nm = new QLabel(QString("<b>%1</b>").arg(e.name), card);
    nm->setStyleSheet("font-size: 13px; background: transparent;");
    nm->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *lic = new QLabel(e.license, card);
    lic->setObjectName("licensePill");
    lic->setAttribute(Qt::WA_TransparentForMouseEvents);
    titleRow->addWidget(nm);
    titleRow->addWidget(lic);
    titleRow->addStretch();

    auto *sub = new QLabel(QString("%1  •  \u2605 %2  •  %3").arg(e.publisher, e.rating, e.category), card);
    sub->setObjectName("muted");
    sub->setAttribute(Qt::WA_TransparentForMouseEvents);

    auto *desc = new QLabel(e.shortDesc, card);
    desc->setObjectName("muted");
    desc->setWordWrap(true);
    desc->setAttribute(Qt::WA_TransparentForMouseEvents);

    mid->addLayout(titleRow);
    mid->addWidget(sub);
    mid->addWidget(desc);
    hl->addLayout(mid, 1);

    const bool inst = isInstalled(e);
    auto *pill = new QLabel(inst ? "Geïnstalleerd" : "Gratis", card);
    pill->setStyleSheet(inst
        ? "background: #dcfce7; color: #15803d; border-radius: 5px; padding: 4px 10px; font-size: 11px; font-weight: bold;"
        : "background: rgba(0,103,192,18); color: #0067c0; border-radius: 5px; padding: 4px 10px; font-size: 11px; font-weight: bold;");
    pill->setAttribute(Qt::WA_TransparentForMouseEvents);
    hl->addWidget(pill, 0, Qt::AlignVCenter);

    connect(card, &QPushButton::clicked, this, [this, e] { showDetailPage(e); });
    return card;
}

void StoreAppV2::showHomePage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(24, 20, 24, 28);
    vl->setSpacing(18);

    // Hero Banner (Windows 11 Microsoft Store style!)
    auto *hero = new QWidget(page);
    hero->setFixedHeight(170);
    hero->setStyleSheet(
        "QWidget { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0067c0, stop:0.55 #1d4ed8, stop:1 #4f46e5); "
        "border-radius: 14px; color: white; }");
    auto *hl = new QVBoxLayout(hero);
    hl->setContentsMargins(28, 22, 28, 22);
    hl->setSpacing(8);
    auto *hTag = new QLabel("UITGELICHT  •  100% GRATIS & OPEN SOURCE", hero);
    hTag->setStyleSheet("font-size: 11px; font-weight: bold; color: rgba(255,255,255,210); background: transparent;");
    auto *hTitle = new QLabel("<b style='font-size:24px;'>De beste Open-Source apps voor Arento OS</b>", hero);
    hTitle->setStyleSheet("background: transparent;");
    auto *hSub = new QLabel("Zen Browser, ONLYOFFICE, LocalSend, OBS Studio, Krita, Blender, VSCodium, Bottles & meer — direct met 1 klik.", hero);
    hSub->setStyleSheet("font-size: 13px; color: rgba(255,255,255,230); background: transparent;");
    auto *hBtnRow = new QHBoxLayout();
    auto *exploreBtn = new QPushButton("Alle apps ontdekken", hero);
    exploreBtn->setStyleSheet("QPushButton { background: white; color: #0067c0; border: none; border-radius: 6px; padding: 7px 16px; font-size: 12px; font-weight: bold; }");
    connect(exploreBtn, &QPushButton::clicked, this, [this] { selectNav(1); });
    hBtnRow->addWidget(exploreBtn);
    hBtnRow->addStretch();
    hl->addWidget(hTag);
    hl->addWidget(hTitle);
    hl->addWidget(hSub);
    hl->addLayout(hBtnRow);
    vl->addWidget(hero);

    // Featured grid
    vl->addWidget(new QLabel("<b style='font-size:16px;'>Uitgelichte apps</b>", page));
    auto *fGrid = new QGridLayout();
    fGrid->setSpacing(12);
    int fi = 0;
    for (const auto &e : m_catalog) {
        if (!e.featured) continue;
        fGrid->addWidget(makeAppCard(e, page), fi / 2, fi % 2);
        ++fi;
    }
    vl->addLayout(fGrid);

    // Top Free Apps grid
    vl->addWidget(new QLabel("<b style='font-size:16px;'>Top gratis open-source apps</b>", page));
    auto *tGrid = new QGridLayout();
    tGrid->setSpacing(12);
    int ti = 0;
    for (const auto &e : m_catalog) {
        if (e.featured) continue;
        if (ti >= 8) break;
        tGrid->addWidget(makeAppCard(e, page), ti / 2, ti % 2);
        ++ti;
    }
    vl->addLayout(tGrid);
    vl->addStretch();
    setContentWidget(page);
}

void StoreAppV2::showAppsPage(const QString &categoryFilter)
{
    if (!categoryFilter.isEmpty())
        m_activeCategory = categoryFilter;

    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(24, 20, 24, 28);
    vl->setSpacing(14);
    vl->addWidget(new QLabel("<b style='font-size:20px;'>Apps</b>", page));

    auto *catRow = new QHBoxLayout();
    for (const char *cat : {"Alles", "Internet", "Hulpmiddelen", "Media", "Creatief", "Kantoor", "Ontwikkeling"}) {
        auto *b = new QPushButton(cat, page);
        b->setObjectName("catPill");
        b->setProperty("active", m_activeCategory == cat);
        b->setFocusPolicy(Qt::NoFocus);
        const QString c = cat;
        connect(b, &QPushButton::clicked, this, [this, c] { showAppsPage(c); });
        catRow->addWidget(b);
    }
    catRow->addStretch();
    vl->addLayout(catRow);

    auto *grid = new QGridLayout();
    grid->setSpacing(12);
    int idx = 0;
    for (const auto &e : m_catalog) {
        if (e.category == "Gaming") continue;
        if (m_activeCategory != "Alles" && e.category != m_activeCategory) continue;
        grid->addWidget(makeAppCard(e, page), idx / 2, idx % 2);
        ++idx;
    }
    vl->addLayout(grid);
    vl->addStretch();
    setContentWidget(page);
}

void StoreAppV2::showGamingPage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(24, 20, 24, 28);
    vl->setSpacing(16);

    auto *banner = new QWidget(page);
    banner->setFixedHeight(120);
    banner->setStyleSheet("background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0f766e, stop:1 #1e3a5f); border-radius: 12px; color: white;");
    auto *bl = new QVBoxLayout(banner);
    bl->setContentsMargins(24, 18, 24, 18);
    bl->addWidget(new QLabel("<b style='font-size:22px;'>Gaming op Arento OS</b>", banner));
    bl->addWidget(new QLabel("Speel Windows-games en Linux-games via Steam Proton, Heroic (Epic/GOG), Bottles en Prism Launcher.", banner));
    vl->addWidget(banner);

    auto *grid = new QGridLayout();
    grid->setSpacing(12);
    int idx = 0;
    for (const auto &e : m_catalog) {
        if (e.category != "Gaming") continue;
        grid->addWidget(makeAppCard(e, page), idx / 2, idx % 2);
        ++idx;
    }
    vl->addLayout(grid);
    vl->addStretch();
    setContentWidget(page);
}

void StoreAppV2::showLibraryPage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(24, 20, 24, 28);
    vl->setSpacing(14);

    auto *hdr = new QHBoxLayout();
    hdr->addWidget(new QLabel("<b style='font-size:20px;'>Bibliotheek (Geïnstalleerde apps)</b>", page));
    hdr->addStretch();
    auto *updBtn = new QPushButton("Updates ophalen (Flathub)", page);
    updBtn->setObjectName("primaryBtn");
    connect(updBtn, &QPushButton::clicked, this, [this] {
        emit toastRequested("Arento Store", "Flatpak-updates worden gecontroleerd...");
        QProcess::startDetached("x-terminal-emulator", {"-e", "flatpak update -y --user; read -p 'Klaar. Druk op Enter...'"});
    });
    hdr->addWidget(updBtn);
    vl->addLayout(hdr);

    int count = 0;
    for (const auto &e : m_catalog) {
        if (!isInstalled(e)) continue;
        vl->addWidget(makeAppCard(e, page));
        ++count;
    }
    if (count == 0)
        vl->addWidget(new QLabel("Nog geen apps uit de Store geïnstalleerd. Klik op Start of Apps om te beginnen!", page));
    vl->addStretch();
    setContentWidget(page);
}

void StoreAppV2::showSearchPage(const QString &query)
{
    const QString q = query.toLower();
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(24, 20, 24, 28);
    vl->setSpacing(14);
    vl->addWidget(new QLabel(QString("<b style='font-size:18px;'>Resultaten voor \"%1\"</b>").arg(query), page));

    auto *grid = new QGridLayout();
    grid->setSpacing(12);
    int idx = 0;
    for (const auto &e : m_catalog) {
        if (e.name.toLower().contains(q) || e.shortDesc.toLower().contains(q) || e.category.toLower().contains(q)) {
            grid->addWidget(makeAppCard(e, page), idx / 2, idx % 2);
            ++idx;
        }
    }
    vl->addLayout(grid);

    // Live Flathub search button for ANY app beyond the curated catalog!
    auto *flathubBox = new QWidget(page);
    flathubBox->setObjectName("detailCard");
    auto *fl = new QVBoxLayout(flathubBox);
    fl->setContentsMargins(16, 14, 16, 14);
    fl->setSpacing(8);
    auto *fhBtn = new QPushButton(QString("Live zoeken op Flathub naar \"%1\"...").arg(query), flathubBox);
    fhBtn->setObjectName("secBtn");
    fhBtn->setFixedWidth(320);
    auto *fhResults = new QVBoxLayout();
    connect(fhBtn, &QPushButton::clicked, this, [this, query, fhBtn, fhResults, flathubBox] {
        fhBtn->setText("Zoeken op Flathub...");
        fhBtn->setEnabled(false);
        auto *proc = new QProcess(this);
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, proc, fhBtn, fhResults, flathubBox](int, QProcess::ExitStatus) {
            fhBtn->setText("Flathub-resultaten:");
            const auto lines = QString::fromUtf8(proc->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
            int shown = 0;
            for (const QString &ln : lines) {
                if (shown >= 8) break;
                const auto cols = ln.split('\t');
                if (cols.size() < 3) continue;
                const QString name = cols[0].trimmed();
                const QString desc = cols[1].trimmed();
                const QString appId = cols[2].trimmed();
                auto *row = new QHBoxLayout();
                row->addWidget(new QLabel(QString("<b>%1</b> — <span style='color:#71717a;'>%2</span>").arg(name, desc.left(70)), flathubBox), 1);
                auto *ib = new QPushButton("Installeren", flathubBox);
                ib->setObjectName("primaryBtn");
                connect(ib, &QPushButton::clicked, this, [this, name, appId] {
                    emit toastRequested("Flathub", QString("%1 installeren...").arg(name));
                    QProcess::startDetached("x-terminal-emulator", {"-e", QString("flatpak install -y --user flathub %1; read -p 'Klaar. Druk op Enter...'").arg(appId)});
                });
                row->addWidget(ib);
                fhResults->addLayout(row);
                ++shown;
            }
            if (shown == 0)
                fhResults->addWidget(new QLabel("Geen extra pakketten gevonden op Flathub.", flathubBox));
            proc->deleteLater();
        });
        proc->start("flatpak", {"search", "--columns=name,description,application", query});
    });
    fl->addWidget(fhBtn);
    fl->addLayout(fhResults);
    vl->addWidget(flathubBox);
    vl->addStretch();
    setContentWidget(page);
}

void StoreAppV2::showDetailPage(const StoreEntry &entry)
{
    refreshInstalledCache();
    const bool inst = isInstalled(entry);

    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(28, 20, 28, 28);
    vl->setSpacing(16);

    auto *backBtn = new QPushButton("\u2190  Terug naar overzicht", page);
    backBtn->setObjectName("secBtn");
    backBtn->setFixedWidth(185);
    connect(backBtn, &QPushButton::clicked, this, [this] { selectNav(m_activeNav); });
    vl->addWidget(backBtn);

    auto *heroCard = new QWidget(page);
    heroCard->setObjectName("detailCard");
    auto *hl = new QHBoxLayout(heroCard);
    hl->setContentsMargins(24, 22, 24, 22);
    hl->setSpacing(20);

    hl->addWidget(makeAppIconBadge(entry, 84, heroCard), 0, Qt::AlignTop);

    auto *info = new QVBoxLayout();
    info->setSpacing(6);
    info->addWidget(new QLabel(QString("<b style='font-size:24px;'>%1</b>").arg(entry.name), heroCard));
    info->addWidget(new QLabel(QString("%1  •  %2  •  \u2605 %3").arg(entry.publisher, entry.category, entry.rating), heroCard));
    auto *licLbl = new QLabel(QString("Licentie: %1  •  Bron: %2")
        .arg(entry.license, entry.flatpakId.isEmpty() ? "Debian APT" : "Flathub (Flatpak)"), heroCard);
    licLbl->setObjectName("licensePill");
    licLbl->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    info->addWidget(licLbl);

    auto *statusLbl = new QLabel(inst ? "Geïnstalleerd op deze pc" : "Klaar om gratis te installeren", heroCard);
    statusLbl->setObjectName("muted");
    auto *progBar = new QProgressBar(heroCard);
    progBar->setFixedHeight(6);
    progBar->setTextVisible(false);
    progBar->hide();

    auto *btnRow = new QHBoxLayout();
    auto *mainBtn = new QPushButton(inst ? "Openen" : "Installeren", heroCard);
    mainBtn->setObjectName("primaryBtn");
    mainBtn->setMinimumWidth(140);
    connect(mainBtn, &QPushButton::clicked, this, [this, entry, inst, progBar, statusLbl, mainBtn] {
        if (inst) launchEntry(entry);
        else installEntry(entry, progBar, statusLbl, mainBtn);
    });
    btnRow->addWidget(mainBtn);

    if (inst) {
        auto *rmBtn = new QPushButton("Verwijderen", heroCard);
        rmBtn->setObjectName("dangerBtn");
        connect(rmBtn, &QPushButton::clicked, this, [this, entry, progBar, statusLbl, rmBtn] {
            uninstallEntry(entry, progBar, statusLbl, rmBtn);
        });
        btnRow->addWidget(rmBtn);
    }
    btnRow->addStretch();

    info->addSpacing(6);
    info->addLayout(btnRow);
    info->addWidget(progBar);
    info->addWidget(statusLbl);
    hl->addLayout(info, 1);
    vl->addWidget(heroCard);

    auto *descCard = new QWidget(page);
    descCard->setObjectName("detailCard");
    auto *dl = new QVBoxLayout(descCard);
    dl->setContentsMargins(24, 18, 24, 18);
    dl->setSpacing(8);
    dl->addWidget(new QLabel("<b style='font-size:15px;'>Beschrijving</b>", descCard));
    auto *body = new QLabel(entry.longDesc, descCard);
    body->setWordWrap(true);
    body->setStyleSheet("font-size: 13px; line-height: 1.4;");
    dl->addWidget(body);
    vl->addWidget(descCard);
    vl->addStretch();

    setContentWidget(page);
}
