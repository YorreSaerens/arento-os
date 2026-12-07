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
#include <QSettings>
#include <QDrag>
#include <QMimeData>
#include <QMouseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QShowEvent>
#include <QHideEvent>
#include <QTimer>
#include <QDateTime>
#include <QStandardPaths>
#include <QPainterPath>
#include <QFile>
#include <functional>
#include <pwd.h>
#include <unistd.h>

namespace {
struct StartAppMeta { const char *label; const char *id; };
static const StartAppMeta kDefaultStartApps[] = {
    {"Instellingen", "settings"},   {"Verkenner",    "explorer"},   {"Browser",      "browser"},
    {"Terminal",     "terminal"},   {"Rekenmachine", "calculator"}, {"Kladblok",     "notepad"},
    {"Taakbeheer",   "taskmgr"},    {"Arento Store", "store"},      {"ONLYOFFICE",   "onlyoffice"},
    {"Foto's",       "photos"},     {"Paint",        "paint"},      {"Klok",         "clock"},
    {"Knipprogramma","snip"},       {"Plaknotities", "sticky"},     {"Recorder",     "recorder"},
    {"Schijfbeheer", "disks"},      {"Camera",       "camera"},     {"Deze pc",      "thispc"},
    {"Prullenbak",   "trash"},      {"Meer apps",    "folder:more"},
};

QString labelForStartApp(const QString &id)
{
    for (const auto &a : kDefaultStartApps)
        if (id == a.id) return QString::fromUtf8(a.label);
    return id;
}

QIcon iconForStartApp(const QString &id, int sz = 34)
{
    if (id == "settings" || id == "taskmgr") return WinIcons::settings(sz);
    if (id == "explorer") return WinIcons::explorer(sz);
    if (id == "browser") return WinIcons::browser(sz);
    if (id == "terminal") return WinIcons::terminal(sz);
    if (id == "calculator") return WinIcons::calculator(sz);
    if (id == "notepad" || id == "paint" || id == "sticky") return WinIcons::notepad(sz);
    if (id == "store") return WinIcons::store(sz);
    if (id == "onlyoffice") return WinIcons::fileDoc(sz);
    if (id == "photos") return WinIcons::weather(sz);
    if (id == "clock") return WinIcons::bell(sz, QColor("#0067c0"));
    if (id == "snip") return WinIcons::search(sz, QColor("#0067c0"));
    if (id == "recorder") return WinIcons::volume(sz, QColor("#dc2626"));
    if (id == "disks" || id == "thispc") return WinIcons::thisPc(sz);
    if (id == "camera") return WinIcons::fluentGlyph("camera", sz, QColor("#0067c0"));
    if (id == "trash") return WinIcons::trash(sz);
    return WinIcons::folder(sz);
}

// Renders a Windows 11-style 2x2 mini-preview icon grid for a Start Menu folder
QIcon buildFolderPreviewIcon(const QStringList &appIds)
{
    QPixmap pm(36, 36);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(128, 128, 138, 42));
    p.setPen(QPen(QColor(128, 128, 138, 90), 1));
    p.drawRoundedRect(QRectF(0.5, 0.5, 35, 35), 7, 7);
    for (int i = 0; i < qMin(4, int(appIds.size())); ++i) {
        const int col = i % 2;
        const int row = i / 2;
        const QPixmap mini = iconForStartApp(appIds[i], 14).pixmap(13, 13);
        p.drawPixmap(4 + col * 15, 4 + row * 15, mini);
    }
    return QIcon(pm);
}

QIcon iconForHit(const UnifiedSearchHit &h, int sz)
{
    switch (h.kind) {
    case UnifiedSearchHit::Instant:      return WinIcons::calculator(sz);
    case UnifiedSearchHit::BuiltinApp:   return iconForStartApp(h.id, sz);
    case UnifiedSearchHit::InstalledApp: return AppIndex::iconForApp(h.app, sz);
    case UnifiedSearchHit::SystemAction: return WinIcons::settings(sz);
    case UnifiedSearchHit::Plugin:       return WinIcons::fluentGlyph("app", sz);
    case UnifiedSearchHit::FullTextFile: return WinIcons::fileDoc(sz);
    case UnifiedSearchHit::File:         return QFileInfo(h.id).isDir() ? WinIcons::folder(sz) : WinIcons::fileDoc(sz);
    case UnifiedSearchHit::Web:          return WinIcons::browser(sz);
    }
    return WinIcons::fluentGlyph("app", sz);
}

