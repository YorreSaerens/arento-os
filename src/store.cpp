#include "store.h"
#include "storepro.h"
#include "accesssettings.h"
#include "appconnect.h"
#include "uxoobe.h"
#include <memory>
#include "icons.h"
#include "asyncproc.h"
#include <QPointer>
#include <QTimer>
#include <algorithm>
#include "gaming.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QLineEdit>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QProgressBar>
#include <QProcess>
#include <QStyle>
#include <QStandardPaths>
#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QCheckBox>
#include <QSettings>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QRegularExpression>
#include <QUrl>
#include <QVector>
#include <QSignalBlocker>
#include <QIcon>
#include <QPixmap>

StoreAppV2::StoreAppV2(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Arento Store");
    resize(1040, 680);

    m_catalog = {
        {"zen", "Zen Browser", "Zen Team", "Internet", "MPL 2.0",
         "Snelle, rustige open-source browser op Firefox-basis",
         "Zen Browser combineert het moderne design van Arc met de privacy en snelheid van Firefox. Verticale tabbladen, werkruimtes, split-view en 100% open source.",
         "#f97316", "Z", "zen-browser", "app.zen_browser.zen", "", true},

        {"onlyoffice", "ONLYOFFICE Desktop", "Ascensio System", "Kantoor", "AGPLv3",
         "Modern Microsoft Office-alternatief (.docx, .xlsx, .pptx)",
         "Volledige kantoorsuite voor documenten, spreadsheets, presentaties en PDF-formulieren met hoge compatibiliteit voor Microsoft Office-bestanden.",
         "#ea580c", "O", "onlyoffice-desktopeditors", "org.onlyoffice.desktopeditors", "", true},

        {"localsend", "LocalSend", "Tien Do Nam", "Hulpmiddelen", "Apache 2.0",
         "Open-source AirDrop: bestanden delen via Wi-Fi",
         "Deel foto's, video's en mappen razendsnel tussen Arento OS, Windows, macOS, Android en iPhone over je lokale netwerk — zonder cloud of account.",
         "#0d9488", "LS", "localsend_app", "org.localsend.localsend_app", "", true},

        {"kdeconnect", "KDE Connect", "KDE Community", "Hulpmiddelen", "GPLv2+",
         "Koppel je smartphone aan je pc (meldingen & klembord)",
         "Ontvang telefoonmeldingen op je bureaublad, deel je klembord automatisch, stuur bestanden en gebruik je telefoon als touchpad of afstandsbediening.",
         "#0284c7", "KC", "kdeconnect-app", "", "kdeconnect", true},

        {"keepassxc", "KeePassXC", "KeePassXC Team", "Hulpmiddelen", "GPLv3",
         "Veilige offline wachtwoordbeheerder",
         "Sla al je wachtwoorden versleuteld op in een lokale kluis zonder verplichte cloud. Ondersteunt auto-type, TOTP 2FA en browser-integratie.",
         "#16a34a", "KP", "keepassxc", "org.keepassxc.KeePassXC", "", false},

        {"haruna", "Haruna Mediaspeler", "George Florea Bănuș", "Media", "GPLv3",
         "Moderne Qt-mediaspeler op basis van mpv",
         "Strakke, snelle video- en audiospeler met hardware-versnelling, ondertitels, afspeellijsten en YouTube-ondersteuning.",
         "#4f46e5", "H", "haruna", "org.kde.haruna", "", false},

        {"vlc", "VLC Mediaspeler", "VideoLAN", "Media", "GPLv2+",
         "Speelt vrijwel elk video- en audioformaat af",
         "De bekende gratis open-source mediaspeler van VideoLAN die elk lokaal bestand, schijf en netwerkstream afspeelt zonder extra codecs.",
         "#f59e0b", "VLC", "vlc", "org.videolan.VLC", "", false},

        {"obs", "OBS Studio", "OBS Project", "Media", "GPLv2+",
         "Scherm opnemen en livestreamen — wereldstandaard",
         "Professionele open-source software voor video-opnames en livestreaming naar YouTube, Twitch en meer met scènes, bronnen en filters.",
         "#18181b", "OBS", "obs", "com.obsproject.Studio", "", true},

        {"krita", "Krita", "KDE / Krita Foundation", "Creatief", "GPLv3",
         "Professioneel digitaal tekenen en schilderen",
         "Krachtige teken- en schilderapp voor concept art, illustraties, strips en animatie met geavanceerde penselen en tekentablet-ondersteuning.",
         "#9333ea", "Kr", "krita", "org.kde.krita", "", false},

        {"inkscape", "Inkscape", "Inkscape Project", "Creatief", "GPLv2+",
         "Vectorillustraties, SVG en logo-ontwerp",
         "Het toonaangevende open-source alternatief voor Adobe Illustrator voor logo's, pictogrammen, diagrammen en drukwerk.",
         "#27272a", "In", "inkscape", "org.inkscape.Inkscape", "", false},

        {"kdenlive", "Kdenlive", "KDE Community", "Creatief", "GPLv3",
         "Krachtige video-editor met meerdere sporen",
         "Niet-lineaire video-editor met kleurcorrectie, overgangen, titels, keyframes en ondersteuning voor vrijwel elk videoformaat.",
         "#2563eb", "Kd", "kdenlive", "org.kde.kdenlive", "", false},

        {"blender", "Blender", "Blender Foundation", "Creatief", "GPLv2+",
         "Professioneel 3D-modelleren, animatie en rendering",
         "Complete 3D-creatiesuite voor modelleren, sculpten, rigging, animatie, simulatie, Cycles-rendering en videomontage.",
         "#ea580c", "Bl", "blender", "org.blender.Blender", "", false},

        {"gimp", "GIMP", "GIMP Team", "Creatief", "GPLv3",
         "Geavanceerde fotobewerking en retoucheren",
         "Uitgebreide open-source beeldbewerker voor fotoretouche, lagen, maskers, kleurcorrectie en plug-ins.",
         "#52525b", "G", "gimp", "org.gimp.GIMP", "", false},

        {"qbittorrent", "qBittorrent", "qBittorrent Project", "Internet", "GPLv2+",
         "Snelle, reclamevrije open-source torrent-client",
         "Lichtgewicht torrent-client met ingebouwde zoekmachine, RSS-ondersteuning, bandbreedtelimieten en nul advertenties.",
         "#0284c7", "qB", "qbittorrent", "org.qbittorrent.qBittorrent", "", false},

        {"filezilla", "FileZilla", "Tim Kosse", "Internet", "GPLv2+",
         "Betrouwbare FTP- en SFTP-client voor servers",
         "Beheer bestanden op externe servers en websites via FTP, FTPS en SFTP met een overzichtelijk tweepaneel-venster.",
         "#b91c1c", "FZ", "filezilla", "org.filezillaproject.Filezilla", "", false},

        {"vscodium", "VSCodium", "VSCodium Community", "Ontwikkeling", "MIT",
         "100% open-source VS Code zonder telemetrie",
         "De volledige VS Code-ervaring gebouwd vanuit de open-source broncode zonder Microsoft-telemetrie of trackers.",
         "#0ea5e9", "VC", "codium", "com.vscodium.codium", "", true},

        {"zed", "Zed", "Zed Industries", "Ontwikkeling", "GPLv3",
         "Razendsnelle moderne code-editor in Rust",
         "Next-generation code-editor geschreven in Rust met GPU-versnelling, razendsnelle opstarttijd en ingebouwde samenwerking.",
         "#1d4ed8", "Zd", "zed", "dev.zed.Zed", "", false},

        {"dbeaver", "DBeaver Community", "DBeaver Corp", "Ontwikkeling", "Apache 2.0",
         "Universele database-tool voor SQL & NoSQL",
         "Verbind met PostgreSQL, MySQL, MariaDB, SQLite, SQL Server en meer met ER-diagrammen en krachtige SQL-editor.",
         "#78350f", "DB", "dbeaver", "io.dbeaver.DBeaverCommunity", "", false},

        {"bottles", "Bottles", "Bottles Devs", "Gaming", "GPLv3",
         "Draai Windows .exe-apps en games via Wine/DXVK",
         "Beheer geïsoleerde Windows-omgevingen met 1 klik voor games en Windows-software, inclusief DXVK en VKD3D.",
         "#0369a1", "Bt", "bottles", "com.usebottles.bottles", "", true},

        {"heroic", "Heroic Games Launcher", "Heroic Team", "Gaming", "GPLv3",
         "Open-source launcher voor Epic Games & GOG",
         "Speel je Epic Games, GOG en Amazon Games bibliotheek direct op Arento OS met Wine & Proton ondersteuning.",
         "#0f766e", "HG", "heroic", "com.heroicgameslauncher.hgl", "", false},

        {"prism", "Prism Launcher", "Prism Community", "Gaming", "GPLv3",
         "Beste open-source Minecraft-launcher (mods & instances)",
         "Beheer meerdere Minecraft-versies en modpacks (Modrinth/CurseForge) snel en veilig. Vereist een geldig Minecraft-account.",
         "#15803d", "Pr", "prismlauncher", "org.prismlauncher.PrismLauncher", "", false},

        {"steam", "Steam", "Valve", "Gaming", "Proprietary (Flathub)",
         "PC-games & Proton voor duizenden Windows-games",
         "Installeer Steam en speel duizenden Windows-games.",
         "#1e3a5f", "St", "steam", "com.valvesoftware.Steam", "", false},

        {"discord", "Discord", "Discord Inc.", "Gaming", "Proprietary (Flathub)",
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
        ic->setPixmap(WinIcons::fluentGlyph(items[i].iconKey, 20, QColor("#2b8fe0")).pixmap(20, 20));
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
    auto *localBtn = new QPushButton("+ Lokaal bestand", topBar);
    localBtn->setObjectName("secBtn");
    localBtn->setToolTip("Installeer een lokaal .deb, .AppImage, .exe of .msi pakket");
    localBtn->setFocusPolicy(Qt::NoFocus);
    connect(localBtn, &QPushButton::clicked, this, &StoreAppV2::installLocalPackage);
    tbl->addWidget(localBtn);

    m_scroll = new QScrollArea(rightWrap);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);

    // Bottom Download Queue Banner (visible while queued/downloading)
    m_queueBanner = new QWidget(rightWrap);
    m_queueBanner->setFixedHeight(42);
    m_queueBanner->setStyleSheet("QWidget { background: #0067c0; color: white; }");
    auto *qbl = new QHBoxLayout(m_queueBanner);
    qbl->setContentsMargins(16, 4, 16, 4);
    qbl->setSpacing(12);
    m_queueLbl = new QLabel("Downloadwachtrij...", m_queueBanner);
    m_queueLbl->setStyleSheet("color: white; font-size: 12px; font-weight: bold; background: transparent;");
    m_queueBar = new QProgressBar(m_queueBanner);
    m_queueBar->setFixedWidth(180);
    m_queueBar->setFixedHeight(8);
    m_queueBar->setRange(0, 0);
    m_queueBar->setTextVisible(false);
    m_queueBar->setStyleSheet("QProgressBar { background: rgba(255,255,255,60); border: none; border-radius: 4px; }"
                              "QProgressBar::chunk { background: white; border-radius: 4px; }");
    qbl->addWidget(m_queueLbl, 1);
    qbl->addWidget(m_queueBar);
    auto *cancelBtn = new QPushButton("Annuleren", m_queueBanner);
    cancelBtn->setStyleSheet("QPushButton { background: rgba(255,255,255,40); color: white; border: none; border-radius: 4px; padding: 5px 12px; }");
    m_pauseBtn = new QPushButton("Pauzeren", m_queueBanner);
    m_pauseBtn->setStyleSheet(cancelBtn->styleSheet());
    connect(m_pauseBtn, &QPushButton::clicked, this, [this] {
        if (m_queuePaused && !m_queueRunning) {
            m_queuePaused = false;
            processQueueNext();
        } else if (m_queueProc && !m_queuePaused) {
            m_queuePaused = true;
            m_pauseBtn->setEnabled(false); // until the running program has stopped
            m_queueProc->terminate();
        }
    });
    qbl->addWidget(m_pauseBtn);
    connect(cancelBtn, &QPushButton::clicked, this, [this] {
        m_queue.clear();
        if (m_queuePaused) {
            m_queuePaused = false;
            if (!m_queueRunning) {
                m_queueBanner->hide();
                return;
            }
        }
        m_queueCancelled = true;
        if (m_queueProc)
            m_queueProc->terminate(); // what is already downloaded is used the next time
    });
    qbl->addWidget(cancelBtn);
    m_queueBanner->hide();

    rwl->addWidget(topBar);
    rwl->addWidget(m_scroll, 1);
    rwl->addWidget(m_queueBanner);

    outer->addWidget(rail);
    outer->addWidget(rightWrap, 1);

    setDarkTheme(false);
    selectNav(0);

    // Ensure Flathub AppStream icon cache exists on fresh installs so every app gets its real logo
    const QString iconDir = QDir::homePath() + "/.local/share/flatpak/appstream/flathub/x86_64/active/icons/128x128";
    if (!QDir(iconDir).exists() && !QStandardPaths::findExecutable("flatpak").isEmpty()) {
        auto *syncProc = new QProcess(this);
        connect(syncProc, &QProcess::errorOccurred, this, [syncProc](QProcess::ProcessError err) {
            if (err == QProcess::FailedToStart) syncProc->deleteLater();
        });
        connect(syncProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, syncProc](int code, QProcess::ExitStatus) {
            syncProc->deleteLater();
            if (code == 0 && m_detailId.isEmpty() && m_search->text().trimmed().isEmpty())
                selectNav(m_activeNav);
        });
        syncProc->start("flatpak", {"update", "--user", "--appstream"});
    }
    QTimer::singleShot(1500, this, &StoreAppV2::fetchMissingIcons);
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

void StoreAppV2::refreshInstalledCache(std::function<void()> then)
{
    if (QStandardPaths::findExecutable("flatpak").isEmpty()) {
        if (then) then();
        return;
    }
    QPointer<StoreAppV2> self(this);
    AsyncProc::run("flatpak", {"list", "--app", "--columns=application"}, this,
                   [self, then](int code, const QString &out, const QString &) {
        if (!self) return;
        QSet<QString> next;
        for (const QString &ln : out.split('\n', Qt::SkipEmptyParts))
            next.insert(ln.trimmed());
        if (code == 0 && next != self->m_installedFlatpaks) {
            self->m_installedFlatpaks = next;
            // Rebuild the visible page; a detail page only when its own status changed
            bool stale = self->m_detailId.isEmpty();
            for (const StoreEntry &e : self->m_catalog) {
                if (e.id == self->m_detailId)
                    stale = self->isInstalled(e) != self->m_detailInstalled;
            }
            if (stale && self->m_reshow) {
                const auto reshow = self->m_reshow; // the call replaces m_reshow
                reshow();
            }
        }
        if (then) then();
    });
}

bool StoreAppV2::fuzzyMatch(const QString &query, const QString &candidate)
{
    const QString q = query.trimmed().toLower();
    const QString c = candidate.trimmed().toLower();
    if (q.isEmpty()) return true;
    if (c.contains(q)) return true;
    if (q.size() < 3) return false;

    auto editDist = [](const QString &a, const QString &b) -> int {
        const int n = a.size(), m = b.size();
        if (std::abs(n - m) > 2) return 3;
        QVector<int> prev(m + 1), cur(m + 1);
        for (int j = 0; j <= m; ++j) prev[j] = j;
        for (int i = 1; i <= n; ++i) {
            cur[0] = i;
            for (int j = 1; j <= m; ++j) {
                const int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
                cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
            }
            prev.swap(cur);
        }
        return prev[m];
    };

    const int maxDist = q.size() >= 5 ? 2 : 1;
    for (const QString &word : c.split(QRegularExpression("[^a-z0-9]+"), Qt::SkipEmptyParts)) {
        if (editDist(q, word) <= maxDist)
            return true;
    }
    return false;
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

void StoreAppV2::checkAge(const StoreEntry &e, const std::function<void()> &ok)
{
    const int age = AccessSettings::childAge();
    if (age <= 0 || !StorePro::isValidFlatpakId(e.flatpakId) || m_ageOk.contains(e.flatpakId)) {
        ok();
        return;
    }
    AsyncProc::run("curl", {"-fsSL", "--proto", "=https", "--proto-redir", "=https", "--max-time", "8", "--", "https://flathub.org/api/v2/appstream/" + e.flatpakId}, this,
                   [this, e, age, ok](int code, const QString &json, const QString &) {
        const QString content = code == 0 ? AppConnect::strongestContent(json.toUtf8()) : QString();
        if (content.isNull()) {
            emit toastRequested("Arento Store", QString("De leeftijdsgrens van %1 is niet bekend. Vraag een ouder om de app te installeren.").arg(e.name));
        } else if (StorePro::isAppBlockedForChild(content, age)) {
            emit toastRequested("Arento Store", QString("%1 is voor %2 jaar en ouder.").arg(e.name).arg(StorePro::oarsMinimumAge(content)));
        } else {
            m_ageOk.insert(e.flatpakId);
            ok();
        }
    });
}

void StoreAppV2::installEntry(const StoreEntry &e, QProgressBar *bar, QLabel *statusLbl, QPushButton *actionBtn)
{
    if (AccessSettings::childAge() > 0 && StorePro::isValidFlatpakId(e.flatpakId) && !m_ageOk.contains(e.flatpakId)) {
        const QPointer<QProgressBar> b(bar);
        const QPointer<QLabel> l(statusLbl);
        const QPointer<QPushButton> a(actionBtn);
        checkAge(e, [this, e, b, l, a] {
            if (b && l && a)
                installEntry(e, b, l, a);
        });
        return;
    }
    if (!e.flatpakId.isEmpty()) {
        // Real in-app Flatpak installation with live progress bar — no ugly terminal!
        bar->setRange(0, 0); // indeterminate pulse
        bar->show();
        statusLbl->setText(QString("%1 downloaden en installeren via Flathub...").arg(e.name));
        actionBtn->setEnabled(false);

        auto *proc = new QProcess(this);
        QPointer<QProgressBar> safeBar(bar);
        QPointer<QLabel> safeLbl(statusLbl);
        QPointer<QPushButton> safeBtn(actionBtn);
        connect(proc, &QProcess::errorOccurred, this, [proc, safeBar, safeLbl, safeBtn](QProcess::ProcessError err) {
            if (err != QProcess::FailedToStart) return;
            if (safeBar) safeBar->hide();
            if (safeBtn) safeBtn->setEnabled(true);
            if (safeLbl) safeLbl->setText("Installatie kon niet starten (flatpak/bash ontbreekt).");
            proc->deleteLater();
        });
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, proc, e, safeBar, safeLbl, safeBtn](int code, QProcess::ExitStatus st) {
            if (safeBar) safeBar->hide();
            if (safeBtn) safeBtn->setEnabled(true);
            if (st == QProcess::NormalExit && code == 0) {
                if (safeLbl) safeLbl->setText(QString("%1 is geïnstalleerd!").arg(e.name));
                emit toastRequested("Arento Store", QString("%1 is geïnstalleerd en klaar voor gebruik.").arg(e.name));
                refreshInstalledCache([this, e, safeBar] { if (safeBar) showDetailPage(e); });
            } else {
                refreshInstalledCache();
                if (safeLbl) safeLbl->setText("Installatie mislukt. Controleer je internetverbinding.");
            }
            proc->deleteLater();
        });
        if (!StorePro::isValidFlatpakId(e.flatpakId)) {
            bar->hide();
            actionBtn->setEnabled(true);
            statusLbl->setText("Ongeldige Flatpak-ID.");
            proc->deleteLater();
            return;
        }
        proc->start("sh", {"-c",
                           "flatpak remote-add --if-not-exists --user flathub https://dl.flathub.org/repo/flathub.flatpakrepo"
                           " && flatpak install -y --user -- flathub \"$1\"",
                           "--", e.flatpakId});
    } else if (!e.aptPkg.isEmpty()) {
        static const QRegularExpression validAptRe(QStringLiteral("^[a-z0-9][a-z0-9+.\\-]{0,127}$"));
        if (!validAptRe.match(e.aptPkg).hasMatch()) {
            statusLbl->setText("Ongeldige APT-pakketnaam.");
            return;
        }
        statusLbl->setText(QString("%1 installeren via APT...").arg(e.name));
        emit toastRequested("Arento Store", QString("%1 installeren via APT...").arg(e.name));
        QProcess::startDetached("x-terminal-emulator",
                                {"-e", "sh", "-c",
                                 "sudo apt update && sudo apt install -y -- \"$1\" && echo 'Klaar!' || echo 'Mislukt'; read -r -p 'Druk op Enter...'",
                                 "--", e.aptPkg});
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
        QPointer<QProgressBar> safeBar(bar);
        QPointer<QLabel> safeLbl(statusLbl);
        QPointer<QPushButton> safeBtn(actionBtn);
        connect(proc, &QProcess::errorOccurred, this, [proc, safeBar, safeLbl, safeBtn](QProcess::ProcessError err) {
            if (err != QProcess::FailedToStart) return;
            if (safeBar) safeBar->hide();
            if (safeBtn) safeBtn->setEnabled(true);
            if (safeLbl) safeLbl->setText("Verwijderen kon niet starten (flatpak ontbreekt).");
            proc->deleteLater();
        });
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, proc, e, safeBar, safeLbl, safeBtn](int code, QProcess::ExitStatus st) {
            if (safeBar) safeBar->hide();
            if (safeBtn) safeBtn->setEnabled(true);
            if (st == QProcess::NormalExit && code == 0) {
                emit toastRequested("Arento Store", QString("%1 is verwijderd.").arg(e.name));
                refreshInstalledCache([this, e, safeBar] { if (safeBar) showDetailPage(e); });
            } else {
                refreshInstalledCache();
                if (safeLbl) safeLbl->setText("Verwijderen mislukt.");
            }
            proc->deleteLater();
        });
        proc->start("flatpak", {"uninstall", "-y", "--user", e.flatpakId});
    } else if (!e.aptPkg.isEmpty()) {
        QProcess::startDetached("x-terminal-emulator", {"-e", "sh", "-c", QString("sudo apt remove -y %1; read -p 'Druk op Enter...'").arg(e.aptPkg)});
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

static QString iconCacheFile(const QString &flatpakId)
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/arento/store-icons/" + flatpakId + ".png";
}

