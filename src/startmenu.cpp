#include "startmenu.h"
#include "winparity.h"
#include <QDragMoveEvent>
#include <QJsonObject>
#include "shellextras.h"
#include "useraccount.h"
#include "icons.h"
#include "acrylic.h"
#include "appindex.h"
#include "taskbar.h"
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
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
#include <QAction>
#include <QGuiApplication>
#include <QScreen>
#include <QWheelEvent>
#include <QLocale>
#include <QSet>
#include <algorithm>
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

constexpr int kPhonePanelWidth = 236;
constexpr int kMaxPinColumns = 8;
constexpr int kTileWidth = 92;
constexpr int kTileHeight = 78;
constexpr int kTileSpacing = 2;
constexpr int kSectionHeaderHeight = 26; // "Vastgemaakt" / "Aanbevolen" row with its pill button
constexpr int kHomeSpacing = 8;
constexpr int kRecTopMargin = 8;
constexpr int kRecRowHeight = 52;
constexpr int kRecRowSpacing = 4;
// Fixed height around the home page: footer 64, body margins 24 + 12, search 36, spacing 16
constexpr int kHomeChrome = 64 + 24 + 12 + 36 + 16;
// Fixed width beside the pinned tiles: body margins 32 + 32, pin row spacing 4, page dots 12
constexpr int kPinGridChrome = 32 + 32 + 4 + 12;

// Windows 11 24H2 Start is ~642x726; shrink on small screens (48 px taskbar + margins)
QSize startPanelSize()
{
    QSize avail(1920, 1080);
    if (const QScreen *scr = QGuiApplication::primaryScreen())
        avail = scr->availableGeometry().size();
    // Settings > Start: "large" shows 8 columns and a row more
    const QString chosen = QSettings("Arento", "ArentoOS").value("startmenu/size").toString();
    const QSize most = chosen == QLatin1String("large") ? QSize(830, 860) : chosen == QLatin1String("small") ? QSize(548, 600) : QSize(642, 726);
    const int w = qBound(480, avail.width() - 24, most.width());
    const int h = qBound(520, avail.height() - 48 - 24, most.height());
    return QSize(w, h);
}

QString labelForStartApp(const QString &id)
{
    for (const auto &a : kDefaultStartApps)
        if (id == a.id) return QString::fromUtf8(a.label);
    return AppIndex::nameForPinId(id);
}

QIcon iconForStartApp(const QString &id, int sz = 34)
{
    // One icon set for Start, search and the taskbar (WinIcons::forAppId).
    return AppIndex::iconForPinId(id, sz);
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

bool hasExecutable(const QString &name)
{
    return !QStandardPaths::findExecutable(name).isEmpty()
        || !QStandardPaths::findExecutable(name, {"/usr/sbin", "/sbin", "/usr/local/sbin"}).isEmpty();
}

class StartAppTile : public QToolButton
{
public:
    enum class Side { Before, On, After };
    StartAppTile(const QString &itemId, QWidget *parent)
        : QToolButton(parent), m_itemId(itemId)
    {
        setAcceptDrops(true);
        setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        setFixedSize(kTileWidth, kTileHeight);
        setFocusPolicy(Qt::NoFocus);
        setContextMenuPolicy(Qt::CustomContextMenu);
    }
    std::function<void(const QString &dragId, Side side)> onAppDropped;
protected:
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) m_dragOrigin = e->pos();
        QToolButton::mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if ((e->buttons() & Qt::LeftButton) &&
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
    void dragMoveEvent(QDragMoveEvent *e) override {
        m_marked = true;
        m_side = sideAt(e->position().toPoint());
        update();
        e->acceptProposedAction();
    }
    void dragLeaveEvent(QDragLeaveEvent *) override {
        m_marked = false;
        update();
    }
    void paintEvent(QPaintEvent *e) override {
        QToolButton::paintEvent(e);
        if (!m_marked)
            return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor mark = palette().color(QPalette::Highlight);
        if (m_side == Side::On) { // makes a folder
            p.setPen(QPen(mark, 2));
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 6, 6);
        } else {
            p.fillRect(QRect(m_side == Side::Before ? 0 : width() - 3, 8, 3, height() - 16), mark);
        }
    }
    void dropEvent(QDropEvent *e) override {
        m_marked = false;
        update();
        if (e->mimeData() && e->mimeData()->hasFormat("application/x-arento-start-app") && onAppDropped) {
            const QString dragId = QString::fromUtf8(e->mimeData()->data("application/x-arento-start-app"));
            if (!dragId.isEmpty() && dragId != m_itemId)
                onAppDropped(dragId, sideAt(e->position().toPoint()));
            e->acceptProposedAction();
        }
    }
private:
    Side sideAt(const QPoint &p) const {
        return p.x() < width() / 4 ? Side::Before : p.x() > width() - width() / 4 ? Side::After : Side::On;
    }
    QString m_itemId;
    bool m_marked = false;
    Side m_side = Side::On;
    QPoint m_dragOrigin;
};
} // namespace