QString kindLabel(const UnifiedSearchHit &h)
{
    switch (h.kind) {
    case UnifiedSearchHit::Instant:      return QStringLiteral("Direct antwoord");
    case UnifiedSearchHit::BuiltinApp:   return QStringLiteral("App");
    case UnifiedSearchHit::InstalledApp: return QStringLiteral("Ge\u00EFnstalleerde app");
    case UnifiedSearchHit::SystemAction: return QStringLiteral("Instelling / systeemactie");
    case UnifiedSearchHit::Plugin:       return QStringLiteral("Plug-in resultaat");
    case UnifiedSearchHit::FullTextFile: return QStringLiteral("Document (inhoud)");
    case UnifiedSearchHit::File:         return QFileInfo(h.id).isDir() ? QStringLiteral("Map") : QStringLiteral("Bestand");
    case UnifiedSearchHit::Web:          return QStringLiteral("Zoeken op internet");
    }
    return QString();
}

// ~/.face (or AccountsService icon) rendered as a circular avatar
QPixmap userFacePixmap(int size)
{
    QStringList candidates = {QDir::homePath() + "/.face", QDir::homePath() + "/.face.icon"};
    if (passwd *pw = getpwuid(getuid()))
        candidates << QString("/var/lib/AccountsService/icons/%1").arg(QString::fromLocal8Bit(pw->pw_name));
    for (const QString &path : candidates) {
        if (!QFile::exists(path)) continue;
        QPixmap src(path);
        if (src.isNull()) continue;
        src = src.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        QPixmap out(size, size);
        out.fill(Qt::transparent);
        QPainter p(&out);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addEllipse(0, 0, size, size);
        p.setClipPath(clip);
        p.drawPixmap((size - src.width()) / 2, (size - src.height()) / 2, src);
        return out;
    }
    return QPixmap();
}

bool hasExecutable(const QString &name)
{
    return !QStandardPaths::findExecutable(name).isEmpty()
        || !QStandardPaths::findExecutable(name, {"/usr/sbin", "/sbin", "/usr/local/sbin"}).isEmpty();
}

class StartAppTile : public QToolButton
{
public:
    StartAppTile(const QString &itemId, bool isFolder, QWidget *parent)
        : QToolButton(parent), m_itemId(itemId), m_isFolder(isFolder)
    {
        setAcceptDrops(true);
        setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        setFixedSize(92, 74);
        setFocusPolicy(Qt::NoFocus);
        setContextMenuPolicy(Qt::CustomContextMenu);
    }
    std::function<void(const QString &dragId)> onAppDropped;
protected:
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) m_dragOrigin = e->pos();
        QToolButton::mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!m_isFolder && (e->buttons() & Qt::LeftButton) &&
            (e->pos() - m_dragOrigin).manhattanLength() >= 10) {
            auto *drag = new QDrag(this);
            auto *mime = new QMimeData;
            mime->setData("application/x-arento-start-app", m_itemId.toUtf8());
            drag->setMimeData(mime);
            drag->setPixmap(grab());
            drag->exec(Qt::MoveAction);
            return;
        }
        QToolButton::mouseMoveEvent(e);
    }
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (e->mimeData() && e->mimeData()->hasFormat("application/x-arento-start-app"))
            e->acceptProposedAction();
    }
    void dropEvent(QDropEvent *e) override {
        if (e->mimeData() && e->mimeData()->hasFormat("application/x-arento-start-app") && onAppDropped) {
            const QString dragId = QString::fromUtf8(e->mimeData()->data("application/x-arento-start-app"));
            if (!dragId.isEmpty() && dragId != m_itemId)
                onAppDropped(dragId);
            e->acceptProposedAction();
        }
    }
