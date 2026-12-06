#include "startmenu.h"
#include "icons.h"
#include "acrylic.h"
#include "appindex.h"
#include <QDialog>
#include <QListWidget>
#include <QPainter>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QProcess>
#include <QMenu>
#include <QDir>
#include <QFileInfo>
#include <QFontMetrics>
#include <QList>

StartMenu::StartMenu(QWidget *parent)
    : QWidget(parent)
    , m_search(new QLineEdit(this))
{
    setFixedSize(880, 640);
    setAttribute(Qt::WA_TranslucentBackground);

    auto *shellRow = new QHBoxLayout(this);
    shellRow->setContentsMargins(0, 0, 0, 0);
    shellRow->setSpacing(10);

    // ---- LEFT MAIN START PANEL ----
    m_mainPanel = new QWidget(this);
    auto *mainPanel = m_mainPanel;
    mainPanel->setObjectName("startMain");

    auto *outer = new QVBoxLayout(mainPanel);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *body = new QWidget(mainPanel);
    auto *root = new QVBoxLayout(body);
    root->setContentsMargins(24, 20, 24, 12);
    root->setSpacing(12);

    m_search->setParent(body);
    m_search->setPlaceholderText("Zoeken naar apps, instellingen en documenten");
    root->addWidget(m_search);

    // Vastgemaakt header
    auto *pinHeader = new QHBoxLayout;
    auto *pinnedLbl = new QLabel("<b>Vastgemaakt</b>", body);
    pinnedLbl->setStyleSheet("font-size: 13px;");
    auto *lessBtn = new QPushButton("Minder weergeven \u2303", body);
    lessBtn->setObjectName("pillSmall");
    lessBtn->setFocusPolicy(Qt::NoFocus);
    pinHeader->addWidget(pinnedLbl);
    pinHeader->addStretch();
    pinHeader->addWidget(lessBtn);
    root->addLayout(pinHeader);

    // 6-column Pinned grid
    struct App { const char *label; const char *id; QIcon icon; };
    const App apps[] = {
        {"Instellingen", "settings",   WinIcons::settings(34)},
        {"Verkenner",    "explorer",   WinIcons::explorer(34)},
        {"Browser",      "browser",    WinIcons::browser(34)},
        {"Terminal",     "terminal",   WinIcons::terminal(34)},
        {"Rekenmachine", "calculator", WinIcons::calculator(34)},
        {"Kladblok",     "notepad",    WinIcons::notepad(34)},
        {"Taakbeheer",   "taskmgr",    WinIcons::settings(34)},
        {"Arento Store", "store",      WinIcons::store(34)},
        {"ONLYOFFICE",   "onlyoffice", WinIcons::fileDoc(34)},
        {"Foto's",       "photos",     WinIcons::weather(34)},
        {"Paint",        "paint",      WinIcons::notepad(34)},
        {"Klok",         "clock",      WinIcons::bell(34, QColor("#0067c0"))},
        {"Knipprogramma","snip",       WinIcons::search(34, QColor("#0067c0"))},
        {"Plaknotities", "sticky",     WinIcons::notepad(34)},
        {"Recorder",     "recorder",   WinIcons::volume(34, QColor("#dc2626"))},
        {"Schijfbeheer", "disks",      WinIcons::thisPc(34)},
        {"Camera",       "camera",     WinIcons::fluentGlyph("camera", 34, QColor("#0067c0"))},
        {"Deze pc",      "thispc",     WinIcons::thisPc(34)},
        {"Prullenbak",   "trash",      WinIcons::trash(34)},
        {"Meer apps",    "folder:more",WinIcons::folder(34)},
    };
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(6);
    QList<QToolButton *> appButtons;
    int idx = 0;
    for (const auto &a : apps) {
        auto *b = new QToolButton(body);
        b->setText(a.label);
        b->setIcon(a.icon);
        b->setIconSize(QSize(32, 32));
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setFixedSize(92, 74);
        b->setFocusPolicy(Qt::NoFocus);
        const QString id = a.id;
        connect(b, &QToolButton::clicked, this, [this, b, id] {
            if (id == "folder:more") {
                QMenu fm(this);
                struct SubItem { const char *name; const char *appId; };
                static const SubItem kFolderApps[] = {
                    {"Arento AI (Lokaal)", "ai"},
                    {"Mediaspeler", "mediaplayer"},
                    {"Weer", "weather"},
                    {"Kaarten", "maps"},
                    {"Contacten", "contacts"},
                    {"Mail & Agenda", "mail"},
                    {"Telefoonkoppeling", "phonelink"},
                    {"Extern bureaublad (RDP)", "rdp"},
                    {"Logboeken", "eventviewer"},
                    {"Apparaatbeheer", "devicemanager"},
                    {"Services (systemd)", "services"},
                    {"Crash-rapportage", "crashes"},
                    {"Feedback-hub", "feedback"},
                    {"Tips & Aan de slag", "tips"},
                };
                for (const auto &si : kFolderApps) {
                    fm.addAction(QString::fromUtf8(si.name), this, [this, aid = QString::fromUtf8(si.appId)] {
                        hide();
                        emit openAppRequested(aid);
                    });
                }
                fm.exec(b->mapToGlobal(QPoint(0, b->height())));
                return;
            }
            hide();
            emit openAppRequested(id);
        });
        grid->addWidget(b, idx / 6, idx % 6);
        appButtons << b;
        ++idx;
    }
    root->addLayout(grid);

    // Recent header (3 columns like screenshot 16)
    auto *recHeader = new QHBoxLayout;
    auto *recLbl = new QLabel("<b>Recent</b>", body);
    recLbl->setStyleSheet("font-size: 13px;");
    auto *moreBtn = new QPushButton("Alles weergeven  \u203A", body);
    moreBtn->setObjectName("pillSmall");
    moreBtn->setFocusPolicy(Qt::NoFocus);
    connect(moreBtn, &QPushButton::clicked, this, [this] {
        hide();
        emit openAppRequested("explorer");
    });
    recHeader->addWidget(recLbl);
    recHeader->addStretch();
    recHeader->addWidget(moreBtn);
    root->addLayout(recHeader);

    auto *recGrid = new QGridLayout;
    recGrid->setHorizontalSpacing(8);
    recGrid->setVerticalSpacing(4);
    QFileInfoList recentEntries;
    // Prefer real freedesktop recently-used.xbel documents; supplement with recent home files
    for (const QString &rp : AppIndex::recentFiles(6))
        recentEntries << QFileInfo(rp);
    if (recentEntries.size() < 6) {
        QDir home(QDir::homePath());
        for (const QFileInfo &fi : home.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::Time)) {
            if (recentEntries.size() >= 6) break;
            recentEntries << fi;
        }
    }
    int rIdx = 0;
    for (const QFileInfo &fi : recentEntries) {
        if (rIdx >= 6) break;
        const QString shortName = QFontMetrics(font()).elidedText(fi.fileName(), Qt::ElideRight, 130);
        auto *rb = new QPushButton(QString(" %1").arg(shortName), body);
        rb->setIcon(fi.isDir() ? WinIcons::folder(20) : WinIcons::fileDoc(20));
        rb->setIconSize(QSize(20, 20));
        rb->setFixedHeight(38);
        rb->setFocusPolicy(Qt::NoFocus);
        rb->setToolTip(fi.absoluteFilePath());
        rb->setStyleSheet(
            "QPushButton { color: #1a1a1a; background: transparent; border: none; border-radius: 6px; padding: 4px 8px; text-align: left; font-size: 11px; }"
            "QPushButton:hover { background: rgba(0, 0, 0, 10); }");
        const QString fullPath = fi.absoluteFilePath();
        const bool isDir = fi.isDir();
        connect(rb, &QPushButton::clicked, this, [this, fullPath, isDir] {
            hide();
            if (isDir) emit openPathRequested(fullPath);
            else QProcess::startDetached("xdg-open", {fullPath});
        });
        recGrid->addWidget(rb, rIdx / 3, rIdx % 3);
        ++rIdx;
    }
    root->addLayout(recGrid);

    // Alle (Weergave: Categorie / A-Z) row
    auto *allHeader = new QHBoxLayout;
    auto *allLbl = new QLabel("<b>Alle</b>", body);
    allLbl->setStyleSheet("font-size: 13px;");
    auto *catBtn = new QPushButton("Alle apps (A\u2013Z)  \u203A", body);
    catBtn->setObjectName("pillSmall");
    catBtn->setFocusPolicy(Qt::NoFocus);
    connect(catBtn, &QPushButton::clicked, this, [this] {
        hide();
        QDialog dlg(window());
        dlg.setWindowTitle("Alle geïnstalleerde apps (A–Z)");
        dlg.resize(440, 520);
        auto *vl = new QVBoxLayout(&dlg);
        auto *filter = new QLineEdit(&dlg);
        filter->setPlaceholderText("Filter geïnstalleerde Linux / Flatpak apps...");
        vl->addWidget(filter);
        auto *lw = new QListWidget(&dlg);
        const auto apps = AppIndex::allApps();
        auto fill = [&](const QString &q) {
            lw->clear();
            const QString ql = q.trimmed().toLower();
            for (int i = 0; i < apps.size(); ++i) {
                if (!ql.isEmpty() && !apps[i].name.toLower().contains(ql)) continue;
                auto *it = new QListWidgetItem(AppIndex::iconForApp(apps[i], 20), apps[i].name, lw);
                it->setData(Qt::UserRole, i);
                lw->addItem(it);
            }
        };
        connect(filter, &QLineEdit::textChanged, &dlg, fill);
        connect(lw, &QListWidget::itemActivated, &dlg, [&](QListWidgetItem *it) {
            const int idx = it->data(Qt::UserRole).toInt();
            if (idx >= 0 && idx < apps.size()) AppIndex::launchApp(apps[idx]);
            dlg.accept();
        });
        fill("");
        vl->addWidget(lw, 1);
        dlg.exec();
    });
    allHeader->addWidget(allLbl);
    allHeader->addStretch();
    allHeader->addWidget(catBtn);
    root->addLayout(allHeader);

    auto *catRow = new QHBoxLayout;
    catRow->setSpacing(10);
    struct Cat { const char *name; const char *app; QIcon ic1; QIcon ic2; };
    const Cat cats[] = {
        {"Internet",   "browser",  WinIcons::browser(22),  WinIcons::network(22)},
        {"Systeem",    "settings", WinIcons::settings(22), WinIcons::terminal(22)},
        {"Bestanden",  "explorer", WinIcons::explorer(22), WinIcons::thisPc(22)},
        {"Tools",      "notepad",  WinIcons::taskView(22), WinIcons::trash(22)},
    };
    for (const auto &c : cats) {
        auto *card = new QPushButton(body);
        card->setFixedSize(136, 72);
        card->setFocusPolicy(Qt::NoFocus);
        card->setStyleSheet("QPushButton { background: #f8f8fa; border: 1px solid #e2e2e6; border-radius: 8px; }"
                            "QPushButton:hover { background: #ffffff; border: 1px solid #cfcfd6; }");
        auto *cl = new QVBoxLayout(card);
        cl->setContentsMargins(10, 8, 10, 6);
        auto *icRow = new QHBoxLayout;
        auto *i1 = new QLabel(card); i1->setPixmap(c.ic1.pixmap(22, 22)); i1->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto *i2 = new QLabel(card); i2->setPixmap(c.ic2.pixmap(22, 22)); i2->setAttribute(Qt::WA_TransparentForMouseEvents);
        icRow->addWidget(i1); icRow->addWidget(i2); icRow->addStretch();
        auto *nm = new QLabel(c.name, card);
        nm->setStyleSheet("color: #3f3f46; font-size: 11px; background: transparent;");
        nm->setAttribute(Qt::WA_TransparentForMouseEvents);
        cl->addLayout(icRow);
        cl->addWidget(nm);
        const QString app = c.app;
        connect(card, &QPushButton::clicked, this, [this, app] { hide(); emit openAppRequested(app); });
        catRow->addWidget(card);
    }
    root->addLayout(catRow);
    root->addStretch();

    // Footer bar
    auto *footer = new QWidget(mainPanel);
    footer->setObjectName("footerBar");
    footer->setFixedHeight(52);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(24, 0, 24, 0);

    auto *avatar = new QLabel("A", footer);
    avatar->setFixedSize(30, 30);
    avatar->setAlignment(Qt::AlignCenter);
    avatar->setStyleSheet("background: #d4d4d8; color: #1a1a1a; border-radius: 15px; font-weight: bold; font-size: 13px;");
    auto *userBtn = new QPushButton("Arento", footer);
    userBtn->setObjectName("footerBtn");
    userBtn->setFocusPolicy(Qt::NoFocus);
    connect(userBtn, &QPushButton::clicked, this, [this] { hide(); emit openAppRequested("settings"); });

    auto *power = new QPushButton("\u23FB", footer);
    power->setObjectName("footerBtn");
    power->setFixedSize(36, 36);
    power->setToolTip("Energie");
    power->setStyleSheet("QPushButton { color: #1a1a1a; background: transparent; border: none; border-radius: 6px; font-size: 18px; }"
                         "QPushButton:hover { background: rgba(0, 0, 0, 14); }");
    power->setFocusPolicy(Qt::NoFocus);
    connect(power, &QPushButton::clicked, this, [this, power] {
        QMenu m(this);
        m.setStyleSheet("QMenu { background: #f8f8fa; color: #1a1a1a; border: 1px solid #d4d4d4; border-radius: 8px; padding: 4px; }"
                        "QMenu::item { padding: 8px 20px; border-radius: 4px; }"
                        "QMenu::item:selected { background: #e5e5e9; }");
        m.addAction("Vergrendelen (Win + L)", this, [this] { emit openAppRequested("lock"); });
        m.addAction("Afmelden", this, &StartMenu::shutdownRequested);
        m.addAction("Opnieuw opstarten", [] { QProcess::startDetached("systemctl", {"reboot"}); });
        m.addAction("Afsluiten", [] { QProcess::startDetached("systemctl", {"poweroff"}); });
        m.exec(power->mapToGlobal(QPoint(-90, -112)));
    });

    fl->addWidget(avatar);
    fl->addSpacing(6);
    fl->addWidget(userBtn);
    fl->addStretch();
    fl->addWidget(power);

    outer->addWidget(body, 1);
    outer->addWidget(footer);

    // ---- RIGHT SIDE PANEL: "Je mobiele apparaat" ----
    m_phonePanel = new QWidget(this);
    auto *phonePanel = m_phonePanel;
    phonePanel->setFixedWidth(236);
    phonePanel->setObjectName("phonePanel");
    auto *pl = new QVBoxLayout(phonePanel);
    pl->setContentsMargins(18, 28, 18, 18);
    pl->setSpacing(12);

    auto *phIcon = new QLabel(phonePanel);
    phIcon->setFixedSize(36, 56);
    phIcon->setStyleSheet("background: #0078d4; border: 3px solid #1a1a1a; border-radius: 6px;");
    pl->addWidget(phIcon, 0, Qt::AlignHCenter);

    auto *phTitle = new QLabel("<b>Je mobiele apparaat</b><br><span style='color:#666;font-size:11px;'>Configuratie vereist</span>", phonePanel);
    phTitle->setAlignment(Qt::AlignCenter);
    pl->addWidget(phTitle);
    pl->addSpacing(8);

    for (const char *feat : {"\U0001F4AC  Berichten", "\U0001F4DE  Oproepen", "\U0001F4C4  Bestanden verzenden"}) {
        auto *flbl = new QLabel(feat, phonePanel);
        flbl->setStyleSheet("color: #3f3f46; font-size: 12px;");
        pl->addWidget(flbl);
    }
    pl->addSpacing(12);

    auto *phDesc = new QLabel("Stel uw mobiele apparaat in om oproepen, berichten en recente activiteiten in Start te bekijken.", phonePanel);
    phDesc->setWordWrap(true);
    phDesc->setAlignment(Qt::AlignCenter);
    phDesc->setStyleSheet("color: #52525b; font-size: 11px;");
    pl->addWidget(phDesc);

    auto *phSel = new QLabel("<b>Apparaat selecteren</b>", phonePanel);
    phSel->setAlignment(Qt::AlignCenter);
    phSel->setStyleSheet("font-size: 11px; margin-top: 6px;");
    pl->addWidget(phSel);

    auto *btnRow = new QHBoxLayout;
    btnRow->setSpacing(8);
    auto *btnAnd = new QPushButton("Android\u2122", phonePanel);
    auto *btnIos = new QPushButton("iPhone\u00AE", phonePanel);
    connect(btnAnd, &QPushButton::clicked, this, [this] {
        hide();
        if (!QProcess::startDetached("kdeconnect-app", {}))
            emit openAppRequested("store");
    });
    connect(btnIos, &QPushButton::clicked, this, [this] {
        hide();
        if (!QProcess::startDetached("flatpak", {"run", "org.localsend.localsend_app"}))
            emit openAppRequested("store");
    });
    btnRow->addWidget(btnAnd);
    btnRow->addWidget(btnIos);
    pl->addLayout(btnRow);
    pl->addStretch();

    shellRow->addWidget(mainPanel, 1);
    shellRow->addWidget(phonePanel);

    connect(m_search, &QLineEdit::textChanged, this, [appButtons](const QString &text) {
        const QString q = text.trimmed().toLower();
        for (auto *b : appButtons)
            b->setVisible(q.isEmpty() || b->text().toLower().contains(q));
    });
    setDarkTheme(false);
}