StartMenu::StartMenu(QWidget *parent)
    : QWidget(parent)
    , m_search(new QLineEdit(this))
{
    setAttribute(Qt::WA_TranslucentBackground);
    m_panelSize = startPanelSize();
    const QSize panelSize = m_panelSize;

    auto *shellRow = new QHBoxLayout(this);
    shellRow->setContentsMargins(0, 0, 0, 0);
    shellRow->setSpacing(10);

    // ---- MAIN START PANEL (Windows 11 24H2: one ~642x726 acrylic panel) ----
    m_mainPanel = new QWidget(this);
    auto *mainPanel = m_mainPanel;
    mainPanel->setObjectName("startMain");
    mainPanel->setFixedSize(panelSize);

    auto *outer = new QVBoxLayout(mainPanel);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *body = new QWidget(mainPanel);
    auto *root = new QVBoxLayout(body);
    root->setContentsMargins(32, 24, 32, 12);
    root->setSpacing(16);

    m_search->setParent(body);
    m_search->setObjectName("startSearch");
    m_search->setPlaceholderText("Zoeken naar apps, instellingen en documenten");
    m_search->setFixedHeight(36);
    m_searchIcon = m_search->addAction(WinIcons::search(16), QLineEdit::LeadingPosition);
    root->addWidget(m_search);
    m_search->installEventFilter(this);

    // Main page (Vastgemaakt / Aanbevolen) — swapped for "Alle apps" or the results page
    m_homePage = new QWidget(body);
    m_homePage->setObjectName("startHomePage");
    auto *home = new QVBoxLayout(m_homePage);
    home->setContentsMargins(0, 0, 0, 0);
    home->setSpacing(kHomeSpacing);

    // "Vastgemaakt" header + "Alle apps >" button
    auto *pinHeader = new QHBoxLayout;
    pinHeader->setContentsMargins(0, 0, 0, 0);
    auto *pinnedLbl = new QLabel("Vastgemaakt", m_homePage);
    pinnedLbl->setObjectName("startSectionHeader");
    auto *allAppsBtn = new QPushButton("Alle apps  \u203A", m_homePage);
    allAppsBtn->setObjectName("startAllAppsBtn");
    allAppsBtn->setFocusPolicy(Qt::NoFocus);
    connect(allAppsBtn, &QPushButton::clicked, this, [this] { showAllApps(true); });
    pinHeader->addWidget(pinnedLbl);
    pinHeader->addStretch();
    pinHeader->addWidget(allAppsBtn);
    home->addLayout(pinHeader);

    // Initialize pinned list & persisted layout mode (chosen via right-click on the pinned area)
    for (const auto &a : kDefaultStartApps)
        m_pinnedIds << QString::fromLatin1(a.id);
    loadPinnedState();
    const auto builtins = AppIndex::builtinApps();
    if (std::none_of(builtins.cbegin(), builtins.cend(), [](const BuiltinAppEntry &b) { return b.id == QLatin1String("onlyoffice"); }))
        m_pinnedIds.removeAll(QStringLiteral("onlyoffice")); // not installed (yet)
    int storedMode = QSettings("Arento", "ArentoOS").value("startmenu/layoutMode", 0).toInt();
    if (storedMode < 0 || storedMode > static_cast<int>(LayoutMode::NoRecommendations))
        storedMode = 0;
    m_layoutMode = static_cast<LayoutMode>(storedMode);

    auto *pinRow = new QHBoxLayout;
    pinRow->setContentsMargins(0, 0, 0, 0);
    pinRow->setSpacing(4);
    m_pinnedHost = new QWidget(m_homePage);
    m_pinnedHost->setObjectName("startPinnedGrid");
    m_pinnedHost->setContextMenuPolicy(Qt::CustomContextMenu);
    m_pinnedHost->installEventFilter(this); // mouse wheel flips pinned pages
    connect(m_pinnedHost, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        struct ModeItem { const char *label; LayoutMode mode; };
        static const ModeItem kModes[] = {
            {"Standaard", LayoutMode::Standard},
            {"Meer vastgemaakte items", LayoutMode::MorePins},
            {"Meer aanbevelingen", LayoutMode::MoreRecommendations},
            {"Aanbevelingen verbergen", LayoutMode::NoRecommendations},
        };
        QMenu lm(this);
        QMenu *layoutMenu = lm.addMenu("Lay-out");
        for (const auto &mi : kModes) {
            QAction *act = layoutMenu->addAction(QString::fromUtf8(mi.label));
            act->setCheckable(true);
            act->setChecked(m_layoutMode == mi.mode);
            const LayoutMode mode = mi.mode;
            connect(act, &QAction::triggered, this, [this, mode] { setLayoutMode(mode); });
        }
        lm.exec(m_pinnedHost->mapToGlobal(pos));
    });
    m_pinDots = new QWidget(m_homePage);
    m_pinDots->setObjectName("startPinDots");
    m_pinDots->setFixedWidth(12);
    auto *dotsLayout = new QVBoxLayout(m_pinDots);
    dotsLayout->setContentsMargins(0, 0, 0, 0);
    dotsLayout->setSpacing(6);
    pinRow->addWidget(m_pinnedHost, 1, Qt::AlignTop);
    pinRow->addWidget(m_pinDots, 0, Qt::AlignVCenter);
    home->addLayout(pinRow);

    // "Aanbevolen": 2 columns of recent files (icon, name, grey relative time)
    m_recSection = new QWidget(m_homePage);
    m_recSection->setObjectName("startRecommended");
    auto *recOuter = new QVBoxLayout(m_recSection);
    recOuter->setContentsMargins(0, kRecTopMargin, 0, 0);
    recOuter->setSpacing(kHomeSpacing);
    auto *recHeader = new QHBoxLayout;
    recHeader->setContentsMargins(0, 0, 0, 0);
    auto *recLbl = new QLabel("Aanbevolen", m_recSection);
    recLbl->setObjectName("startSectionHeader");
    auto *moreBtn = new QPushButton("Meer  \u203A", m_recSection);
    moreBtn->setObjectName("startMoreBtn");
    moreBtn->setFocusPolicy(Qt::NoFocus);
    connect(moreBtn, &QPushButton::clicked, this, [this] {
        hide();
        emit openAppRequested("explorer");
    });
    recHeader->addWidget(recLbl);
    recHeader->addStretch();
    recHeader->addWidget(moreBtn);
    recOuter->addLayout(recHeader);

    constexpr int kMaxRecommended = 8;
    auto *recGrid = new QGridLayout;
    recGrid->setContentsMargins(0, 0, 0, 0);
    recGrid->setHorizontalSpacing(8);
    recGrid->setVerticalSpacing(kRecRowSpacing);
    QFileInfoList recentEntries;
    for (const QString &rp : AppIndex::recentFiles(kMaxRecommended))
        recentEntries << QFileInfo(rp);
    if (recentEntries.size() < kMaxRecommended) {
        const QDir homeDir(QDir::homePath());
        for (const QFileInfo &fi : homeDir.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::Time)) {
            if (recentEntries.size() >= kMaxRecommended) break;
            recentEntries << fi;
        }
    }
    const QDateTime now = QDateTime::currentDateTime();
    const int nameWidth = qMax(80, (panelSize.width() - 64 - 8) / 2 - 80);
    int rIdx = 0;
    for (const QFileInfo &fi : recentEntries) {
        if (rIdx >= kMaxRecommended) break;
        auto *rb = new QPushButton(m_recSection);
        rb->setObjectName("startRecItem");
        rb->setFixedHeight(kRecRowHeight);
        rb->setFocusPolicy(Qt::NoFocus);
        rb->setToolTip(fi.absoluteFilePath());
        auto *rl = new QHBoxLayout(rb);
        rl->setContentsMargins(12, 6, 12, 6);
        rl->setSpacing(12);
        auto *ic = new QLabel(rb);
        ic->setFixedSize(32, 32);
        ic->setPixmap((fi.isDir() ? WinIcons::folder(32) : WinIcons::fileDoc(32)).pixmap(32, 32));
        ic->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto *texts = new QVBoxLayout;
        texts->setContentsMargins(0, 0, 0, 0);
        texts->setSpacing(0);
        auto *nameLbl = new QLabel(QFontMetrics(font()).elidedText(fi.fileName(), Qt::ElideRight, nameWidth), rb);
        nameLbl->setObjectName("startRecName");
        nameLbl->setTextFormat(Qt::PlainText);
        nameLbl->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto *subLbl = new QLabel(relativeTimeText(fi.lastModified(), now), rb);
        subLbl->setObjectName("startRecSub");
        subLbl->setTextFormat(Qt::PlainText);
        subLbl->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_recTimes.append(RecTime{subLbl, fi.lastModified()});
        texts->addStretch();
        texts->addWidget(nameLbl);
        texts->addWidget(subLbl);
        texts->addStretch();
        rl->addWidget(ic);
        rl->addLayout(texts, 1);
        const QString fullPath = fi.absoluteFilePath();
        const bool isDir = fi.isDir();
        connect(rb, &QPushButton::clicked, this, [this, fullPath, isDir] {
            hide();
            if (isDir) emit openPathRequested(fullPath);
            else QProcess::startDetached("xdg-open", {fullPath});
        });
        recGrid->addWidget(rb, rIdx / 2, rIdx % 2);
        m_recItems << rb;
        ++rIdx;
    }
    recGrid->setColumnStretch(0, 1);
    recGrid->setColumnStretch(1, 1);
    recOuter->addLayout(recGrid);
    if (m_recItems.isEmpty()) {
        auto *recEmpty = new QLabel("Je recente bestanden en nieuwe apps worden hier weergegeven.", m_recSection);
        recEmpty->setObjectName("startRecEmpty");
        recEmpty->setAlignment(Qt::AlignCenter);
        recEmpty->setWordWrap(true);
        recOuter->addWidget(recEmpty);
    }
    recOuter->addStretch();
    home->addWidget(m_recSection, 1);
    root->addWidget(m_homePage, 1);

    // ---- "ALLE APPS" PAGE (A-Z list with letter headers, "< Terug" returns to the main page) ----
    m_allAppsPage = new QWidget(body);
    m_allAppsPage->setObjectName("startAllAppsPage");
    auto *allLayout = new QVBoxLayout(m_allAppsPage);
    allLayout->setContentsMargins(0, 0, 0, 0);
    allLayout->setSpacing(8);
    auto *allHeader = new QHBoxLayout;
    allHeader->setContentsMargins(0, 0, 0, 0);
    auto *allLbl = new QLabel("Alle apps", m_allAppsPage);
    allLbl->setObjectName("startSectionHeader");
    auto *backBtn = new QPushButton("\u2039  Terug", m_allAppsPage);
    backBtn->setObjectName("startBackBtn");
    backBtn->setFocusPolicy(Qt::NoFocus);
    connect(backBtn, &QPushButton::clicked, this, [this] { showAllApps(false); });
    allHeader->addWidget(allLbl);
    allHeader->addStretch();
    m_sortAppsBtn = new QPushButton(m_allAppsPage);
    m_sortAppsBtn->setObjectName("startBackBtn");
    m_sortAppsBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_sortAppsBtn, &QPushButton::clicked, this, [this] {
        setAllAppsView(allAppsView() == AllAppsView::Name ? AllAppsView::Category
                       : allAppsView() == AllAppsView::Category ? AllAppsView::Grid : AllAppsView::Name);
    });
    allHeader->addWidget(m_sortAppsBtn);
    allHeader->addWidget(backBtn);
    allLayout->addLayout(allHeader);
    m_allAppsList = new QListWidget(m_allAppsPage);
    m_allAppsList->setObjectName("startAllApps");
    // Keyboard: arrows move, Enter launches, typing starts a search (see eventFilter)
    m_allAppsList->setFocusPolicy(Qt::StrongFocus);
    m_allAppsList->setIconSize(QSize(24, 24));
    m_allAppsList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_allAppsList->setFrameShape(QFrame::NoFrame);
    m_allAppsList->installEventFilter(this);
    connect(m_allAppsList, &QListWidget::itemClicked, this, &StartMenu::launchAllAppsItem);
    m_allAppsList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_allAppsList, &QWidget::customContextMenuRequested, this, &StartMenu::showAllAppsMenu);
    allLayout->addWidget(m_allAppsList, 1);
    m_letterPage = new QWidget(m_allAppsPage);
    m_letterPage->setObjectName("startLetters");
    new QGridLayout(m_letterPage);
    m_letterPage->hide();
    allLayout->addWidget(m_letterPage, 1);
    m_allAppsPage->hide();
    root->addWidget(m_allAppsPage, 1);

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

    // Footer band: account picture + name (left), power (right)
    auto *footer = new QWidget(mainPanel);
    footer->setObjectName("footerBar");
    footer->setAttribute(Qt::WA_StyledBackground, true);
    footer->setFixedHeight(64);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(40, 0, 32, 0);

    // Windows 11: account picture (or the grey default silhouette) and the full name
    const QString userName = UserAccount::displayName();
    auto *avatar = new QLabel(footer);
    avatar->setObjectName("startAccountPicture");
    avatar->setFixedSize(32, 32);
    avatar->setAlignment(Qt::AlignCenter);
    avatar->setStyleSheet("background: transparent;");
    avatar->setPixmap(UserAccount::avatar(32, m_dark));
    m_accountPicture = avatar;
    auto *userBtn = new QPushButton(userName, footer);
    userBtn->setObjectName("footerBtn");
    m_accountName = userBtn;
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

    m_powerBtn = new QPushButton(footer);
    auto *power = m_powerBtn;
    power->setObjectName("startPowerBtn");
    power->setFixedSize(40, 40);
    power->setIconSize(QSize(16, 16));
    power->setToolTip("Energie");
    power->setFocusPolicy(Qt::NoFocus);
    connect(power, &QPushButton::clicked, this, [this, power] {
        QMenu m(this);
        m.setStyleSheet(m_dark
            ? "QMenu { background: #2c2c2c; color: #ffffff; border: 1px solid #3d3d3d; border-radius: 8px; padding: 4px; }"
              "QMenu::item { padding: 8px 20px; border-radius: 4px; }"
              "QMenu::item:selected { background: #383838; }"
            : "QMenu { background: #f9f9f9; color: #1a1a1a; border: 1px solid #e0e0e0; border-radius: 8px; padding: 4px; }"
              "QMenu::item { padding: 8px 20px; border-radius: 4px; }"
              "QMenu::item:selected { background: #ebebeb; }");
        m.addAction("Vergrendelen (Win + L)", this, [this] { hide(); emit openAppRequested("lock"); });
        m.addAction("Gebruiker wisselen", this, [this] { switchUser(); });
        m.addAction("Afmelden", this, [this] { hide(); emit shutdownRequested(); });
        m.addSeparator();
        m.addAction("Slaapstand", this, [this] {
            hide();
            QProcess::startDetached("systemctl", {"suspend"});
        });
        if (ShellExtras::canHibernate()) {
            m.addAction("Sluimerstand", this, [this] {
                hide();
                QProcess::startDetached("systemctl", {"hibernate"});
            });
        }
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
    fl->addSpacing(4);
    fl->addWidget(userBtn);
    fl->addStretch();
    m_footerFolders = new QWidget(footer);
    auto *foldersRow = new QHBoxLayout(m_footerFolders);
    foldersRow->setContentsMargins(0, 0, 0, 0);
    foldersRow->setSpacing(2);
    fl->addWidget(m_footerFolders);
    fl->addWidget(power);

    outer->addWidget(body, 1);
    outer->addWidget(footer);

    // ---- OPTIONAL RIGHT SIDE PANEL: "Je mobiele apparaat" (Phone Link) ----
    // Windows only shows this when the Phone Link companion is switched on; off by default
    // (setting startmenu/showPhoneLink).
    m_phonePanel = new QWidget(this);
    auto *phonePanel = m_phonePanel;
    phonePanel->setFixedWidth(kPhonePanelWidth);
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

    for (const char *feat : {"Berichten", "Oproepen", "Bestanden verzenden"}) {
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

    phonePanel->setFixedHeight(panelSize.height());

    shellRow->addWidget(mainPanel);
    shellRow->addWidget(phonePanel);
    const bool phoneLink = isPhoneLinkPanelEnabled();
    if (!phoneLink)
        phonePanel->hide();
    setFixedSize(panelSize.width() + (phoneLink ? shellRow->spacing() + kPhonePanelWidth : 0), panelSize.height());

    rebuildPinnedGrid();
    applyRecommendationLayout();
    connect(m_search, &QLineEdit::textChanged, this, &StartMenu::updateSearch);
    setDarkTheme(false);
    connect(this, &StartMenu::openAppRequested, this, [this](const QString &id) {
        recordLaunch(id);
        m_allAppsBuilt = false; // "Meest gebruikt" may change
    });
}

void StartMenu::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (m_accountPicture)
        m_accountPicture->setPixmap(UserAccount::avatar(32, dark));
    if (m_searchIcon)
        m_searchIcon->setIcon(WinIcons::search(16, dark ? QColor("#d0d0d0") : QColor("#5d5d5d")));
    if (m_powerBtn)
        m_powerBtn->setIcon(WinIcons::fluentGlyph("power", 16, dark ? QColor("#ffffff") : QColor("#1a1a1a")));
    if (!m_mainPanel || !m_phonePanel)
        return;
    if (dark) {
        m_mainPanel->setStyleSheet(
            "QWidget#startMain { background-color: transparent; border: none; }"
            "QLineEdit#startSearch { background: #2c2c2c; color: #ffffff; border: 1px solid #383838; border-bottom: 1px solid #4a4a4a; border-radius: 18px; padding: 0px 14px 0px 4px; font-size: 13px; }"
            "QLineEdit#startSearch:focus { border-bottom: 2px solid #60cdff; }"
            "QLineEdit { background: #2c2c2c; color: #ffffff; border: 1px solid #383838; border-radius: 4px; padding: 4px 8px; }"
            "QLabel { color: #ffffff; background: transparent; }"
            "QLabel#startSectionHeader { font-size: 14px; font-weight: 600; }"
            "QLabel#startRecName { font-size: 12px; }"
            "QLabel#startRecSub, QLabel#startRecEmpty { color: #c5c5c5; font-size: 11px; }"
            "QToolButton { color: #ffffff; background: transparent; border: none; border-radius: 4px; padding: 8px 2px 4px 2px; font-size: 12px; }"
            "QToolButton:hover { background: rgba(255, 255, 255, 15); }"
            "QToolButton:pressed { background: rgba(255, 255, 255, 10); }"
            "QPushButton#startAllAppsBtn, QPushButton#startMoreBtn, QPushButton#startBackBtn { background: rgba(255, 255, 255, 15); color: #ffffff; border: 1px solid rgba(255, 255, 255, 18); border-radius: 4px; padding: 4px 10px; font-size: 12px; }"
            "QPushButton#startAllAppsBtn:hover, QPushButton#startMoreBtn:hover, QPushButton#startBackBtn:hover { background: rgba(255, 255, 255, 22); }"
            "QPushButton#pillSmall { background: rgba(255, 255, 255, 15); color: #ffffff; border: 1px solid rgba(255, 255, 255, 18); border-radius: 4px; padding: 4px 10px; font-size: 12px; }"
            "QPushButton#pillSmall:hover { background: rgba(255, 255, 255, 22); }"
            "QPushButton#startRecItem { background: transparent; border: none; border-radius: 4px; text-align: left; }"
            "QPushButton#startRecItem:hover { background: rgba(255, 255, 255, 15); }"
            "QPushButton#startPinDot { background: rgba(255, 255, 255, 90); border: none; border-radius: 3px; }"
            "QPushButton#startPinDot:hover { background: rgba(255, 255, 255, 160); }"
            "QPushButton#startPinDotActive { background: #ffffff; border: none; border-radius: 3px; }"
            "QWidget#footerBar { background-color: rgba(0, 0, 0, 40); border-top: 1px solid rgba(255, 255, 255, 12); border-bottom-left-radius: 8px; border-bottom-right-radius: 8px; }"
            "QPushButton#footerBtn { color: #ffffff; background: transparent; border: none; border-radius: 4px; padding: 6px 10px; font-size: 12px; }"
            "QPushButton#footerBtn:hover { background: rgba(255, 255, 255, 15); }"
            "QPushButton#startPowerBtn { background: transparent; border: none; border-radius: 4px; }"
            "QPushButton#startPowerBtn:hover { background: rgba(255, 255, 255, 15); }"
            "QListWidget#startResults { background: transparent; color: #ffffff; border: none; font-size: 12px; outline: 0; }"
            "QListWidget#startResults::item { border-radius: 4px; padding: 4px 6px; }"
            "QListWidget#startResults::item:selected { background: rgba(255, 255, 255, 22); color: #ffffff; }"
            "QListWidget#startAllApps { background: transparent; color: #ffffff; border: none; font-size: 12px; outline: 0; }"
            "QListWidget#startAllApps::item { border-radius: 4px; padding: 2px 8px; }"
            "QListWidget#startAllApps::item:hover { background: rgba(255, 255, 255, 15); }"
            "QListWidget#startAllApps::item:selected { background: rgba(255, 255, 255, 22); color: #ffffff; }"
            "QWidget#startPreview { background: rgba(255, 255, 255, 10); border: 1px solid rgba(255, 255, 255, 18); border-radius: 8px; }"
            "QPushButton#previewPrimary { background: #60cdff; color: #000000; border: none; border-radius: 4px; padding: 7px 12px; font-size: 12px; font-weight: bold; }");
        m_phonePanel->setStyleSheet(
            "QWidget#phonePanel { background-color: transparent; border: none; border-radius: 8px; }"
            "QLabel { color: #ffffff; background: transparent; }"
            "QPushButton { background: rgba(255, 255, 255, 15); color: #ffffff; border: 1px solid rgba(255, 255, 255, 18); border-radius: 4px; padding: 7px 10px; font-size: 12px; }"
            "QPushButton:hover { background: rgba(255, 255, 255, 22); }");
    } else {
        m_mainPanel->setStyleSheet(
            "QWidget#startMain { background-color: transparent; border: none; }"
            "QLineEdit#startSearch { background: #ffffff; color: #1a1a1a; border: 1px solid #e5e5e5; border-bottom: 1px solid #c4c4c4; border-radius: 18px; padding: 0px 14px 0px 4px; font-size: 13px; }"
            "QLineEdit#startSearch:focus { border-bottom: 2px solid #0067c0; }"
            "QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #e5e5e5; border-radius: 4px; padding: 4px 8px; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QLabel#startSectionHeader { font-size: 14px; font-weight: 600; }"
            "QLabel#startRecName { font-size: 12px; }"
            "QLabel#startRecSub, QLabel#startRecEmpty { color: #616161; font-size: 11px; }"
            "QToolButton { color: #1a1a1a; background: transparent; border: none; border-radius: 4px; padding: 8px 2px 4px 2px; font-size: 12px; }"
            "QToolButton:hover { background: rgba(0, 0, 0, 10); }"
            "QToolButton:pressed { background: rgba(0, 0, 0, 6); }"
            "QPushButton#startAllAppsBtn, QPushButton#startMoreBtn, QPushButton#startBackBtn { background: rgba(255, 255, 255, 178); color: #1a1a1a; border: 1px solid rgba(0, 0, 0, 15); border-bottom: 1px solid rgba(0, 0, 0, 38); border-radius: 4px; padding: 4px 10px; font-size: 12px; }"
            "QPushButton#startAllAppsBtn:hover, QPushButton#startMoreBtn:hover, QPushButton#startBackBtn:hover { background: rgba(249, 249, 249, 128); }"
            "QPushButton#pillSmall { background: rgba(255, 255, 255, 178); color: #1a1a1a; border: 1px solid rgba(0, 0, 0, 15); border-bottom: 1px solid rgba(0, 0, 0, 38); border-radius: 4px; padding: 4px 10px; font-size: 12px; }"
            "QPushButton#pillSmall:hover { background: rgba(249, 249, 249, 128); }"
            "QPushButton#startRecItem { background: transparent; border: none; border-radius: 4px; text-align: left; }"
            "QPushButton#startRecItem:hover { background: rgba(0, 0, 0, 10); }"
            "QPushButton#startPinDot { background: rgba(0, 0, 0, 70); border: none; border-radius: 3px; }"
            "QPushButton#startPinDot:hover { background: rgba(0, 0, 0, 130); }"
            "QPushButton#startPinDotActive { background: #5d5d5d; border: none; border-radius: 3px; }"
            "QWidget#footerBar { background-color: rgba(0, 0, 0, 8); border-top: 1px solid rgba(0, 0, 0, 15); border-bottom-left-radius: 8px; border-bottom-right-radius: 8px; }"
            "QPushButton#footerBtn { color: #1a1a1a; background: transparent; border: none; border-radius: 4px; padding: 6px 10px; font-size: 12px; }"
            "QPushButton#footerBtn:hover { background: rgba(0, 0, 0, 10); }"
            "QPushButton#startPowerBtn { background: transparent; border: none; border-radius: 4px; }"
            "QPushButton#startPowerBtn:hover { background: rgba(0, 0, 0, 10); }"
            "QListWidget#startResults { background: transparent; color: #1a1a1a; border: none; font-size: 12px; outline: 0; }"
            "QListWidget#startResults::item { border-radius: 4px; padding: 4px 6px; }"
            "QListWidget#startResults::item:selected { background: rgba(0, 0, 0, 14); color: #1a1a1a; }"
            "QListWidget#startAllApps { background: transparent; color: #1a1a1a; border: none; font-size: 12px; outline: 0; }"
            "QListWidget#startAllApps::item { border-radius: 4px; padding: 2px 8px; }"
            "QListWidget#startAllApps::item:hover { background: rgba(0, 0, 0, 10); }"
            "QListWidget#startAllApps::item:selected { background: rgba(0, 0, 0, 14); color: #1a1a1a; }"
            "QWidget#startPreview { background: rgba(255, 255, 255, 140); border: 1px solid rgba(0, 0, 0, 15); border-radius: 8px; }"
            "QPushButton#previewPrimary { background: #0067c0; color: #ffffff; border: none; border-radius: 4px; padding: 7px 12px; font-size: 12px; font-weight: bold; }");
        m_phonePanel->setStyleSheet(
            "QWidget#phonePanel { background-color: transparent; border: none; border-radius: 8px; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QPushButton { background: rgba(255, 255, 255, 178); color: #1a1a1a; border: 1px solid rgba(0, 0, 0, 15); border-radius: 4px; padding: 7px 10px; font-size: 12px; }"
            "QPushButton:hover { background: rgba(249, 249, 249, 128); }");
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
    // A picture chosen in Settings (another process) shows the next time Start opens
    if (m_accountPicture)
        m_accountPicture->setPixmap(UserAccount::avatar(32, m_dark));
    // "2 min. geleden" must not stay frozen at the time Start was built
    refreshRecommendedTimes(QDateTime::currentDateTime());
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
    // Windows 11: Start always reopens on the main page (first pinned page, no search)
    m_allAppsShown = false;
    m_search->clear();
    updatePages();
    if (m_pinPage != 0)
        setPinnedPage(0);
}

void StartMenu::keyPressEvent(QKeyEvent *e)
{
    // Any printable key typed while Start is open starts a search
    if (e->key() == Qt::Key_Escape) {
        if (m_allAppsShown) showAllApps(false);
        else hide();
        return;
    }
    if (!isSearchActive() && !m_allAppsShown && (e->key() == Qt::Key_PageDown || e->key() == Qt::Key_PageUp)) {
        setPinnedPage(m_pinPage + (e->key() == Qt::Key_PageDown ? 1 : -1));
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
    if (watched == m_pinnedHost && event->type() == QEvent::Wheel) {
        const int dy = static_cast<QWheelEvent *>(event)->angleDelta().y();
        if (dy != 0)
            setPinnedPage(m_pinPage + (dy < 0 ? 1 : -1));
        return true;
    }
    if (watched == m_allAppsList && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            launchAllAppsItem(m_allAppsList->currentItem());
            return true;
        }
        // Windows 11: typing on "Alle apps" searches instead of jumping within the list
        const QString txt = ke->text();
        if (!txt.isEmpty() && txt.at(0).isPrint() && !txt.at(0).isSpace()
            && !(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            m_search->setFocus(Qt::OtherFocusReason);
            m_search->insert(txt);
            return true;
        }
    }
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        switch (ke->key()) {
        case Qt::Key_Escape:
            if (!m_search->text().isEmpty()) {
                m_search->clear(); // textChanged -> updateSearch -> updatePages
                if (m_allAppsShown && m_allAppsList) {
                    // Back on "Alle apps": arrows and Enter drive the list again, on the same item
                    if (!m_allAppsList->currentItem()) {
                        for (int i = 0; i < m_allAppsList->count(); ++i) {
                            QListWidgetItem *it = m_allAppsList->item(i);
                            if (it->flags().testFlag(Qt::ItemIsSelectable)) {
                                m_allAppsList->setCurrentItem(it);
                                break;
                            }
                        }
                    }
                    m_allAppsList->setFocus(Qt::OtherFocusReason);
                }
            } else if (m_allAppsShown) {
                showAllApps(false);
            } else {
                hide();
            }
            return true;
        case Qt::Key_PageDown:
        case Qt::Key_PageUp:
            if (!isSearchActive() && !m_allAppsShown) {
                setPinnedPage(m_pinPage + (ke->key() == Qt::Key_PageDown ? 1 : -1));
                return true;
            }
            break;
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
    updatePages();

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
    m_prevTitle->setTextFormat(Qt::PlainText);
    m_prevTitle->setText(h.title);
    m_prevKind->setTextFormat(Qt::PlainText);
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
    m_prevDetail->setTextFormat(Qt::PlainText);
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
        recordLaunch(AppIndex::pinIdForApp(h.app));
        m_allAppsBuilt = false;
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
    return UserAccount::displayName();
}

QPixmap StartMenu::userFace(int size)
{
    // Only a picture the user chose (not the distribution's default logo)
    const QString path = UserAccount::picturePath();
    return path.isEmpty() ? QPixmap() : UserAccount::circular(QPixmap(path), size);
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
        Acrylic::paintSurface(p, this, m_mainPanel->geometry(), 8, m_dark, false);
    if (m_phonePanel && m_phonePanel->isVisible())
        Acrylic::paintSurface(p, this, m_phonePanel->geometry(), 8, m_dark, false);
}

void StartMenu::setLayoutMode(LayoutMode mode)
{
    m_layoutMode = mode;
    QSettings("Arento", "ArentoOS").setValue("startmenu/layoutMode", static_cast<int>(mode));
    applyRecommendationLayout();
    rebuildPinnedGrid();
}

void StartMenu::applyRecommendationLayout()
{
    if (!m_recSection)
        return;
    // Rows of two, as many as fit the panel height (see homeRows)
    const int recRows = homeRows().recs;
    const bool showRecent = QSettings("Arento", "ArentoOS").value("startmenu/showRecent", true).toBool();
    m_recSection->setVisible(recRows > 0 && showRecent);
    for (int i = 0; i < m_recItems.size(); ++i)
        m_recItems.at(i)->setVisible(i < recRows * 2);
}

StartMenu::HomeRows StartMenu::homeRows() const
{
    // Wanted rows: Standaard 3 + 3, Meer vastgemaakte items 4 + 1, Meer aanbevelingen 2 + 4, verborgen 4 + 0
    int pins = 3;
    int recs = 3;
    if (m_layoutMode == LayoutMode::MorePins) { pins = 4; recs = 1; }
    else if (m_layoutMode == LayoutMode::MoreRecommendations) { pins = 2; recs = 4; }
    else if (m_layoutMode == LayoutMode::NoRecommendations) { pins = 4; recs = 0; }
    if (m_panelSize.height() > 800)
        ++pins;
    return homeRowsForHeight(m_panelSize.height(), pins, recs);
}

StartMenu::HomeRows StartMenu::homeRowsForHeight(int panelHeight, int pinRows, int recRows)
{
    const int available = panelHeight - kHomeChrome;
    const auto needed = [](int pins, int recs) {
        int h = kSectionHeaderHeight + kHomeSpacing + pins * kTileHeight + (pins - 1) * kTileSpacing;
        if (recs > 0)
            h += kHomeSpacing + kRecTopMargin + kSectionHeaderHeight + kHomeSpacing
               + recs * kRecRowHeight + (recs - 1) * kRecRowSpacing;
        return h;
    };
    pinRows = qMax(1, pinRows);
    recRows = qMax(0, recRows);
    // Recommendations give way first (still reachable via "Meer"), then pinned rows (paged)
    while (needed(pinRows, recRows) > available) {
        if (recRows > 0) --recRows;
        else if (pinRows > 1) --pinRows;
        else break;
    }
    return HomeRows{pinRows, recRows};
}

int StartMenu::pinColumnsForWidth(int panelWidth)
{
    const int cols = (panelWidth - kPinGridChrome + kTileSpacing) / (kTileWidth + kTileSpacing);
    return qBound(1, cols, kMaxPinColumns);
}

void StartMenu::refreshRecommendedTimes(const QDateTime &now)
{
    for (const RecTime &rt : m_recTimes)
        rt.label->setText(relativeTimeText(rt.modified, now));
}

void StartMenu::updatePages()
{
    const bool searching = isSearchActive();
    if (m_homePage) m_homePage->setVisible(!searching && !m_allAppsShown);
    if (m_allAppsPage) m_allAppsPage->setVisible(!searching && m_allAppsShown);
    if (m_searchPage) m_searchPage->setVisible(searching);
    update(); // the whole panel: a part on its own can show another blur than the edge around it
}

void StartMenu::showAllApps(bool visible)
{
    if (visible && !m_allAppsBuilt)
        rebuildAllAppsList();
    m_allAppsShown = visible;
    if (m_letterPage)
        showLetterIndex(false);
    if (visible && isSearchActive())
        m_search->clear(); // textChanged -> updateSearch -> updatePages
    // Hiding the focused list moves Qt's focus to the next widget in the chain, so remember it first
    const bool allAppsHadFocus = m_allAppsList && m_allAppsList->hasFocus();
    updatePages();
    if (!m_allAppsList)
        return;
    if (visible) {
        m_allAppsList->scrollToTop();
        // Keyboard focus on the first app (letter headers are not selectable)
        for (int i = 0; i < m_allAppsList->count(); ++i) {
            QListWidgetItem *it = m_allAppsList->item(i);
            if (it->flags().testFlag(Qt::ItemIsSelectable)) {
                m_allAppsList->setCurrentItem(it);
                break;
            }
        }
        m_allAppsList->setFocus(Qt::OtherFocusReason);
    } else if (allAppsHadFocus) {
        m_search->setFocus(Qt::OtherFocusReason);
    }
}

void StartMenu::launchAllAppsItem(QListWidgetItem *it)
{
    if (!it) return;
    const QString builtinId = it->data(Qt::UserRole).toString();
    const int idx = it->data(Qt::UserRole + 1).toInt();
    if (builtinId.isEmpty() && (idx < 0 || idx >= m_installedApps.size()))
    { // letter header
        if (allAppsView() != AllAppsView::Category)
            showLetterIndex(true);
        return;
    }
    const DesktopAppEntry entry = builtinId.isEmpty() ? m_installedApps.at(idx) : DesktopAppEntry();
    hide();
    if (!builtinId.isEmpty()) emit openAppRequested(builtinId);
    else {
        recordLaunch(AppIndex::pinIdForApp(entry));
        m_allAppsBuilt = false;
        AppIndex::launchApp(entry);
    }
}

StartMenu::AllAppsView StartMenu::allAppsView()
{
    const QSettings cfg("Arento", "ArentoOS");
    const QString view = cfg.value("startmenu/allAppsView").toString();
    if (view.isEmpty()) // the setting of before the grid existed
        return cfg.value("startmenu/appsByCategory", false).toBool() ? AllAppsView::Category : AllAppsView::Name;
    return view == QLatin1String("category") ? AllAppsView::Category : view == QLatin1String("grid") ? AllAppsView::Grid : AllAppsView::Name;
}

void StartMenu::setAllAppsView(AllAppsView view)
{
    QSettings("Arento", "ArentoOS").setValue("startmenu/allAppsView", view == AllAppsView::Category ? "category" : view == AllAppsView::Grid ? "grid" : "name");
    showLetterIndex(false);
    rebuildAllAppsList();
}

void StartMenu::showLetterIndex(bool visible)
{
    if (visible) {
        QSet<QString> present;
        for (int i = 0; i < m_allAppsList->count(); ++i) {
            const QListWidgetItem *item = m_allAppsList->item(i);
            if (!(item->flags() & Qt::ItemIsSelectable))
                present.insert(item->text());
        }
        qDeleteAll(m_letterPage->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly));
        auto *grid = static_cast<QGridLayout *>(m_letterPage->layout());
        QStringList letters{"#"};
        for (char c = 'A'; c <= 'Z'; ++c)
            letters << QString(QLatin1Char(c));
        for (int i = 0; i < letters.size(); ++i) {
            const QString letter = letters.at(i);
            auto *button = new QToolButton(m_letterPage);
            button->setText(letter);
            button->setAccessibleName("Naar apps met " + letter);
            button->setFixedSize(64, 48);
            QFont font = button->font();
            font.setBold(present.contains(letter));
            button->setFont(font);
            button->setEnabled(present.contains(letter));
            button->setStyleSheet("QToolButton:disabled { color: rgba(128, 128, 128, 130); }");
            connect(button, &QToolButton::clicked, this, [this, letter] { jumpToLetter(letter); });
            grid->addWidget(button, i / 6, i % 6);
        }
        grid->setRowStretch(5, 1);
    }
    m_letterPage->setVisible(visible);
    m_allAppsList->setVisible(!visible);
}

void StartMenu::jumpToLetter(const QString &letter)
{
    showLetterIndex(false);
    for (int i = 0; i + 1 < m_allAppsList->count(); ++i) {
        QListWidgetItem *header = m_allAppsList->item(i);
        if ((header->flags() & Qt::ItemIsSelectable) || header->text() != letter)
            continue;
        m_allAppsList->setCurrentRow(i + 1);
        m_allAppsList->scrollToItem(header, QAbstractItemView::PositionAtTop);
        break;
    }
    m_allAppsList->setFocus(Qt::OtherFocusReason);
}

void StartMenu::recordLaunch(const QString &appId)
{
    if (appId.isEmpty() || appId == QLatin1String("lock"))
        return;
    QSettings cfg("Arento", "ArentoOS");
    QJsonObject counts = QJsonDocument::fromJson(cfg.value("startmenu/launches").toString().toUtf8()).object();
    counts.insert(appId, qMin(counts.value(appId).toInt() + 1, 100000));
    cfg.setValue("startmenu/launches", QString::fromUtf8(QJsonDocument(counts).toJson(QJsonDocument::Compact)));
}

void StartMenu::movePinned(const QString &appId, const QString &nextTo, bool after)
{
    const QStringList moved = WinParity::movedNextTo(m_pinnedIds, appId, nextTo.isEmpty() ? m_pinnedIds.value(0) : nextTo, after);
    if (moved == m_pinnedIds)
        return;
    m_pinnedIds = moved;
    savePinnedState();
    rebuildPinnedGrid();
}

QString StartMenu::builtinIdForDesktopEntry(const DesktopAppEntry &entry)
{
    // Only Arento's own launchers (`/usr/local/bin/arento --app=notepad %F`) are the built-in app;
    // another program that happens to be called "Terminal" is a different app.
    // Any other argument (e.g. `--dir=/home/alice/project`) changes what the launcher opens, so
    // such an entry is its own starter and is not folded into the built-in app.
    static const QStringList kFieldCodes{QStringLiteral("%f"), QStringLiteral("%F"), QStringLiteral("%u"),
                                         QStringLiteral("%U"), QStringLiteral("%i"), QStringLiteral("%c"),
                                         QStringLiteral("%k")};
    const QStringList args = QProcess::splitCommand(entry.execCmd);
    if (args.isEmpty() || QFileInfo(args.first()).fileName() != QLatin1String("arento"))
        return QString();
    QString id;
    for (int i = 1; i < args.size(); ++i) {
        const QString &arg = args.at(i);
        if (arg.startsWith(QLatin1String("--app=")) && id.isEmpty()) {
            id = arg.mid(6);
            continue;
        }
        if (arg == QLatin1String("--standalone") || kFieldCodes.contains(arg))
            continue;
        return QString();
    }
    for (const BuiltinAppEntry &b : AppIndex::builtinApps()) {
        if (!id.isEmpty() && b.id == id)
            return id;
    }
    return QString();
}

int StartMenu::allAppsCount() const
{
    if (!m_allAppsList)
        return 0;
    int n = 0;
    for (int i = 0; i < m_allAppsList->count(); ++i) {
        if (m_allAppsList->item(i)->flags().testFlag(Qt::ItemIsSelectable))
            ++n;
    }
    return n;
}

void StartMenu::rebuildAllAppsList()
{
    if (!m_allAppsList)
        return;
    m_allAppsBuilt = true;
    m_installedApps = AppIndex::allApps();

    // Deduplicate by app identity, not display name: a built-in id once, and an installed entry
    // only when it launches that same built-in app. Separate apps with the same name both stay.
    const AllAppsView view = allAppsView();
    const bool byCategory = view == AllAppsView::Category;
    const bool grid = view == AllAppsView::Grid;
    m_sortAppsBtn->setText(byCategory ? "Weergave: Categorie" : grid ? "Weergave: Raster" : "Weergave: Naam");
    struct Row { QString name; QString builtinId; int installedIdx; QString category; };
    QList<Row> rows;
    QSet<QString> builtinIds;
    for (const BuiltinAppEntry &b : AppIndex::builtinApps()) {
        if (b.name.isEmpty() || builtinIds.contains(b.id)) continue;
        builtinIds.insert(b.id);
        rows.append(Row{b.name, b.id, -1, QStringLiteral("Arento")});
    }
    for (int i = 0; i < m_installedApps.size(); ++i) {
        const DesktopAppEntry &app = m_installedApps.at(i);
        if (app.name.isEmpty()) continue;
        const QString sameBuiltin = builtinIdForDesktopEntry(app);
        if (!sameBuiltin.isEmpty() && builtinIds.contains(sameBuiltin)) continue;
        rows.append(Row{app.name, QString(), i, ShellExtras::appCategory(app.categories)});
    }
    // Stable: with equal names the built-in app stays first
    std::stable_sort(rows.begin(), rows.end(), [byCategory](const Row &a, const Row &b) {
        if (byCategory && a.category != b.category)
            return QString::localeAwareCompare(a.category, b.category) < 0;
        return QString::localeAwareCompare(a.name.toLower(), b.name.toLower()) < 0;
    });

    m_allAppsList->clear();
    m_allAppsList->setViewMode(grid ? QListView::IconMode : QListView::ListMode);
    m_allAppsList->setFlow(grid ? QListView::LeftToRight : QListView::TopToBottom);
    m_allAppsList->setWrapping(grid);
    m_allAppsList->setWordWrap(grid);
    m_allAppsList->setMovement(QListView::Static);
    m_allAppsList->setResizeMode(QListView::Adjust);
    m_allAppsList->setDragEnabled(false);
    m_allAppsList->setStyleSheet(grid ? "QListWidget#startAllApps::item { padding: 2px 0px; }" : "");
    m_allAppsList->setIconSize(grid ? QSize(32, 32) : QSize(24, 24));
    // In the grid a header as wide as the list keeps a line of its own
    const int lineWidth = m_panelSize.width() - 64 - 24;
    const auto addHeader = [&](const QString &text) {
        auto *hdr = new QListWidgetItem(text, m_allAppsList);
        hdr->setFlags(Qt::ItemIsEnabled); // letter header: not selectable
        hdr->setData(Qt::UserRole + 1, -1);
        hdr->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        QFont hf = hdr->font();
        hf.setBold(true);
        hdr->setFont(hf);
        hdr->setSizeHint(QSize(grid ? lineWidth : 0, 32));
    };
    const auto addRow = [&](const Row &r) {
        const int px = grid ? 32 : 24;
        const QIcon icon = r.builtinId.isEmpty() ? AppIndex::iconForApp(m_installedApps.at(r.installedIdx), px)
                                                 : iconForStartApp(r.builtinId, px);
        auto *it = new QListWidgetItem(icon, r.name, m_allAppsList);
        it->setData(Qt::UserRole, r.builtinId);
        it->setData(Qt::UserRole + 1, r.installedIdx);
        it->setSizeHint(grid ? QSize(lineWidth / 6, 78) : QSize(0, 40));
        if (grid)
            it->setToolTip(r.name);
    };
    const QSettings cfg("Arento", "ArentoOS");
    m_mostUsedShown = cfg.value("startmenu/showMostUsed", true).toBool();
    if (m_mostUsedShown) {
        QMap<QString, int> counts;
        const QJsonObject saved = QJsonDocument::fromJson(cfg.value("startmenu/launches").toString().toUtf8()).object();
        for (auto it = saved.begin(); it != saved.end(); ++it)
            counts.insert(it.key(), it.value().toInt());
        QHash<QString, int> rowOf;
        QMap<QString, int> present; // an app that is gone must not take a place
        for (int i = 0; i < rows.size(); ++i) {
            const Row &r = rows.at(i);
            const QString id = r.builtinId.isEmpty() ? AppIndex::pinIdForApp(m_installedApps.at(r.installedIdx)) : r.builtinId;
            if (counts.contains(id)) {
                rowOf.insert(id, i);
                present.insert(id, counts.value(id));
            }
        }
        const QStringList most = WinParity::mostUsed(present, grid ? 6 : 5, 3);
        if (!most.isEmpty())
            addHeader("Meest gebruikt");
        for (const QString &id : most)
            addRow(rows.at(rowOf.value(id)));
    }
    QString currentGroup;
    for (const Row &r : rows) {
        const QChar first = r.name.at(0).toUpper();
        const QString group = byCategory ? r.category : first.isLetter() ? QString(first) : QStringLiteral("#");
        if (group != currentGroup) {
            currentGroup = group;
            addHeader(group);
        }
        addRow(r);
    }
}

int StartMenu::pinsPerPage() const
{
    // 6 x 3 = 18 (Standaard), 6 x 4 = 24 (Meer vastgemaakte items / verborgen), 6 x 2 = 12
    return homeRows().pins * pinColumnsForWidth(m_panelSize.width());
}

int StartMenu::pinnedPageCount() const
{
    const int per = pinsPerPage();
    return qMax(1, (int(m_pinnedIds.size()) + per - 1) / per);
}

void StartMenu::setPinnedPage(int page)
{
    page = qBound(0, page, pinnedPageCount() - 1);
    if (page == m_pinPage)
        return;
    m_pinPage = page;
    rebuildPinnedGrid();
}

void StartMenu::rebuildFooterFolders()
{
    const QStringList wanted = QSettings("Arento", "ArentoOS").value("startmenu/footerFolders").toStringList();
    const QString state = wanted.join(',') + (m_dark ? "d" : "l");
    if (!m_footerFolders || m_footerFolders->property("state").toString() == state)
        return;
    m_footerFolders->setProperty("state", state);
    qDeleteAll(m_footerFolders->findChildren<QPushButton *>(Qt::FindDirectChildrenOnly));
    for (const auto &f : ShellExtras::footerFolders()) {
        if (!wanted.contains(f.id))
            continue;
        auto *b = new QPushButton(m_footerFolders);
        b->setObjectName("startPowerBtn");
        b->setFixedSize(40, 40);
        b->setIconSize(QSize(16, 16));
        b->setIcon(WinIcons::fluentGlyph(f.glyph, 16, m_dark ? QColor("#ffffff") : QColor("#1a1a1a")));
        b->setToolTip(f.name);
        b->setAccessibleName(f.name);
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QPushButton::clicked, this, [this, id = f.id] {
            hide();
            if (id == "settings")
                emit openAppRequested("settings");
            else
                emit openPathRequested(ShellExtras::footerFolderPath(id));
        });
        m_footerFolders->layout()->addWidget(b);
    }
}

void StartMenu::applySettings()
{
    rebuildFooterFolders();
    // Without the name the button stays: it opens the account menu
    if (m_accountName)
        m_accountName->setText(QSettings("Arento", "ArentoOS").value("startmenu/showAccountName", true).toBool() ? UserAccount::displayName() : QStringLiteral("\u2026"));
    if (!m_phonePanel || !m_mainPanel)
        return;
    const QSize size = startPanelSize();
    if (size != m_panelSize) {
        m_panelSize = size;
        m_mainPanel->setFixedSize(size);
        m_phonePanel->setFixedHeight(size.height());
        m_allAppsBuilt = false;
        rebuildPinnedGrid();
    }
    if (m_mostUsedShown != QSettings("Arento", "ArentoOS").value("startmenu/showMostUsed", true).toBool())
        m_allAppsBuilt = false;
    const bool phoneLink = isPhoneLinkPanelEnabled();
    m_phonePanel->setVisible(phoneLink);
    const int extra = phoneLink ? kPhonePanelWidth + (layout() ? layout()->spacing() : 0) : 0;
    setFixedSize(m_panelSize.width() + extra, m_panelSize.height());
    applyRecommendationLayout();
}

bool StartMenu::isPhoneLinkPanelEnabled() const
{
    return QSettings("Arento", "ArentoOS").value("startmenu/showPhoneLink", false).toBool();
}

QString StartMenu::relativeTimeText(const QDateTime &then, const QDateTime &now)
{
    if (!then.isValid() || !now.isValid())
        return QString();
    const qint64 secs = then.secsTo(now);
    if (secs < 60)
        return QStringLiteral("Zojuist");
    if (secs < 3600)
        return QStringLiteral("%1 min. geleden").arg(secs / 60);
    if (then.date() == now.date())
        return QStringLiteral("%1 uur geleden").arg(secs / 3600);
    if (then.date() == now.date().addDays(-1))
        return QStringLiteral("Gisteren om %1").arg(then.toString(QStringLiteral("HH:mm")));
    const qint64 days = then.date().daysTo(now.date());
    if (days < 7)
        return QStringLiteral("%1 dagen geleden").arg(days);
    const QLocale nl(QLocale::Dutch, QLocale::Netherlands);
    return nl.toString(then.date(), then.date().year() == now.date().year() ? QStringLiteral("d MMM")
                                                                            : QStringLiteral("d MMM yyyy"));
}

void StartMenu::savePinnedState() const
{
    QJsonArray folders;
    for (const StartFolder &f : m_folders)
        folders.append(QJsonObject{{"id", f.id}, {"name", f.name}, {"apps", QJsonArray::fromStringList(f.appIds)}});
    QSettings s("Arento", "ArentoOS");
    s.setValue("startmenu/pinnedIds", m_pinnedIds);
    s.setValue("startmenu/folders", QString::fromUtf8(QJsonDocument(folders).toJson(QJsonDocument::Compact)));
}

void StartMenu::loadPinnedState()
{
    const QSettings s("Arento", "ArentoOS");
    if (!s.contains("startmenu/pinnedIds"))
        return;
    const QStringList ids = s.value("startmenu/pinnedIds").toStringList();
    QList<StartFolder> folders;
    for (const QJsonValue &v : QJsonDocument::fromJson(s.value("startmenu/folders").toString().toUtf8()).array()) {
        const QJsonObject o = v.toObject();
        StartFolder f;
        f.id = o["id"].toString();
        f.name = o["name"].toString();
        for (const QJsonValue &a : o["apps"].toArray())
            f.appIds << a.toString();
        if (!f.id.isEmpty())
            folders << f;
    }
    m_pinnedIds = ids;
    m_folders = folders;
}

void StartMenu::unpinApp(const QString &appId)
{
    m_pinnedIds.removeAll(appId);
    savePinnedState();
    rebuildPinnedGrid();
}

bool StartMenu::isPinned(const QString &appId) const
{
    if (m_pinnedIds.contains(appId))
        return true;
    for (const StartFolder &f : m_folders) {
        if (f.appIds.contains(appId))
            return true;
    }
    return false;
}

void StartMenu::pinApp(const QString &appId)
{
    if (appId.isEmpty() || isPinned(appId))
        return;
    m_pinnedIds << appId;
    savePinnedState();
    rebuildPinnedGrid();
}

void StartMenu::addTaskbarPinAction(QMenu *menu, const QString &appId)
{
    const bool pinned = Taskbar::pinnedApps().contains(appId);
    menu->addAction(pinned ? "Losmaken van taakbalk" : "Aan taakbalk vastmaken", this,
                    [this, appId, pinned] { emit taskbarPinRequested(appId, !pinned); });
}

void StartMenu::showAllAppsMenu(const QPoint &pos)
{
    QListWidgetItem *item = m_allAppsList->itemAt(pos);
    if (!item || !(item->flags() & Qt::ItemIsSelectable))
        return; // a letter header
    QString appId = item->data(Qt::UserRole).toString();
    const int installed = item->data(Qt::UserRole + 1).toInt();
    if (appId.isEmpty() && installed >= 0 && installed < m_installedApps.size())
        appId = AppIndex::pinIdForApp(m_installedApps.at(installed));
    if (appId.isEmpty())
        return;
    QMenu m(this);
    m.addAction(item->icon(), "Openen", this, [this, appId] { hide(); emit openAppRequested(appId); });
    m.addSeparator();
    if (m_pinnedIds.contains(appId))
        m.addAction("Losmaken van Start", this, [this, appId] { unpinApp(appId); });
    else if (!isPinned(appId))
        m.addAction("Aan Start vastmaken", this, [this, appId] { pinApp(appId); });
    addTaskbarPinAction(&m, appId);
    m.exec(m_allAppsList->viewport()->mapToGlobal(pos));
}

QString StartMenu::createFolderFromDrop(const QString &dragAppId, const QString &targetAppId)
{
    if (dragAppId.isEmpty() || targetAppId.isEmpty() || dragAppId == targetAppId)
        return QString();
    // "Meer apps" is a menu, not an app, and a folder cannot be dropped into a folder
    if (dragAppId.startsWith("folder:") || dragAppId.startsWith("userfolder:") || targetAppId == "folder:more")
        return QString();

    // If dropping onto an existing folder, append to it
    for (auto &f : m_folders) {
        if (f.id == targetAppId) {
            if (!f.appIds.contains(dragAppId)) f.appIds << dragAppId;
            m_pinnedIds.removeAll(dragAppId);
            savePinnedState();
            rebuildPinnedGrid();
            return f.id;
        }
    }

    const int targetIdx = m_pinnedIds.indexOf(targetAppId);
    if (targetIdx < 0) return QString();

    StartFolder nf;
    int nextNo = 1;
    for (const StartFolder &f : m_folders)
        nextNo = qMax(nextNo, f.id.section(':', 1).toInt() + 1);
    nf.id = QString("userfolder:%1").arg(nextNo);
    nf.name = "Map";
    nf.appIds << targetAppId << dragAppId;
    m_folders << nf;

    m_pinnedIds[targetIdx] = nf.id;
    m_pinnedIds.removeAll(dragAppId);
    savePinnedState();
    rebuildPinnedGrid();
    return nf.id;
}

bool StartMenu::renameFolder(const QString &folderId, const QString &newName)
{
    if (newName.trimmed().isEmpty()) return false;
    for (auto &f : m_folders) {
        if (f.id == folderId) {
            f.name = newName.trimmed();
            savePinnedState();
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
            if (QWidget *old = it->widget()) {
                old->hide();
                old->deleteLater();
            }
            delete it;
        }
        delete m_pinnedHost->layout();
    }

    auto *grid = new QGridLayout(m_pinnedHost);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(kTileSpacing);
    grid->setVerticalSpacing(kTileSpacing);
    grid->setAlignment(Qt::AlignLeft | Qt::AlignTop);

    // One page of the pinned grid (6 columns x 3 rows in the standard layout; fewer when the
    // panel is smaller, see pinColumnsForWidth / homeRowsForHeight)
    const int columns = pinColumnsForWidth(m_panelSize.width());
    const int perPage = pinsPerPage();
    const int pages = pinnedPageCount();
    m_pinPage = qBound(0, m_pinPage, pages - 1);
    const int rows = qMax(1, perPage / columns);
    m_pinnedHost->setFixedHeight(rows * kTileHeight + (rows - 1) * kTileSpacing);
    const int first = m_pinPage * perPage;
    const int last = qMin(int(m_pinnedIds.size()), first + perPage);
    for (int idx = 0; first + idx < last; ++idx) {
        const QString id = m_pinnedIds.at(first + idx);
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
        auto *b = new StartAppTile(id, m_pinnedHost);
        b->setText(label);
        b->setIcon(icon);
        b->setIconSize(QSize(32, 32));
        b->onAppDropped = [this, id](const QString &dragId, StartAppTile::Side side) {
            if (side == StartAppTile::Side::On)
                createFolderFromDrop(dragId, id);
            else
                movePinned(dragId, id, side == StartAppTile::Side::After);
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
            QMenu m(this);
            if (m_pinnedIds.value(0) != id)
                m.addAction("Naar voren verplaatsen", this, [this, id] {
                    movePinned(id, QString(), false);
                    setPinnedPage(0);
                });
            if (isUserFolder) {
                m.addAction("Map openen / hernoemen", this, [this, id] { openFolderDialog(id); });
            } else {
                m.addAction("Losmaken van Start", this, [this, id] { unpinApp(id); });
                if (!id.startsWith("folder:")) // "Meer apps" is a menu, not an app
                    addTaskbarPinAction(&m, id);
                if (!AppIndex::isInstalledAppId(id)) m.addAction("Als beheerder uitvoeren", this, [this, id] {
                    hide();
                    const QString bin = QFileInfo::exists("/usr/local/bin/arento")
                        ? QStringLiteral("/usr/local/bin/arento")
                        : QCoreApplication::applicationFilePath();
                    QStringList args = {bin, "--app=" + id};
                    const QString wl = qEnvironmentVariable("WAYLAND_DISPLAY");
                    const QString xdg = qEnvironmentVariable("XDG_RUNTIME_DIR");
                    if (!wl.isEmpty()) args << ("--wayland-display=" + wl);
                    if (!xdg.isEmpty()) args << ("--xdg-runtime-dir=" + xdg);
                    QProcess::startDetached("pkexec", args);
                });
                m.addAction("Bestandslocatie openen", this, [this, id] {
                    hide();
                    const QString entry = AppIndex::appForPinId(id).desktopFile;
                    emit openPathRequested(entry.isEmpty() ? QStringLiteral("/usr/local/bin") : QFileInfo(entry).absolutePath());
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
        grid->addWidget(b, idx / columns, idx % columns);
    }

    // Page dots on the right (Windows 11 pinned pager), only with more than one page
    if (auto *dl = m_pinDots ? qobject_cast<QBoxLayout *>(m_pinDots->layout()) : nullptr) {
        QLayoutItem *di;
        while ((di = dl->takeAt(0)) != nullptr) {
            if (QWidget *old = di->widget()) {
                old->hide();
                old->deleteLater();
            }
            delete di;
        }
        for (int pg = 0; pages > 1 && pg < pages; ++pg) {
            auto *dot = new QPushButton(m_pinDots);
            dot->setObjectName(pg == m_pinPage ? "startPinDotActive" : "startPinDot");
            dot->setFixedSize(6, 6);
            dot->setFocusPolicy(Qt::NoFocus);
            dot->setToolTip(QStringLiteral("Pagina %1 van %2").arg(pg + 1).arg(pages));
            connect(dot, &QPushButton::clicked, this, [this, pg] { setPinnedPage(pg); });
            dl->addWidget(dot, 0, Qt::AlignHCenter);
        }
        m_pinDots->setVisible(pages > 1);
    }
}