private:
    QString m_itemId;
    bool m_isFolder = false;
    QPoint m_dragOrigin;
};
} // namespace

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
    m_search->installEventFilter(this);

    // Home page (Vastgemaakt / Aanbevolen / Alle) — swapped for the results page while searching
    m_homePage = new QWidget(body);
    auto *home = new QVBoxLayout(m_homePage);
    home->setContentsMargins(0, 0, 0, 0);
    home->setSpacing(12);

    // Vastgemaakt header + Startmenu Layout selector (Standaard / Meer vastgemaakte items / Meer aanbevelingen / Geen aanbevelingen)
    auto *pinHeader = new QHBoxLayout;
    auto *pinnedLbl = new QLabel("<b>Vastgemaakt</b>", body);
    pinnedLbl->setStyleSheet("font-size: 13px;");
    auto *layoutBtn = new QPushButton("Indeling \u25BE", body);
    layoutBtn->setObjectName("pillSmall");
    layoutBtn->setFocusPolicy(Qt::NoFocus);
    layoutBtn->setToolTip("Startmenu-lay-out kiezen");
    connect(layoutBtn, &QPushButton::clicked, this, [this, layoutBtn] {
        QMenu lm(layoutBtn);
        lm.addAction("Standaard", this, [this] { setLayoutMode(LayoutMode::Standard); });
        lm.addAction("Meer vastgemaakte items", this, [this] { setLayoutMode(LayoutMode::MorePins); });
        lm.addAction("Meer aanbevelingen", this, [this] { setLayoutMode(LayoutMode::MoreRecommendations); });
        lm.addAction("Aanbevelingen verbergen", this, [this] { setLayoutMode(LayoutMode::NoRecommendations); });
        lm.exec(layoutBtn->mapToGlobal(QPoint(0, layoutBtn->height())));
    });
    pinHeader->addWidget(pinnedLbl);
    pinHeader->addStretch();
    pinHeader->addWidget(layoutBtn);
    home->addLayout(pinHeader);

    // Initialize pinned list & persisted layout mode
    for (const auto &a : kDefaultStartApps)
        m_pinnedIds << QString::fromLatin1(a.id);
    m_layoutMode = static_cast<LayoutMode>(
        QSettings("Arento", "ArentoOS").value("startmenu/layoutMode", 0).toInt());

    m_pinnedHost = new QWidget(m_homePage);
    home->addWidget(m_pinnedHost);
    rebuildPinnedGrid();

    // Recent / Aanbevelingen container (can be resized or hidden via LayoutMode)
    m_recSection = new QWidget(body);
    auto *recOuter = new QVBoxLayout(m_recSection);
    recOuter->setContentsMargins(0, 0, 0, 0);
    recOuter->setSpacing(6);
    auto *recHeader = new QHBoxLayout;
    auto *recLbl = new QLabel("<b>Recent &amp; Aanbevolen</b>", m_recSection);
    recLbl->setStyleSheet("font-size: 13px;");
    auto *moreBtn = new QPushButton("Alles weergeven  \u203A", m_recSection);
    moreBtn->setObjectName("pillSmall");
    moreBtn->setFocusPolicy(Qt::NoFocus);
    connect(moreBtn, &QPushButton::clicked, this, [this] {
        hide();
        emit openAppRequested("explorer");
    });
    recHeader->addWidget(recLbl);
    recHeader->addStretch();
    recHeader->addWidget(moreBtn);
    recOuter->addLayout(recHeader);

    auto *recGrid = new QGridLayout;
    recGrid->setHorizontalSpacing(8);
    recGrid->setVerticalSpacing(4);
    QFileInfoList recentEntries;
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
        auto *rb = new QPushButton(QString(" %1").arg(shortName), m_recSection);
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
    recOuter->addLayout(recGrid);
    m_recSection->setVisible(m_layoutMode != LayoutMode::NoRecommendations);
    home->addWidget(m_recSection);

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
    home->addLayout(allHeader);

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
    home->addLayout(catRow);
    home->addStretch();
    root->addWidget(m_homePage, 1);

    // ---- SEARCH RESULTS PAGE (same engine as the taskbar search: AppIndex::unifiedSearch) ----
    m_searchPage = new QWidget(body);
    auto *sRow = new QHBoxLayout(m_searchPage);
    sRow->setContentsMargins(0, 0, 0, 0);
    sRow->setSpacing(12);
    auto *sLeft = new QVBoxLayout;
    sLeft->setSpacing(6);
    auto *bestLbl = new QLabel("<b>Resultaten</b>", m_searchPage);
    bestLbl->setStyleSheet("font-size: 13px;");
    sLeft->addWidget(bestLbl);
    m_resultsList = new QListWidget(m_searchPage);
    m_resultsList->setObjectName("startResults");
    m_resultsList->setFocusPolicy(Qt::NoFocus);
    m_resultsList->setIconSize(QSize(26, 26));
    m_resultsList->setUniformItemSizes(true);
    m_resultsList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_resultsList->setFrameShape(QFrame::NoFrame);
    connect(m_resultsList, &QListWidget::currentRowChanged, this, &StartMenu::updatePreview);
    connect(m_resultsList, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) {
        activateHit(m_resultsList->row(it));
    });
    sLeft->addWidget(m_resultsList, 1);
    m_noResults = new QLabel("Geen resultaten gevonden.", m_searchPage);
    m_noResults->setStyleSheet("color: #71717a; font-size: 12px;");
    m_noResults->hide();
    sLeft->addWidget(m_noResults);
    sRow->addLayout(sLeft, 1);

    // "Snelle preview" for the selected result (Windows 11 right-hand details pane)
    auto *preview = new QWidget(m_searchPage);
    preview->setObjectName("startPreview");
    preview->setAttribute(Qt::WA_StyledBackground, true);
    preview->setFixedWidth(230);
    auto *pvl = new QVBoxLayout(preview);
    pvl->setContentsMargins(16, 20, 16, 16);
    pvl->setSpacing(8);
    m_prevIcon = new QLabel(preview);
    m_prevIcon->setAlignment(Qt::AlignCenter);
    m_prevIcon->setFixedHeight(56);
    m_prevTitle = new QLabel(preview);
    m_prevTitle->setAlignment(Qt::AlignCenter);
    m_prevTitle->setWordWrap(true);
    m_prevTitle->setStyleSheet("font-size: 15px; font-weight: bold;");
    m_prevKind = new QLabel(preview);
    m_prevKind->setAlignment(Qt::AlignCenter);
    m_prevKind->setStyleSheet("color: #71717a; font-size: 11px;");
    m_prevDetail = new QLabel(preview);
    m_prevDetail->setWordWrap(true);
    m_prevDetail->setAlignment(Qt::AlignCenter);
    m_prevDetail->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_prevDetail->setStyleSheet("color: #52525b; font-size: 11px;");
    m_prevOpenBtn = new QPushButton("Openen", preview);
    m_prevOpenBtn->setObjectName("previewPrimary");
    m_prevOpenBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_prevOpenBtn, &QPushButton::clicked, this, [this] {
        activateHit(m_resultsList->currentRow() < 0 ? 0 : m_resultsList->currentRow());
    });
    m_prevLocBtn = new QPushButton("Bestandslocatie openen", preview);
    m_prevLocBtn->setObjectName("pillSmall");
    m_prevLocBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_prevLocBtn, &QPushButton::clicked, this, [this] {
        const UnifiedSearchHit h = m_hits.value(m_resultsList->currentRow());
        if (h.id.isEmpty()) return;
        hide();
        emit openPathRequested(QFileInfo(h.id).absolutePath());
    });
    pvl->addWidget(m_prevIcon);
    pvl->addWidget(m_prevTitle);
    pvl->addWidget(m_prevKind);
    pvl->addSpacing(4);
    pvl->addWidget(m_prevDetail);
    pvl->addSpacing(6);
    pvl->addWidget(m_prevOpenBtn);
    pvl->addWidget(m_prevLocBtn);
    pvl->addStretch();
    sRow->addWidget(preview);
    m_searchPage->hide();
    root->addWidget(m_searchPage, 1);

    // Footer bar
    auto *footer = new QWidget(mainPanel);
    footer->setObjectName("footerBar");
    footer->setFixedHeight(52);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(24, 0, 24, 0);

    const QString userName = currentUserDisplayName();
    auto *avatar = new QLabel(footer);
    avatar->setFixedSize(30, 30);
    avatar->setAlignment(Qt::AlignCenter);
    const QPixmap face = userFacePixmap(30);
    if (!face.isNull()) {
        avatar->setPixmap(face);
        avatar->setStyleSheet("background: transparent;");
    } else {
        avatar->setText(userInitial(userName));
        avatar->setStyleSheet("background: #d4d4d8; color: #1a1a1a; border-radius: 15px; font-weight: bold; font-size: 13px;");
    }
    auto *userBtn = new QPushButton(userName, footer);
    userBtn->setObjectName("footerBtn");
    userBtn->setFocusPolicy(Qt::NoFocus);
    userBtn->setToolTip(userName);
    connect(userBtn, &QPushButton::clicked, this, [this, userBtn] {
        QMenu m(this);
        m.addAction("Accountinstellingen wijzigen", this, [this] { hide(); emit openAppRequested("settings"); });
        m.addSeparator();
        m.addAction("Vergrendelen", this, [this] { hide(); emit openAppRequested("lock"); });
        m.addAction("Afmelden", this, [this] { hide(); emit shutdownRequested(); });
        m.addAction("Gebruiker wisselen", this, [this] { switchUser(); });
        m.exec(userBtn->mapToGlobal(QPoint(0, -m.sizeHint().height() - 4)));
    });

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
        m.addAction("Vergrendelen (Win + L)", this, [this] { hide(); emit openAppRequested("lock"); });
        m.addAction("Gebruiker wisselen", this, [this] { switchUser(); });
        m.addAction("Afmelden", this, [this] { hide(); emit shutdownRequested(); });
        m.addSeparator();
        m.addAction("Slaapstand", this, [this] {
            hide();
            QProcess::startDetached("systemctl", {"suspend"});
        });
        m.addAction("Opnieuw opstarten", this, [this] {
            hide();
            QProcess::startDetached("systemctl", {"reboot"});
        });
        m.addAction("Afsluiten", this, [this] {
            hide();
            QProcess::startDetached("systemctl", {"poweroff"});
        });
        const QSize hint = m.sizeHint();
        m.exec(power->mapToGlobal(QPoint(power->width() - hint.width(), -hint.height() - 4)));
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

    connect(m_search, &QLineEdit::textChanged, this, &StartMenu::updateSearch);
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
            "QPushButton#footerBtn:hover { background: rgba(255, 255, 255, 16); }"
            "QListWidget#startResults { background: transparent; color: #f3f3f3; border: none; font-size: 12px; outline: 0; }"
            "QListWidget#startResults::item { border-radius: 6px; padding: 4px 6px; }"
            "QListWidget#startResults::item:selected { background: rgba(255, 255, 255, 22); color: #ffffff; }"
            "QWidget#startPreview { background: rgba(255, 255, 255, 10); border: 1px solid #3c3c42; border-radius: 10px; }"
            "QPushButton#previewPrimary { background: #60cdff; color: #000000; border: none; border-radius: 6px; padding: 7px 12px; font-size: 12px; font-weight: bold; }");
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
            "QPushButton#footerBtn:hover { background: rgba(0, 0, 0, 12); }"
            "QListWidget#startResults { background: transparent; color: #1a1a1a; border: none; font-size: 12px; outline: 0; }"
            "QListWidget#startResults::item { border-radius: 6px; padding: 4px 6px; }"
            "QListWidget#startResults::item:selected { background: rgba(0, 0, 0, 14); color: #1a1a1a; }"
            "QWidget#startPreview { background: rgba(255, 255, 255, 140); border: 1px solid #e2e2e6; border-radius: 10px; }"
            "QPushButton#previewPrimary { background: #0067c0; color: #ffffff; border: none; border-radius: 6px; padding: 7px 12px; font-size: 12px; font-weight: bold; }");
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
    if (QWidget *top = window())
        top->activateWindow();
    m_search->setFocus(Qt::PopupFocusReason);
}