void StartMenu::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (!m_mainPanel || !m_phonePanel)
        return;
    if (dark) {
        m_mainPanel->setStyleSheet(
            "QWidget#startMain { background-color: transparent; border: none; border-radius: 12px; }"
            "QLineEdit { background: #202020; color: #ffffff; border: 1px solid #404040; border-bottom: 2px solid #60cdff; border-radius: 17px; padding: 8px 16px; font-size: 13px; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QToolButton { color: #f3f3f3; background: transparent; border: none; border-radius: 6px; padding: 6px 2px; font-size: 11px; }"
            "QToolButton:hover { background: rgba(255, 255, 255, 16); }"
            "QPushButton#pillSmall { background: #2d2d2d; color: #f3f3f3; border: 1px solid #404040; border-radius: 5px; padding: 4px 10px; font-size: 11px; }"
            "QPushButton#pillSmall:hover { background: #383838; }"
            "QWidget#catCard { background: #2b2b2f; border: 1px solid #3c3c42; border-radius: 8px; }"
            "QWidget#footerBar { background-color: #1c1c20; border-top: 1px solid #303036; border-bottom-left-radius: 12px; border-bottom-right-radius: 12px; }"
            "QPushButton#footerBtn { color: #f3f3f3; background: transparent; border: none; border-radius: 6px; padding: 6px 10px; font-size: 13px; }"
            "QPushButton#footerBtn:hover { background: rgba(255, 255, 255, 16); }");
        m_phonePanel->setStyleSheet(
            "QWidget#phonePanel { background-color: transparent; border: none; border-radius: 12px; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QPushButton { background: #2d2d2d; color: #f3f3f3; border: 1px solid #404040; border-radius: 6px; padding: 7px 10px; font-size: 12px; }"
            "QPushButton:hover { background: #3a3a3a; }");
    } else {
        m_mainPanel->setStyleSheet(
            "QWidget#startMain { background-color: transparent; border: none; border-radius: 12px; }"
            "QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d4; border-bottom: 2px solid #0067c0; border-radius: 17px; padding: 8px 16px; font-size: 13px; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QToolButton { color: #1a1a1a; background: transparent; border: none; border-radius: 6px; padding: 6px 2px; font-size: 11px; }"
            "QToolButton:hover { background: rgba(0, 0, 0, 12); }"
            "QPushButton#pillSmall { background: #ffffff; color: #1a1a1a; border: 1px solid #d8d8d8; border-radius: 5px; padding: 4px 10px; font-size: 11px; }"
            "QPushButton#pillSmall:hover { background: #f2f2f2; }"
            "QWidget#catCard { background: #f7f7f9; border: 1px solid #e2e2e6; border-radius: 8px; }"
            "QWidget#footerBar { background-color: #e6e6ea; border-top: 1px solid #d6d6dc; border-bottom-left-radius: 12px; border-bottom-right-radius: 12px; }"
            "QPushButton#footerBtn { color: #1a1a1a; background: transparent; border: none; border-radius: 6px; padding: 6px 10px; font-size: 13px; }"
            "QPushButton#footerBtn:hover { background: rgba(0, 0, 0, 12); }");
        m_phonePanel->setStyleSheet(
            "QWidget#phonePanel { background-color: transparent; border: none; border-radius: 12px; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d4; border-radius: 6px; padding: 7px 10px; font-size: 12px; }"
            "QPushButton:hover { background: #f0f0f0; }");
    }
}

void StartMenu::focusSearch()
{
    m_search->clear();
    m_search->setFocus();
}

void StartMenu::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    if (m_mainPanel && m_mainPanel->isVisible())
        Acrylic::paintSurface(p, this, m_mainPanel->geometry(), 12, m_dark, false);
    if (m_phonePanel && m_phonePanel->isVisible())
        Acrylic::paintSurface(p, this, m_phonePanel->geometry(), 12, m_dark, false);
}