static void showIcon(QLabel *badge, const QPixmap &icon)
{
    const int size = badge->width(), pad = qMax(2, size / 14);
    badge->setText(QString());
    badge->setStyleSheet("background: transparent;");
    badge->setPixmap(icon.scaled(size - pad * 2, size - pad * 2, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

// The real logos, once, from the same server the apps come from. Without internet the letters stay.
void StoreAppV2::fetchMissingIcons()
{
    QStringList args{"--fail", "--silent", "--location", "--max-time", "60", "--parallel", "--create-dirs", "--remove-on-error"};
    const qsizetype none = args.size();
    for (const StoreEntry &e : std::as_const(m_catalog))
        if (!e.flatpakId.isEmpty() && !QFile::exists(iconCacheFile(e.flatpakId)))
            args << "-o" << iconCacheFile(e.flatpakId) << "https://dl.flathub.org/repo/appstream/x86_64/icons/128x128/" + e.flatpakId + ".png";
    if (args.size() == none)
        return;
    AsyncProc::run("curl", args, this, [this](int, const QString &, const QString &) {
        for (auto it = m_waitingBadges.cbegin(); it != m_waitingBadges.cend(); ++it) {
            const QPixmap icon(iconCacheFile(it.key()));
            if (it.value() && !icon.isNull())
                showIcon(it.value(), icon);
        }
        m_waitingBadges.clear();
    }, 70000);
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
            iconCacheFile(e.flatpakId),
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
        showIcon(ic, realIcon);
        return ic;
    }

    // 3. Offline / uncached fallback: colorful Fluent monogram badge
    ic->setText(e.monogram);
    ic->setStyleSheet(QString("background: %1; color: white; border-radius: %2px; font-size: %3px; font-weight: bold;")
        .arg(e.colorHex).arg(size / 4).arg(qMax(12, size / 3)));
    if (!e.flatpakId.isEmpty())
        m_waitingBadges.insert(e.flatpakId, ic);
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

    auto *sub = new QLabel(QString("%1  •  %2").arg(e.publisher, e.category), card);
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
    m_detailId.clear();
    m_reshow = [this] { showHomePage(); };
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
    m_detailId.clear();
    m_reshow = [this] { showAppsPage(); };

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
    m_detailId.clear();
    m_reshow = [this] { showGamingPage(); };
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
    bl->addWidget(new QLabel("Speel Windows-games via Steam, Heroic (Epic/GOG), Bottles en Prism Launcher.", banner));
    vl->addWidget(banner);

    // Live Gaming Stack Status + Unified Game Library (Steam / Heroic / Wine Prefixes)
    const Gaming::StackStatus gst = Gaming::probeGamingStack();
    auto *stackCard = new QWidget(page);
    stackCard->setObjectName("detailCard");
    auto *scl = new QVBoxLayout(stackCard);
    scl->setContentsMargins(16, 12, 16, 12);
    scl->setSpacing(6);
    scl->addWidget(new QLabel("<b>Gaming-runtime & GPU</b>", stackCard));
    const auto stackText = [gst](const QString &gpu) {
        return QString("GPU: %1  •  Wine: %2  •  GE-Proton/UMU: %3  •  Vulkan: %4  •  GameMode: %5")
            .arg(gpu,
                 gst.hasWine ? "OK" : "Niet geïnstalleerd",
                 (gst.hasProton && gst.hasUmu) ? "Actief" : (gst.hasProton ? "Proton gevonden" : "Niet gedetecteerd"),
                 gst.hasVulkan ? "OK" : "Nee",
                 gst.hasGameMode ? "OK" : "Nee");
    };
    auto *stLbl = new QLabel(stackText(gst.gpuName), stackCard);
    Gaming::queryGpuName(stLbl, [stLbl, stackText](const QString &gpu) { stLbl->setText(stackText(gpu)); });
    stLbl->setWordWrap(true);
    stLbl->setObjectName("muted");
    scl->addWidget(stLbl);

    const auto games = Gaming::scanInstalledGames();
    if (!games.isEmpty()) {
        scl->addWidget(new QLabel(QString("<b>Jouw verenigde gamebibliotheek (%1)</b>").arg(games.size()), stackCard));
        for (const auto &g : games) {
            auto *grow = new QHBoxLayout();
            if (g.source == "Steam") {
                const QPixmap cover(AppConnect::steamCover(g.prefixPath, g.id.section(':', 1)));
                if (!cover.isNull()) {
                    auto *art = new QLabel(stackCard);
                    art->setPixmap(cover.scaled(48, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                    grow->addWidget(art);
                }
            }
            grow->addWidget(new QLabel(QString("<b>%1</b>  <span style='color:#71717a;'>[%2]</span>").arg(g.name.toHtmlEscaped(), g.source), stackCard), 1);
            auto *playBtn = new QPushButton(g.source == "Wine" ? "Prefix openen" : "Spelen", stackCard);
            playBtn->setObjectName("primaryBtn");
            connect(playBtn, &QPushButton::clicked, this, [g] {
                if (g.source == "Wine") {
                    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
                    env.insert("WINEPREFIX", g.prefixPath);
                    QProcess p;
                    p.setProgram(g.launchCmd);
                    p.setArguments(g.launchArgs);
                    p.setProcessEnvironment(env);
                    p.startDetached();
                } else {
                    QProcess::startDetached(g.launchCmd, g.launchArgs);
                }
            });
            grow->addWidget(playBtn);
            scl->addLayout(grow);
        }
    }

    auto *compatLbl = new QLabel(
        "<b>Eerlijke compatibiliteitsinfo:</b> Duizenden Windows-games draaien uitstekend via Proton/DXVK. "
        "Games met kernel-level anti-cheat (zoals Valorant/Vanguard of Fortnite) werken niet op Arento OS — "
        "controleer status op <b>areweanticheatyet.com</b>. Voor Microsoft Office/Adobe raden we ONLYOFFICE, Krita en Kdenlive aan.",
        stackCard);
    compatLbl->setWordWrap(true);
    compatLbl->setObjectName("muted");
    scl->addWidget(compatLbl);
    vl->addWidget(stackCard);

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
    m_detailId.clear();
    m_reshow = [this] { showLibraryPage(); };
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(24, 20, 24, 28);
    vl->setSpacing(14);

    auto *hdr = new QHBoxLayout();
    hdr->addWidget(new QLabel("<b style='font-size:20px;'>Bibliotheek (Geïnstalleerde apps)</b>", page));
    hdr->addStretch();
    auto *localBtn = new QPushButton(".deb / AppImage / .exe installeren", page);
    localBtn->setObjectName("secBtn");
    connect(localBtn, &QPushButton::clicked, this, &StoreAppV2::installLocalPackage);
    auto *updBtn = new QPushButton("Alles bijwerken (Flathub)", page);
    updBtn->setObjectName("primaryBtn");
    hdr->addWidget(localBtn);
    hdr->addWidget(updBtn);
    vl->addLayout(hdr);

    // Auto-update setting + live update progress bar
    auto *updCard = new QWidget(page);
    updCard->setObjectName("detailCard");
    auto *ucl = new QVBoxLayout(updCard);
    ucl->setContentsMargins(16, 12, 16, 12);
    ucl->setSpacing(6);
    auto *autoUpd = new QCheckBox("Flatpak-apps elke dag automatisch bijwerken (niet via een verbinding met datalimiet)", updCard);
    autoUpd->setChecked(QSettings("Arento", "ArentoOS").value("store/autoUpdate", true).toBool());
    connect(autoUpd, &QCheckBox::toggled, this, [](bool on) {
        QSettings("Arento", "ArentoOS").setValue("store/autoUpdate", on);
    });
    auto *updStatus = new QLabel("Controleren op beschikbare Flatpak-updates...", updCard);
    updStatus->setObjectName("muted");
    auto *updBar = new QProgressBar(updCard);
    updBar->setFixedHeight(6);
    updBar->setTextVisible(false);
    updBar->setRange(0, 0);
    updBar->hide();
    QPointer<QLabel> safeUpdStatus(updStatus);
    QPointer<QPushButton> safeUpdBtn(updBtn);
    QPointer<QProgressBar> safeUpdBar(updBar);
    if (!QStandardPaths::findExecutable("flatpak").isEmpty()) {
        AsyncProc::run("flatpak", {"remote-ls", "--updates", "--app", "--columns=application,name"}, this,
                       [safeUpdStatus](int code, const QString &out, const QString &) {
            if (!safeUpdStatus) return;
            if (code != 0) {
                safeUpdStatus->setText("Alle geïnstalleerde Flatpak-apps kunnen met 1 klik in-app worden bijgewerkt.");
                return;
            }
            const auto lines = out.split('\n', Qt::SkipEmptyParts);
            if (lines.isEmpty())
                safeUpdStatus->setText("Alle Flatpak-apps zijn volledig up-to-date.");
            else
                safeUpdStatus->setText(QString("%1 app-update(s) beschikbaar via Flathub.").arg(lines.size()));
        });
    }
    connect(updBtn, &QPushButton::clicked, this, [this, safeUpdBtn, safeUpdStatus, safeUpdBar] {
        if (safeUpdBtn) safeUpdBtn->setEnabled(false);
        if (safeUpdBar) safeUpdBar->show();
        if (safeUpdStatus) safeUpdStatus->setText("Controleren op updates en bijwerken via Flathub...");
        emit toastRequested("Arento Store", "Flatpak-updates worden op de achtergrond gecontroleerd...");
        QPointer<StoreAppV2> self(this);
        AsyncProc::run("flatpak", {"update", "-y", "--user", "--noninteractive"}, this,
                       [self, safeUpdBtn, safeUpdStatus, safeUpdBar](int code, const QString &, const QString &) {
            if (safeUpdBar) safeUpdBar->hide();
            if (safeUpdBtn) safeUpdBtn->setEnabled(true);
            if (safeUpdStatus) safeUpdStatus->setText(code == 0 ? "Alle apps zijn volledig up-to-date!" : "Updates controleren afgerond.");
            if (self) emit self->toastRequested("Arento Store", code == 0 ? "Alle apps zijn bijgewerkt!" : "Updatecontrole voltooid.");
        });
    });
    ucl->addWidget(autoUpd);
    ucl->addWidget(updStatus);
    ucl->addWidget(updBar);
    vl->addWidget(updCard);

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
    m_detailId.clear();
    m_reshow = [this, query] { showSearchPage(query); };
    const QString q = query.toLower();
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(24, 20, 24, 28);
    vl->setSpacing(14);
    vl->addWidget(new QLabel(QString("<b style='font-size:18px;'>Resultaten voor \"%1\"</b>").arg(query.toHtmlEscaped()), page));

    auto *grid = new QGridLayout();
    grid->setSpacing(12);
    int idx = 0;
    for (const auto &e : m_catalog) {
        if (fuzzyMatch(q, e.name) || fuzzyMatch(q, e.shortDesc) || fuzzyMatch(q, e.category)) {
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
    QPointer<QPushButton> safeFhBtn(fhBtn);
    QPointer<QVBoxLayout> safeFhResults(fhResults);
    QPointer<QWidget> safeFlathubBox(flathubBox);
    connect(fhBtn, &QPushButton::clicked, flathubBox, [this, query, safeFhBtn, safeFhResults, safeFlathubBox] {
        if (!safeFhBtn || !safeFhResults || !safeFlathubBox) return;
        safeFhBtn->setText("Zoeken op Flathub...");
        safeFhBtn->setEnabled(false);
        m_liveSearchQuery = query; // a page rebuild (cache refresh) repeats this search
        AsyncProc::run("flatpak", {"search", "--columns=name,description,application", "--", query}, safeFlathubBox,
                       [this, query, safeFhBtn, safeFhResults, safeFlathubBox](int code, const QString &out, const QString &err) {
            if (!safeFhBtn || !safeFhResults || !safeFlathubBox) return;
            // A new search replaces the rows of the previous one
            while (QLayoutItem *item = safeFhResults->takeAt(0)) {
                if (QLayout *row = item->layout()) {
                    while (QLayoutItem *cell = row->takeAt(0)) {
                        if (cell->widget()) cell->widget()->deleteLater();
                        delete cell;
                    }
                }
                if (item->widget()) item->widget()->deleteLater();
                delete item;
            }
            safeFhBtn->setEnabled(true); // search again, also after a failure
            if (code != 0) {
                safeFhBtn->setText(QString("Opnieuw zoeken op Flathub naar \"%1\"...").arg(query));
                auto *fail = new QLabel(safeFlathubBox);
                fail->setTextFormat(Qt::PlainText);
                fail->setText("Zoeken op Flathub is mislukt. " + err.left(120));
                fail->setWordWrap(true);
                safeFhResults->addWidget(fail);
                return;
            }
            safeFhBtn->setText("Flathub-resultaten (opnieuw zoeken)");
            const auto lines = out.split('\n', Qt::SkipEmptyParts);
            int shown = 0;
            for (const QString &ln : lines) {
                if (shown >= 8) break;
                const auto cols = ln.split('\t');
                if (cols.size() < 3) continue;
                const QString name = cols[0].trimmed();
                const QString desc = cols[1].trimmed();
                const QString appId = cols[2].trimmed();
                auto *row = new QHBoxLayout();
                row->addWidget(new QLabel(QString("<b>%1</b> — <span style='color:#71717a;'>%2</span>")
                                              .arg(name.toHtmlEscaped(), desc.left(70).toHtmlEscaped()),
                                          safeFlathubBox), 1);
                auto *ib = new QPushButton("Installeren", safeFlathubBox);
                ib->setObjectName("primaryBtn");
                connect(ib, &QPushButton::clicked, this, [this, name, desc, appId] {
                    StoreEntry remote;
                    remote.id = appId;
                    remote.name = name;
                    remote.shortDesc = desc;
                    remote.flatpakId = appId;
                    enqueueInstall(remote);
                });
                row->addWidget(ib);
                safeFhResults->addLayout(row);
                ++shown;
            }
            if (shown == 0)
                safeFhResults->addWidget(new QLabel("Geen extra pakketten gevonden op Flathub.", safeFlathubBox));
        });
    });
    fl->addWidget(fhBtn);
    fl->addLayout(fhResults);
    vl->addWidget(flathubBox);
    vl->addStretch();
    setContentWidget(page);
    // Rebuilt after an install: show the Flathub results of this query again
    if (m_liveSearchQuery == query)
        QTimer::singleShot(0, fhBtn, &QPushButton::click);
}

// Store name plus the package source the installation really uses
static QString storeSourceLabel(const StoreEntry &entry)
{
    if (!entry.flatpakId.isEmpty())
        return QStringLiteral("Arento Store (Flathub)");
    if (!entry.aptPkg.isEmpty())
        return QStringLiteral("Arento Store (APT)");
    return QStringLiteral("Arento Store");
}

void StoreAppV2::showDetailPage(const StoreEntry &entry)
{
    const bool inst = isInstalled(entry);
    m_detailId = entry.id;
    m_detailInstalled = inst;
    m_reshow = [this, entry] { showDetailPage(entry); };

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
    info->addWidget(new QLabel(QString("%1  •  %2").arg(entry.publisher, entry.category), heroCard));
    auto *licLbl = new QLabel(QString("Licentie: %1  •  Bron: %2")
        .arg(entry.license, storeSourceLabel(entry)), heroCard);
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

    if (!inst && !entry.flatpakId.isEmpty()) {
        auto *qBtn = new QPushButton("+ In wachtrij", heroCard);
        qBtn->setObjectName("secBtn");
        connect(qBtn, &QPushButton::clicked, this, [this, entry] { enqueueInstall(entry); });
        btnRow->addWidget(qBtn);
    }

    if (inst) {
        auto *rmBtn = new QPushButton("Verwijderen", heroCard);
        rmBtn->setObjectName("dangerBtn");
        connect(rmBtn, &QPushButton::clicked, this, [this, entry, progBar, statusLbl, rmBtn] {
            uninstallEntry(entry, progBar, statusLbl, rmBtn);
        });
        btnRow->addWidget(rmBtn);
        const QString data = QDir::homePath() + "/.var/app/" + entry.flatpakId;
        if (StorePro::isValidFlatpakId(entry.flatpakId) && QDir(data).exists()) {
            auto *resetBtn = new QPushButton("Opnieuw instellen", heroCard);
            resetBtn->setObjectName("secBtn");
            resetBtn->setToolTip("De app begint opnieuw, zonder instellingen en aanmeldingen");
            connect(resetBtn, &QPushButton::clicked, this, [this, entry, data, statusLbl] {
                if (QMessageBox::question(this, "Arento Store", QString("Alle gegevens en instellingen van %1 naar de Prullenbak verplaatsen?").arg(entry.name.toHtmlEscaped())) != QMessageBox::Yes)
                    return;
                AsyncProc::run("flatpak", {"kill", entry.flatpakId}, statusLbl, [data, statusLbl](int, const QString &, const QString &) {
                    statusLbl->setText(QFile::moveToTrash(data) ? "De app begint de volgende keer opnieuw" : "De gegevens konden niet worden verplaatst");
                });
            });
            btnRow->addWidget(resetBtn);
        }
    }
    btnRow->addStretch();

    auto *metaLbl = new QLabel(entry.flatpakId.isEmpty() ? "Bron: " + storeSourceLabel(entry) : QStringLiteral("Versie en grootte laden..."), heroCard);
    metaLbl->setObjectName("muted");

    info->addSpacing(6);
    info->addLayout(btnRow);
    info->addWidget(progBar);
    info->addWidget(statusLbl);
    info->addWidget(metaLbl);
    hl->addLayout(info, 1);
    vl->addWidget(heroCard);

    // Screenshot Carousel Card (loaded asynchronously from Flathub AppStream API)
    auto *shotsCard = new QWidget(page);
    shotsCard->setObjectName("detailCard");
    auto *scl = new QVBoxLayout(shotsCard);
    scl->setContentsMargins(20, 16, 20, 16);
    scl->setSpacing(10);
    scl->addWidget(new QLabel("<b style='font-size:15px;'>Schermafbeeldingen</b>", shotsCard));
    auto *shotsScroll = new QScrollArea(shotsCard);
    shotsScroll->setFixedHeight(192);
    shotsScroll->setWidgetResizable(true);
    shotsScroll->setFrameShape(QFrame::NoFrame);
    shotsScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *shotsRow = new QWidget(shotsScroll);
    auto *srl = new QHBoxLayout(shotsRow);
    srl->setContentsMargins(0, 0, 0, 0);
    srl->setSpacing(12);
    auto *sLoad = new QLabel("Schermafbeeldingen ophalen van Flathub...", shotsRow);
    sLoad->setObjectName("shotsStatus");
    sLoad->setObjectName("muted");
    srl->addWidget(sLoad);
    auto *shimmer = new UxOobe::ShimmerSkeletonWidget(4, shotsRow);
    shimmer->setMinimumWidth(280);
    srl->addWidget(shimmer);
    srl->addStretch();
    shotsScroll->setWidget(shotsRow);
    scl->addWidget(shotsScroll);
    if (entry.flatpakId.isEmpty())
        shotsCard->hide();
    vl->addWidget(shotsCard);

    auto *descCard = new QWidget(page);
    descCard->setObjectName("detailCard");
    auto *dl = new QVBoxLayout(descCard);
    dl->setContentsMargins(24, 18, 24, 18);
    dl->setSpacing(8);
    dl->addWidget(new QLabel("<b style='font-size:15px;'>Beschrijving &amp; Release Notes</b>", descCard));
    auto *body = new QLabel(entry.longDesc, descCard);
    body->setWordWrap(true);
    body->setStyleSheet("font-size: 13px; line-height: 1.4;");
    auto *relLbl = new QLabel("", descCard);
    relLbl->setWordWrap(true);
    relLbl->setObjectName("muted");
    dl->addWidget(body);
    dl->addWidget(relLbl);
    vl->addWidget(descCard);

    // Flatseal-style Sandbox Permissions Card for Flatpak apps
    if (!entry.flatpakId.isEmpty()) {
        auto *permCard = new QWidget(page);
        permCard->setObjectName("detailCard");
        auto *pl = new QVBoxLayout(permCard);
        pl->setContentsMargins(24, 18, 24, 18);
        pl->setSpacing(8);
        pl->addWidget(new QLabel("<b style='font-size:15px;'>Permissies &amp; Privacy (Flatpak Sandbox)</b>", permCard));
        auto *pGrid = new QGridLayout();
        pGrid->setSpacing(8);
        // Disabled and unchecked until the real permissions are known
        QList<QCheckBox *> boxes;
        const QStringList labels = {"Toegang tot Thuismap (bestanden)", "Netwerk- en internettoegang",
                                    "Audio & Microfoon (PulseAudio)", "GPU-hardwareversnelling (DRI)"};
        for (int i = 0; i < labels.size(); ++i) {
            auto *chk = new QCheckBox(labels[i], permCard);
            chk->setEnabled(false);
            chk->setToolTip("Beschikbaar zodra de app is geïnstalleerd en de rechten zijn gelezen");
            boxes << chk;
            pGrid->addWidget(chk, i / 2, i % 2);
        }
        pl->addLayout(pGrid);
        vl->addWidget(permCard);
        loadPermissionsAsync(entry.flatpakId, boxes);

        loadRemoteDetailsAsync(entry, metaLbl, relLbl, shotsRow);
    }

    vl->addStretch();
    setContentWidget(page);
    refreshInstalledCache(); // redraws when the status turns out to be different
}

void StoreAppV2::loadPermissionsAsync(const QString &fid, const QList<QCheckBox *> &boxes)
{
    if (QStandardPaths::findExecutable("flatpak").isEmpty() || boxes.size() != 4)
        return;
    QList<QPointer<QCheckBox>> safe;
    for (QCheckBox *b : boxes)
        safe << b;

    // `flatpak info --show-permissions` is the effective state (metadata + system and user overrides
    // already merged); the original request of the app comes from `--show-metadata`
    auto effective = std::make_shared<StorePro::FlatpakContext>();
    auto original = std::make_shared<StorePro::FlatpakContext>();
    auto apply = [this, fid, safe, effective, original] {
        struct Perm { QString key; QStringList names; QString onFlag; QString offFlag; QString fallback; };
        const QList<Perm> perms = {
            {"filesystems", {"home", "host"}, "--filesystem=", "--nofilesystem=", "home"},
            {"shared",      {"network"},      "--share=",      "--unshare=",      "network"},
            {"sockets",     {"pulseaudio"},   "--socket=",     "--nosocket=",     "pulseaudio"},
            {"devices",     {"dri", "all"},   "--device=",     "--nodevice=",     "dri"},
        };
        for (int i = 0; i < perms.size(); ++i) {
            QCheckBox *chk = safe[i];
            if (!chk) return;
            const Perm p = perms[i];
            const QStringList now = StorePro::flatpakGrants({*effective}, p.key, p.names);
            // Switching back on restores what the app itself asks for ("home:ro" stays read-only)
            QStringList own = StorePro::flatpakGrants({*original}, p.key, p.names);
            if (own.isEmpty())
                own = QStringList{p.fallback};
            const QStringList restore = now.isEmpty() ? own : now;
            chk->setChecked(!now.isEmpty());
            chk->setEnabled(true);
            chk->setToolTip(now.isEmpty() ? QString("Niet toegestaan") : "Toegestaan: " + now.join(", "));
            // Last state that flatpak confirmed: a failed change goes back to it
            auto confirmed = std::make_shared<bool>(!now.isEmpty());
            connect(chk, &QCheckBox::toggled, this, [this, fid, p, restore, chk, confirmed](bool on) {
                chk->setEnabled(false); // one change at a time per box
                QStringList args = {"override", "--user"};
                for (const QString &token : restore)
                    args << (on ? p.onFlag + token : p.offFlag + token.section(':', 0, 0));
                args << fid;
                QPointer<QCheckBox> box(chk);
                AsyncProc::run("flatpak", args, this, [this, fid, args, restore, box, on, confirmed](int code, const QString &, const QString &) {
                    if (code == 0)
                        *confirmed = on;
                    if (box) {
                        if (code != 0) {
                            const QSignalBlocker block(box);
                            box->setChecked(*confirmed);
                        } else {
                            box->setToolTip(on ? "Toegestaan: " + restore.join(", ") : QString("Niet toegestaan"));
                        }
                        box->setEnabled(true);
                    }
                    if (code == 0)
                        emit toastRequested("Permissies bijgewerkt", QString("%1: %2").arg(fid, args.mid(2, args.size() - 3).join(' ')));
                    else
                        emit toastRequested("Arento Store", QString("Permissies van %1 konden niet worden gewijzigd.").arg(fid));
                });
            });
        }
    };

    // The boxes are the context: leaving the page cancels the queries
    QCheckBox *ctx = boxes.first();
    AsyncProc::run("flatpak", {"info", "--show-permissions", fid}, ctx,
                   [ctx, fid, effective, original, apply](int code, const QString &out, const QString &) {
        if (code != 0) return; // not installed
        *effective = StorePro::parseFlatpakContext(out);
        AsyncProc::run("flatpak", {"info", "--show-metadata", fid}, ctx,
                       [effective, original, apply](int metaCode, const QString &meta, const QString &) {
            if (metaCode == 0)
                *original = StorePro::parseFlatpakContext(meta);
            apply(); // without the metadata the restore falls back to the plain permission
        });
    });
}

void StoreAppV2::enqueueInstall(const StoreEntry &e)
{
    if (AccessSettings::childAge() > 0 && StorePro::isValidFlatpakId(e.flatpakId) && !m_ageOk.contains(e.flatpakId)) {
        checkAge(e, [this, e] { enqueueInstall(e); });
        return;
    }
    // The Flatpak is the identity: a catalog entry and a live Flathub result can be the same app
    const auto keyOf = [](const StoreEntry &s) { return s.flatpakId.isEmpty() ? s.id : s.flatpakId; };
    if (m_queueRunning && m_runningId == keyOf(e)) {
        emit toastRequested("Downloadwachtrij", QString("%1 wordt al geïnstalleerd.").arg(e.name));
        return;
    }
    for (const auto &q : m_queue) {
        if (keyOf(q) == keyOf(e)) return;
    }
    m_queue.append(e);
    emit toastRequested("Downloadwachtrij", QString("%1 toegevoegd aan de wachtrij (%2 in totaal).").arg(e.name).arg(m_queue.size()));
    if (!m_queueRunning && !m_queuePaused)
        processQueueNext();
    else if (m_queueLbl && !m_queuePaused)
        m_queueLbl->setText(QString("Installeren... (%1 app(s) in wachtrij)").arg(m_queue.size()));
}

void StoreAppV2::processQueueNext()
{
    if (m_queue.isEmpty()) {
        m_queueRunning = false;
        m_runningId.clear();
        if (m_queueBanner) m_queueBanner->hide();
        refreshInstalledCache();
        return;
    }
    m_queueRunning = true;
    m_queueCancelled = false;
    m_queuePaused = false;
    const StoreEntry cur = m_queue.takeFirst();
    m_runningId = cur.flatpakId.isEmpty() ? cur.id : cur.flatpakId;
    if (m_queueBanner && m_queueLbl) {
        m_queueLbl->setText(QString("Installeren: %1  (nog %2 in wachtrij)").arg(cur.name).arg(m_queue.size()));
        m_queueBar->setRange(0, 0);
        m_pauseBtn->setText("Pauzeren");
        m_pauseBtn->setEnabled(true);
        m_queueBanner->show();
    }
    auto *proc = new QProcess(this);
    m_queueProc = proc;
    connect(proc, &QProcess::errorOccurred, this, [this, proc, cur](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart) return;
        proc->deleteLater();
        emit toastRequested("Arento Store", QString("Kon %1 niet installeren (flatpak ontbreekt).").arg(cur.name));
        processQueueNext();
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, cur](int code, QProcess::ExitStatus st) {
        proc->deleteLater();
        refreshInstalledCache();
        if (st == QProcess::NormalExit && code == 0) {
            emit toastRequested("Arento Store", QString("%1 is geïnstalleerd!").arg(cur.name));
        } else if (m_queuePaused) {
            m_queue.prepend(cur); // what is already downloaded is used when it continues
        } else if (m_queueCancelled) {
            emit toastRequested("Arento Store", QString("Installatie van %1 is geannuleerd.").arg(cur.name));
        } else {
            const QString why = QString::fromUtf8(proc->readAllStandardError()).trimmed().section('\n', -1);
            emit toastRequested("Arento Store", QString("Installatie van %1 is mislukt. %2").arg(cur.name, why).trimmed());
        }
        if (m_queuePaused && !m_queue.isEmpty()) {
            m_queueRunning = false;
            m_runningId.clear();
            m_queueLbl->setText(QString("Gepauzeerd (%1 app(s) in wachtrij)").arg(m_queue.size()));
            m_queueBar->setRange(0, 1);
            m_pauseBtn->setText("Hervatten");
            m_pauseBtn->setEnabled(true);
            return;
        }
        m_queuePaused = false;
        processQueueNext();
    });
    if (!StorePro::isValidFlatpakId(cur.flatpakId)) {
        proc->deleteLater();
        processQueueNext();
        return;
    }
    // The Flathub remote may not exist yet (fresh installation); the ID is passed as $1, never spliced
    proc->start("sh", {"-c",
                       "flatpak remote-add --if-not-exists --user flathub https://dl.flathub.org/repo/flathub.flatpakrepo"
                       " && exec flatpak install -y --user --noninteractive -- flathub \"$1\"",
                       "sh", cur.flatpakId});
}

void StoreAppV2::installLocalPackage()
{
    const QString path = QFileDialog::getOpenFileName(
        this, "Lokaal pakket installeren", QDir::homePath() + "/Downloads",
        "Alle pakketten (*.deb *.AppImage *.exe *.msi);;Debian-pakket (*.deb);;AppImage (*.AppImage);;Windows-installer (*.exe *.msi)");
    if (path.isEmpty()) return;

    const QFileInfo fi(path);
    const QString lower = path.toLower();
    if (lower.endsWith(".appimage")) {
        const QString appDir = QDir::homePath() + "/Applications";
        QDir().mkpath(appDir);
        const QString dst = QDir(appDir).filePath(fi.fileName());
        const bool sameFile = QFileInfo(path) == QFileInfo(dst);
        if (!sameFile) {
            QFile::remove(dst);
            if (!QFile::copy(path, dst)) {
                emit toastRequested("AppImage fout", QString("Kon %1 niet kopiëren naar ~/Applications.").arg(fi.fileName()));
                return;
            }
        }
        QFile::setPermissions(dst, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                                 | QFileDevice::ReadGroup | QFileDevice::ExeGroup);
        // Auto-integrate into Start Menu (.desktop) with Freedesktop Desktop Entry escaping
        auto stripCtrl = [](QString s) {
            s.remove(QRegularExpression(QStringLiteral("[\\r\\n\\x00]")));
            return s;
        };
        auto escExecArg = [&](QString s) {
            s = stripCtrl(s);
            s.replace('\\', "\\\\").replace('"', "\\\"").replace('$', "\\$").replace('`', "\\`").replace('%', "%%");
            return s;
        };
        const QString deskDir = QDir::homePath() + "/.local/share/applications";
        QDir().mkpath(deskDir);
        QString safeDeskBase = stripCtrl(fi.completeBaseName());
        safeDeskBase.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]")), "_");
        if (safeDeskBase.isEmpty()) safeDeskBase = QStringLiteral("arento-appimage");
        QFile df(QDir(deskDir).filePath(safeDeskBase + ".desktop"));
        if (df.open(QIODevice::WriteOnly | QIODevice::Text)) {
            df.write(QString("[Desktop Entry]\nType=Application\nName=%1\nExec=\"%2\"\nTerminal=false\n")
                         .arg(stripCtrl(fi.completeBaseName()), escExecArg(dst)).toUtf8());
        }
        QProcess::startDetached(dst, {});
        emit toastRequested("AppImage geïntegreerd", QString("%1 is toegevoegd aan ~/Applications en gestart.").arg(fi.fileName()));
    } else if (lower.endsWith(".deb")) {
        emit toastRequested("Installatiepakket", QString("%1 installeren...").arg(fi.fileName()));
        // Pass path as positional $1 to sh -c (never interpolate into shell string) and use -- before path.
        QProcess::startDetached("x-terminal-emulator", {
            "-e", "sh", "-c",
            "sudo apt-get install -y -- \"$1\"; read -p 'Klaar. Druk op Enter...'",
            "sh", path
        });
    } else if (lower.endsWith(".msi") || lower.endsWith(".exe")) {
        Gaming::launchWindowsBinary(path, this);
    }
}

void StoreAppV2::loadRemoteDetailsAsync(const StoreEntry &e, QLabel *metaLbl, QLabel *relLbl, QWidget *shotsRow)
{
    QPointer<QLabel> pMeta(metaLbl);
    QPointer<QLabel> pRel(relLbl);
    QPointer<QWidget> pShots(shotsRow);
    const QString fid = e.flatpakId;

    // 1. Fetch version, download size & installed size via flatpak remote-info
    auto *infoProc = new QProcess(this);
    connect(infoProc, &QProcess::errorOccurred, this, [infoProc, pMeta](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            if (pMeta) pMeta->setText("Bron: Flathub (Flatpak — metadata niet beschikbaar)");
            infoProc->deleteLater();
        }
    });
    connect(infoProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [infoProc, pMeta](int, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(infoProc->readAllStandardOutput());
        infoProc->deleteLater();
        if (!pMeta) return;
        QString ver, dlSz, instSz;
        for (const QString &ln : out.split('\n')) {
            const QString t = ln.trimmed();
            if (t.startsWith("Version:")) ver = t.mid(8).trimmed();
            else if (t.startsWith("Download:")) dlSz = t.mid(9).trimmed();
            else if (t.startsWith("Installed:")) instSz = t.mid(10).trimmed();
        }
        QStringList parts;
        if (!ver.isEmpty()) parts << ("Versie: " + ver);
        if (!dlSz.isEmpty()) parts << ("Download: " + dlSz);
        if (!instSz.isEmpty()) parts << ("Geïnstalleerd: " + instSz);
        pMeta->setText(parts.isEmpty() ? "Bron: Flathub (Flatpak)" : parts.join("  •  "));
    });
    infoProc->start("flatpak", {"remote-info", "--user", "flathub", fid});

    // 2. Fetch screenshots & release notes from Flathub API v2
    auto setShotsPlaceholder = [](const QPointer<QWidget> &shotsW, const QString &text) {
        if (!shotsW) return;
        qDeleteAll(shotsW->findChildren<UxOobe::ShimmerSkeletonWidget *>());
        auto *hl = qobject_cast<QHBoxLayout *>(shotsW->layout());
        if (!hl || hl->count() < 1) return;
        if (auto *lbl = qobject_cast<QLabel *>(hl->itemAt(0)->widget())) {
            if (lbl->objectName() == "shotsStatus")
                lbl->setText(text);
        }
    };
    auto *apiProc = new QProcess(this);
    connect(apiProc, &QProcess::errorOccurred, this, [apiProc, pShots, setShotsPlaceholder](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            setShotsPlaceholder(pShots, "Schermafbeeldingen niet beschikbaar (curl ontbreekt).");
            apiProc->deleteLater();
        }
    });
    connect(apiProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, apiProc, fid, pRel, pShots, setShotsPlaceholder](int code, QProcess::ExitStatus) {
        const QByteArray raw = apiProc->readAllStandardOutput();
        apiProc->deleteLater();
        if (code != 0 || raw.isEmpty()) {
            setShotsPlaceholder(pShots, "Schermafbeeldingen niet beschikbaar.");
            return;
        }
        const auto obj = QJsonDocument::fromJson(raw).object();

        // Release notes
        if (pRel) {
            const auto rels = obj.value("releases").toArray();
            if (!rels.isEmpty()) {
                const auto r0 = rels.first().toObject();
                const QString rv = r0.value("version").toString();
                if (!rv.isEmpty())
                    pRel->setText(QString("Laatste release op Flathub: versie %1").arg(rv));
            }
        }

        // Download up to 3 screenshots into ~/.cache/arento/store_shots/
        if (!pShots) return;
        const auto shots = obj.value("screenshots").toArray();
        const QString cacheDir = QDir::homePath() + "/.cache/arento/store_shots";
        QDir().mkpath(cacheDir);
        int count = 0;
        bool clearedPlaceholder = false;
        auto pendingDls = std::make_shared<int>(0);
        auto loadedShots = std::make_shared<int>(0);
        for (const auto &sv : shots) {
            if (count >= 3) break;
            const auto sizes = sv.toObject().value("sizes").toArray();
            QString imgUrl;
            for (const auto &sz : sizes) {
                const QString u = sz.toObject().value("src").toString();
                if (!u.isEmpty()) { imgUrl = u; if (u.contains("752x")) break; }
            }
            if (imgUrl.isEmpty()) continue;
            const QString localFile = QDir(cacheDir).filePath(QString("%1_%2.png").arg(fid).arg(count));
            auto renderShot = [pShots, &clearedPlaceholder, loadedShots](const QString &file) {
                if (!pShots) return;
                auto *hl = qobject_cast<QHBoxLayout *>(pShots->layout());
                if (!hl) return;
                if (!clearedPlaceholder) {
                    clearedPlaceholder = true;
                    while (QLayoutItem *it = hl->takeAt(0)) {
                        if (it->widget()) it->widget()->deleteLater();
                        delete it;
                    }
                    hl->addStretch();
                }
                QPixmap pm(file);
                if (!pm.isNull()) {
                    ++(*loadedShots);
                    auto *lbl = new QLabel(pShots);
                    lbl->setPixmap(pm.scaled(290, 174, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                    lbl->setStyleSheet("border: 1px solid rgba(128,128,128,55); border-radius: 8px; padding: 2px;");
                    hl->insertWidget(hl->count() - 1, lbl);
                }
            };
            if (QFile::exists(localFile)) {
                renderShot(localFile);
            } else {
                ++(*pendingDls);
                auto *dl = new QProcess(this);
                auto onDlDone = [pShots, pendingDls, loadedShots, setShotsPlaceholder]() {
                    if (--(*pendingDls) == 0 && *loadedShots == 0)
                        setShotsPlaceholder(pShots, "Schermafbeeldingen konden niet worden geladen.");
                };
                connect(dl, &QProcess::errorOccurred, this, [dl, onDlDone](QProcess::ProcessError err) {
                    if (err == QProcess::FailedToStart) {
                        dl->deleteLater();
                        onDlDone();
                    }
                });
                connect(dl, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                        [dl, pShots, localFile, loadedShots, onDlDone](int dc, QProcess::ExitStatus) {
                    dl->deleteLater();
                    if (dc == 0 && pShots && QFile::exists(localFile)) {
                        qDeleteAll(pShots->findChildren<UxOobe::ShimmerSkeletonWidget *>());
                        auto *hl = qobject_cast<QHBoxLayout *>(pShots->layout());
                        if (hl) {
                            if (hl->count() >= 1 && qobject_cast<QLabel *>(hl->itemAt(0)->widget())
                                && qobject_cast<QLabel *>(hl->itemAt(0)->widget())->objectName() == "shotsStatus") {
                                hl->itemAt(0)->widget()->deleteLater();
                            }
                            QPixmap pm(localFile);
                            if (!pm.isNull()) {
                                ++(*loadedShots);
                                auto *lbl = new QLabel(pShots);
                                lbl->setPixmap(pm.scaled(290, 174, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                                lbl->setStyleSheet("border: 1px solid rgba(128,128,128,55); border-radius: 8px; padding: 2px;");
                                hl->insertWidget(qMax(0, hl->count() - 1), lbl);
                            }
                        }
                    }
                    onDlDone();
                });
                const QUrl parsedImg(imgUrl);
                if (!parsedImg.isValid() || parsedImg.scheme() != QLatin1String("https") || parsedImg.host().isEmpty()) {
                    dl->deleteLater();
                    onDlDone();
                    continue;
                }
                dl->start("curl", {"-sL", "--proto", "=https", "--proto-redir", "=https",
                                   "--max-time", "5", "-o", localFile, "--", imgUrl});
            }
            ++count;
        }
        if (*pendingDls == 0 && *loadedShots == 0)
            setShotsPlaceholder(pShots, "Geen schermafbeeldingen beschikbaar.");
    });
    apiProc->start("curl", {"-sL", "--proto", "=https", "--proto-redir", "=https",
                            "--max-time", "4", "--",
                            "https://flathub.org/api/v2/appstream/" + QString::fromUtf8(QUrl::toPercentEncoding(fid))});
}