void StartMenu::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    // Windows 11: Start always opens clean with the caret in the search box, so typing
    // right away searches. Re-apply after the event loop in case the WM activates late.
    focusSearch();
    QTimer::singleShot(0, this, [this] {
        if (isVisible() && !m_search->hasFocus()) {
            if (QWidget *top = window()) top->activateWindow();
            m_search->setFocus(Qt::PopupFocusReason);
        }
    });
}

void StartMenu::hideEvent(QHideEvent *e)
{
    QWidget::hideEvent(e);
    m_search->clear();
}

void StartMenu::keyPressEvent(QKeyEvent *e)
{
    // Any printable key typed while Start is open starts a search
    if (e->key() == Qt::Key_Escape) {
        hide();
        return;
    }
    const QString txt = e->text();
    if (!txt.isEmpty() && txt.at(0).isPrint() && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        m_search->setFocus(Qt::OtherFocusReason);
        m_search->insert(txt);
        return;
    }
    QWidget::keyPressEvent(e);
}

bool StartMenu::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        switch (ke->key()) {
        case Qt::Key_Escape:
            if (!m_search->text().isEmpty()) m_search->clear();
            else hide();
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (isSearchActive() && !m_hits.isEmpty()) {
                activateHit(m_resultsList->currentRow() < 0 ? 0 : m_resultsList->currentRow());
                return true;
            }
            break;
        case Qt::Key_Down:
            if (isSearchActive()) { moveSelection(1); return true; }
            break;
        case Qt::Key_Up:
            if (isSearchActive()) { moveSelection(-1); return true; }
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void StartMenu::setSearchText(const QString &text)
{
    m_search->setText(text);
}

QString StartMenu::searchText() const
{
    return m_search->text();
}

bool StartMenu::isSearchActive() const
{
    return !m_search->text().trimmed().isEmpty();
}

void StartMenu::updateSearch(const QString &text)
{
    const QString q = text.trimmed();
    const bool active = !q.isEmpty();
    m_homePage->setVisible(!active);
    m_searchPage->setVisible(active);

    m_hits = active ? AppIndex::unifiedSearch(q) : QList<UnifiedSearchHit>{};
    m_resultsList->blockSignals(true);
    m_resultsList->clear();
    for (const auto &h : m_hits) {
        auto *it = new QListWidgetItem(iconForHit(h, 26), h.title + "\n" + h.subtitle, m_resultsList);
        it->setSizeHint(QSize(0, 48));
        it->setToolTip(h.detail.isEmpty() ? h.subtitle : h.detail);
    }
    m_resultsList->blockSignals(false);
    // Only the web row means nothing local matched
    const bool onlyWeb = m_hits.size() == 1 && m_hits.first().kind == UnifiedSearchHit::Web;
    m_noResults->setVisible(active && onlyWeb);
    if (!m_hits.isEmpty())
        m_resultsList->setCurrentRow(0);
    updatePreview(m_hits.isEmpty() ? -1 : 0);
}

void StartMenu::moveSelection(int delta)
{
    if (m_hits.isEmpty()) return;
    int row = m_resultsList->currentRow() + delta;
    row = qBound(0, row, int(m_hits.size()) - 1);
    m_resultsList->setCurrentRow(row);
}

void StartMenu::updatePreview(int row)
{
    if (row < 0 || row >= m_hits.size()) {
        m_prevIcon->clear();
        m_prevTitle->setText("Snelle preview");
        m_prevKind->clear();
        m_prevDetail->setText("Typ om apps, instellingen, bestanden, berekeningen (25*48) of valuta (100 USD in EUR) te zoeken.");
        m_prevOpenBtn->hide();
        m_prevLocBtn->hide();
        return;
    }
    const UnifiedSearchHit &h = m_hits.at(row);
    m_prevIcon->setPixmap(iconForHit(h, 48).pixmap(48, 48));
    m_prevTitle->setText(h.title.toHtmlEscaped());
    m_prevKind->setText(kindLabel(h));
    QString detail = h.detail;
    if (h.kind == UnifiedSearchHit::File || h.kind == UnifiedSearchHit::FullTextFile) {
        const QFileInfo fi(h.id);
        detail = QString("%1\nGewijzigd: %2%3")
            .arg(fi.absolutePath(), fi.lastModified().toString("dd-MM-yyyy HH:mm"),
                 fi.isDir() ? QString() : QString("\nGrootte: %1 kB").arg(qMax<qint64>(1, fi.size() / 1024)));
        if (!h.detail.isEmpty())
            detail += "\n\n\u201C" + h.detail.left(160) + "\u201D";
    } else if (detail.isEmpty()) {
        detail = h.subtitle;
    }
    m_prevDetail->setText(detail);
    QString openText = "Openen";
    if (h.kind == UnifiedSearchHit::Instant) openText = "Kopi\u00EBren";
    else if (h.kind == UnifiedSearchHit::SystemAction) openText = "Uitvoeren";
    else if (h.kind == UnifiedSearchHit::Web) openText = "Openen in browser";
    m_prevOpenBtn->setText(openText);
    m_prevOpenBtn->show();
    m_prevLocBtn->setVisible(h.kind == UnifiedSearchHit::File || h.kind == UnifiedSearchHit::FullTextFile);
}

void StartMenu::activateHit(int row)
{
    if (row < 0 || row >= m_hits.size()) return;
    const UnifiedSearchHit h = m_hits.at(row);
    hide();
    switch (h.kind) {
    case UnifiedSearchHit::Instant:
        QApplication::clipboard()->setText(h.id);
        break;
    case UnifiedSearchHit::BuiltinApp:
        emit openAppRequested(h.id);
        break;
    case UnifiedSearchHit::InstalledApp:
        AppIndex::launchApp(h.app);
        break;
    case UnifiedSearchHit::SystemAction:
        emit systemActionRequested(h.id);
        break;
    case UnifiedSearchHit::Plugin:
        if (h.activate) h.activate();
        break;
    case UnifiedSearchHit::FullTextFile:
    case UnifiedSearchHit::File:
        if (QFileInfo(h.id).isDir()) emit openPathRequested(h.id);
        else QProcess::startDetached("xdg-open", {h.id});
        break;
    case UnifiedSearchHit::Web:
        QProcess::startDetached("xdg-open", {h.id});
        break;
    }
}

void StartMenu::switchUser()
{
    hide();
    // 1. LightDM
    if (hasExecutable("dm-tool") && QProcess::startDetached("dm-tool", {"switch-to-greeter"}))
        return;
    // 2. GDM (legacy helper, then D-Bus transient display)
    if (hasExecutable("gdmflexiserver") && QProcess::startDetached("gdmflexiserver", {}))
        return;
    if (hasExecutable("gdbus") && (hasExecutable("gdm3") || hasExecutable("gdm"))) {
        QProcess::startDetached("gdbus", {"call", "--system", "--dest", "org.gnome.DisplayManager",
                                          "--object-path", "/org/gnome/DisplayManager/LocalDisplayFactory",
                                          "--method", "org.gnome.DisplayManager.LocalDisplayFactory.CreateTransientDisplay"});
        return;
    }
    // 3. Fallback: lock the session so another user can log in from the greeter
    QProcess::startDetached("loginctl", {"lock-session"});
    emit openAppRequested("lock");
}

QString StartMenu::currentUserDisplayName()
{
    if (passwd *pw = getpwuid(getuid())) {
        const QString gecos = QString::fromLocal8Bit(pw->pw_gecos ? pw->pw_gecos : "");
        const QString fullName = gecos.section(',', 0, 0).trimmed();
        if (!fullName.isEmpty())
            return fullName;
        if (pw->pw_name && *pw->pw_name)
            return QString::fromLocal8Bit(pw->pw_name);
    }
    const QString env = qEnvironmentVariable("USER");
    return env.isEmpty() ? QStringLiteral("Gebruiker") : env;
}

QString StartMenu::userInitial(const QString &displayName)
{
    for (const QChar &c : displayName) {
        if (c.isLetterOrNumber())
            return QString(c).toUpper();
    }
    return QStringLiteral("?");
}

void StartMenu::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    if (m_mainPanel && m_mainPanel->isVisible())
        Acrylic::paintSurface(p, this, m_mainPanel->geometry(), 12, m_dark, false);
    if (m_phonePanel && m_phonePanel->isVisible())
        Acrylic::paintSurface(p, this, m_phonePanel->geometry(), 12, m_dark, false);
}

void StartMenu::setLayoutMode(LayoutMode mode)
{
    m_layoutMode = mode;
    QSettings("Arento", "ArentoOS").setValue("startmenu/layoutMode", static_cast<int>(mode));
    if (m_recSection)
        m_recSection->setVisible(mode != LayoutMode::NoRecommendations);
    rebuildPinnedGrid();
}

void StartMenu::unpinApp(const QString &appId)
{
    m_pinnedIds.removeAll(appId);
    rebuildPinnedGrid();
}

QString StartMenu::createFolderFromDrop(const QString &dragAppId, const QString &targetAppId)
{
    if (dragAppId.isEmpty() || targetAppId.isEmpty() || dragAppId == targetAppId)
        return QString();

    // If dropping onto an existing folder, append to it
    for (auto &f : m_folders) {
        if (f.id == targetAppId) {
            if (!f.appIds.contains(dragAppId)) f.appIds << dragAppId;
            m_pinnedIds.removeAll(dragAppId);
            rebuildPinnedGrid();
            return f.id;
        }
    }

    const int targetIdx = m_pinnedIds.indexOf(targetAppId);
    if (targetIdx < 0) return QString();

    StartFolder nf;
    nf.id = QString("userfolder:%1").arg(m_folders.size() + 1);
    nf.name = "Map";
    nf.appIds << targetAppId << dragAppId;
    m_folders << nf;

    m_pinnedIds[targetIdx] = nf.id;
    m_pinnedIds.removeAll(dragAppId);
    rebuildPinnedGrid();
    return nf.id;
}

bool StartMenu::renameFolder(const QString &folderId, const QString &newName)
{
    if (newName.trimmed().isEmpty()) return false;
    for (auto &f : m_folders) {
        if (f.id == folderId) {
            f.name = newName.trimmed();
            rebuildPinnedGrid();
            return true;
        }
    }
    return false;
}

void StartMenu::openFolderDialog(const QString &folderId)
{
    StartFolder *fp = nullptr;
    for (auto &f : m_folders) {
        if (f.id == folderId) { fp = &f; break; }
    }
    if (!fp) return;
    QDialog dlg(window());
    dlg.setWindowTitle(fp->name);
    dlg.resize(360, 260);
    auto *vl = new QVBoxLayout(&dlg);
    auto *nameEdit = new QLineEdit(fp->name, &dlg);
    nameEdit->setPlaceholderText("Mapnaam bewerken...");
    connect(nameEdit, &QLineEdit::editingFinished, this, [this, folderId, nameEdit] {
        renameFolder(folderId, nameEdit->text());
    });
    vl->addWidget(nameEdit);

    auto *grid = new QGridLayout;
    int i = 0;
    for (const QString &aid : fp->appIds) {
        auto *b = new QToolButton(&dlg);
        b->setText(labelForStartApp(aid));
        b->setIcon(iconForStartApp(aid, 30));
        b->setIconSize(QSize(28, 28));
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setFixedSize(96, 70);
        connect(b, &QToolButton::clicked, this, [this, &dlg, aid] {
            dlg.accept();
            hide();
            emit openAppRequested(aid);
        });
        grid->addWidget(b, i / 3, i % 3);
        ++i;
    }
    vl->addLayout(grid, 1);
    dlg.exec();
}

void StartMenu::rebuildPinnedGrid()
{
    if (!m_pinnedHost) return;
    if (m_pinnedHost->layout()) {
        QLayoutItem *it;
        while ((it = m_pinnedHost->layout()->takeAt(0)) != nullptr) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        delete m_pinnedHost->layout();
    }

    auto *grid = new QGridLayout(m_pinnedHost);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(6);

    const int maxItems = (m_layoutMode == LayoutMode::MoreRecommendations) ? 12
                       : (m_layoutMode == LayoutMode::MorePins || m_layoutMode == LayoutMode::NoRecommendations) ? 24 : 18;
    int idx = 0;
    for (const QString &id : m_pinnedIds) {
        if (idx >= maxItems) break;
        const bool isUserFolder = id.startsWith("userfolder:");
        QString label = labelForStartApp(id);
        QIcon icon = iconForStartApp(id, 34);
        if (isUserFolder) {
            for (const auto &f : m_folders) {
                if (f.id == id) {
                    label = f.name;
                    icon = buildFolderPreviewIcon(f.appIds);
                    break;
                }
            }
        }
        auto *b = new StartAppTile(id, isUserFolder, m_pinnedHost);
        b->setText(label);
        b->setIcon(icon);
        b->setIconSize(QSize(32, 32));
        b->onAppDropped = [this, id](const QString &dragId) {
            createFolderFromDrop(dragId, id);
        };
        connect(b, &QToolButton::clicked, this, [this, b, id, isUserFolder] {
            if (isUserFolder) {
                openFolderDialog(id);
                return;
            }
            if (id == "folder:more") {
                QMenu fm(this);
                static const StartAppMeta kMore[] = {
                    {"Arento AI (Lokaal)", "ai"}, {"Mediaspeler", "mediaplayer"}, {"Weer", "weather"},
                    {"Kaarten", "maps"}, {"Contacten", "contacts"}, {"Mail & Agenda", "mail"},
                    {"Telefoonkoppeling", "phonelink"}, {"Extern bureaublad (RDP)", "rdp"},
                    {"Logboeken", "eventviewer"}, {"Apparaatbeheer", "devicemanager"},
                    {"Services (systemd)", "services"}, {"Crash-rapportage", "crashes"},
                    {"Feedback-hub", "feedback"}, {"Tips & Aan de slag", "tips"},
                };
                for (const auto &si : kMore) {
                    fm.addAction(QString::fromUtf8(si.label), this, [this, aid = QString::fromLatin1(si.id)] {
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
        connect(b, &QWidget::customContextMenuRequested, this, [this, b, id, isUserFolder](const QPoint &p) {
            QMenu m(b);
            if (isUserFolder) {
                m.addAction("Map openen / hernoemen", this, [this, id] { openFolderDialog(id); });
            } else {
                m.addAction("Losmaken van Start", this, [this, id] { unpinApp(id); });
                m.addAction("Als beheerder uitvoeren", this, [this, id] {
                    hide();
                    QProcess::startDetached("pkexec", {"/usr/local/bin/arento", "--app=" + id});
                });
                m.addAction("Bestandslocatie openen", this, [this] {
                    hide();
                    emit openPathRequested("/usr/local/bin");
                });
                m.addAction("App-instellingen", this, [this] {
                    hide();
                    emit openAppRequested("settings");
                });
                m.addSeparator();
                m.addAction("Verwijderen...", this, [this] {
                    hide();
                    emit openAppRequested("store");
                });
            }
            m.exec(b->mapToGlobal(p));
        });
        grid->addWidget(b, idx / 6, idx % 6);
        ++idx;
    }
}
