#include "explorer.h"
#include "appprocess.h"
#include "contextmenu.h"
#include "explorerextras.h"
#include "settingspro.h"
#include "hardwarepro.h"
#include "sysbackends.h"
#include "pluginapi.h"
#include <QListWidget>
#include "icons.h"
#include "fileops.h"
#include "gaming.h"
#include "security.h"
#include "powertoys.h"
#include <QFileSystemModel>
#include <QPlainTextEdit>
#include <QSettings>
#include <QCheckBox>
#include <QMouseEvent>
#include <QDirIterator>
#include <QRegularExpression>
#include <unistd.h>
#include <QFileIconProvider>
#include <QListView>
#include <QTreeView>
#include <QTreeWidget>
#include <QComboBox>
#include <QPainter>
#include <QHeaderView>
#include <QStackedWidget>
#include <QScrollArea>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QTabBar>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QSplitter>
#include <QMenu>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QProgressBar>
#include <QInputDialog>
#include <QMessageBox>
#include <QDesktopServices>
#include <QApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QUrl>
#include <QDir>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QFileInfo>
#include <QDateTime>
#include <QProcess>
#include <QImageReader>
#include <QCryptographicHash>
#include <QTabWidget>
#include <QCheckBox>
#include <QPushButton>
#include "asyncproc.h"
#include <QCache>
#include <QMutex>
#include <QMutexLocker>
#include <QMimeData>
#include <QDrag>
#include <QDropEvent>
#include <QTimer>
#include <QFileDialog>
#include <QHash>
#include <functional>
#include "fluentfont.h"

namespace {
const QString kThisPcUri = QStringLiteral("thispc://");
const QString kGalleryUri = QStringLiteral("gallery://");
const QString kNetworkUri = QStringLiteral("network://");
const QString kTagUriPrefix = QStringLiteral("tag://");
const QString kGvfsConnectUri = QStringLiteral("gvfs-connect://");

bool isVirtualUri(const QString &p)
{
    return p == kThisPcUri || p == kGalleryUri || p == kNetworkUri
        || p.startsWith(kTagUriPrefix) || p == kGvfsConnectUri;
}

// Item views that start a real file drag (text/uri-list) instead of the model's default drag
template <typename Base>
class FileDragView : public Base
{
public:
    using Base::Base;
    std::function<void(QAbstractItemView *)> dragStarter;

protected:
    void startDrag(Qt::DropActions supportedActions) override
    {
        if (dragStarter)
            dragStarter(this);
        else
            Base::startDrag(supportedActions);
    }
};
using FileDragListView = FileDragView<QListView>;
using FileDragTreeView = FileDragView<QTreeView>;

QIcon colorDotIcon(const QColor &c)
{
    QPixmap pm(14, 14);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawEllipse(2, 2, 10, 10);
    return QIcon(pm);
}

QColor tagColorForName(const QString &tag)
{
    if (tag == "Rood" || tag == "Belangrijk") return QColor("#ef4444");
    if (tag == "Oranje") return QColor("#f97316");
    if (tag == "Geel") return QColor("#eab308");
    if (tag == "Groen") return QColor("#22c55e");
    if (tag == "Blauw" || tag == "Werk") return QColor("#3b82f6");
    if (tag == "Paars") return QColor("#a855f7");
    return QColor("#64748b");
}

class WinFileIconProvider : public QFileIconProvider
{
public:
    QIcon icon(IconType type) const override
    {
        if (type == Folder || type == Drive || type == Desktop)
            return WinIcons::folder(52);
        return WinIcons::fileDoc(52);
    }

    QIcon icon(const QFileInfo &info) const override
    {
        if (info.isDir())
            return WinIcons::folder(52);

        const QString ext = info.suffix().toLower();
        static const QStringList imgExts = {"png", "jpg", "jpeg", "webp", "bmp", "gif"};
        if (imgExts.contains(ext) && info.size() > 0 && info.size() < 8 * 1024 * 1024) {
            const QString key = info.absoluteFilePath() + QLatin1Char('|')
                              + QString::number(info.lastModified().toSecsSinceEpoch());
            {
                QMutexLocker lock(&m_mutex);
                if (auto *cached = m_cache.object(key))
                    return *cached;
            }
            // Freedesktop.org Thumbnail Cache (~/.cache/thumbnails/normal/<md5>.png)
            const QString thumbDir = QDir::homePath() + "/.cache/thumbnails/normal";
            const QByteArray uri = QUrl::fromLocalFile(info.canonicalFilePath().isEmpty()
                                                       ? info.absoluteFilePath()
                                                       : info.canonicalFilePath()).toEncoded();
            const QString md5 = QString::fromLatin1(QCryptographicHash::hash(uri, QCryptographicHash::Md5).toHex());
            const QString thumbPath = thumbDir + "/" + md5 + ".png";
            QImage img;
            const QFileInfo tfi(thumbPath);
            if (tfi.exists() && tfi.lastModified() >= info.lastModified()) {
                img.load(thumbPath);
            }
            if (img.isNull()) {
                QImageReader reader(info.absoluteFilePath());
                reader.setAutoTransform(true);
                reader.setScaledSize(QSize(128, 128));
                img = reader.read();
                if (!img.isNull()) {
                    QDir().mkpath(thumbDir);
                    img.save(thumbPath, "PNG");
                }
            }
            if (!img.isNull()) {
                QIcon ic(QPixmap::fromImage(img.scaled(56, 56, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
                QMutexLocker lock(&m_mutex);
                m_cache.insert(key, new QIcon(ic));
                return ic;
            }
        }
        return WinIcons::fileDoc(52);
    }

private:
    mutable QMutex m_mutex;
    mutable QCache<QString, QIcon> m_cache{160};
};

// Static lifetime guarantees QFileSystemModel's background gatherer thread never dereferences a freed provider
WinFileIconProvider *sharedIconProvider()
{
    static WinFileIconProvider provider;
    return &provider;
}

QString formatSize(qint64 bytes)
{
    if (bytes < 1024)
        return QString("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QString("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024LL * 1024 * 1024)
        return QString("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    return QString("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

QString trashFilesDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash/files";
}

QString trashInfoDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash/info";
}
} // namespace


namespace {
// Fluent glyph icon on a button; keeps the text glyph when the icon font is missing.
// Icon-only buttons get an accessible name (screen readers cannot read a QIcon):
// the given name, else the visible label, else the tooltip without its shortcut.
void setFluentButton(QAbstractButton *b, const QString &key, const QString &label,
                     const QString &accessibleName = QString())
{
    QString name = accessibleName;
    if (name.isEmpty())
        name = QString(label).remove(QChar(0x2304)).trimmed();
    if (name.isEmpty())
        name = b->toolTip().section(QStringLiteral(" ("), 0, 0).trimmed();
    if (!name.isEmpty() && b->accessibleName().isEmpty())
        b->setAccessibleName(name);
    if (!FluentFont::tag(b, key, 16))
        return;
    if (!label.endsWith(QChar(0x2304))) {
        b->setText(label);
        return;
    }
    // Dropdown: Fluent chevron on the right instead of a fallback-font "⌄" glyph.
    // Trailing spaces (measured in the UI font) reserve its room in sizeHint().
    b->setText(label.chopped(1).trimmed() + QStringLiteral("     "));
    auto *chevron = new QLabel(b);
    chevron->setAttribute(Qt::WA_TransparentForMouseEvents);
    chevron->setStyleSheet(QStringLiteral("background: transparent;"));
    FluentFont::tag(chevron, QStringLiteral("chevron_down"), 12);
    auto *lay = new QHBoxLayout(b);
    lay->setContentsMargins(0, 0, 8, 0);
    lay->addStretch();
    lay->addWidget(chevron, 0, Qt::AlignVCenter);
    b->setMinimumWidth(b->sizeHint().width()); // never squeeze the text under the chevron
}
} // namespace

Explorer::Explorer(const QString &startPath, QWidget *parent)
    : QWidget(parent)
    , m_tabs(new QTabBar(this))
    , m_model(new QFileSystemModel(this))
    , m_view(new FileDragListView(this))
    , m_treeView(new FileDragTreeView(this))
    , m_thisPcPage(new QScrollArea(this))
    , m_galleryPage(new QScrollArea(this))
    , m_networkPage(new QScrollArea(this))
    , m_pathEdit(new QLineEdit(this))
    , m_searchEdit(new QLineEdit(this))
    , m_back(new QPushButton("\u2190", this))
    , m_forward(new QPushButton("\u2192", this))
    , m_up(new QPushButton("\u2191", this))
    , m_refresh(new QPushButton("\u21BB", this))
    , m_places(new QListWidget(this))
    , m_detailsPane(new QWidget(this))
    , m_detIcon(new QLabel(m_detailsPane))
    , m_detTitle(new QLabel("Selecteer een item", m_detailsPane))
    , m_detMeta(new QLabel(m_detailsPane))
    , m_status(new QLabel(this))
{
    setWindowTitle("Verkenner");
    resize(1060, 660);

    // 1. Windows 11 Tab Bar strip ([🏠 Thuis ×] [+])
    auto *tabStrip = new QWidget(this);
    tabStrip->setObjectName("tabStrip");
    tabStrip->setFixedHeight(36);
    auto *tsl = new QHBoxLayout(tabStrip);
    tsl->setContentsMargins(6, 0, 8, 0);
    tsl->setSpacing(4);
    m_tabs->setTabsClosable(false);
    m_tabs->setExpanding(false);
    m_tabs->setDrawBase(false);
    auto *addTabBtn = new QPushButton("+", tabStrip);
    addTabBtn->setFixedSize(28, 28);
    addTabBtn->setToolTip("Nieuw tabblad");
    addTabBtn->setFocusPolicy(Qt::NoFocus);
    connect(addTabBtn, &QPushButton::clicked, this, [this] { addTab(QDir::homePath()); });
    connect(m_tabs, &QTabBar::currentChanged, this, &Explorer::switchTab);
    connect(m_tabs, &QTabBar::tabCloseRequested, this, &Explorer::closeTab);
    tsl->addWidget(m_tabs);
    tsl->addWidget(addTabBtn);
    tsl->addStretch();

    // 2. Navigation + Clickable Breadcrumb Address + Live Search bar
    auto *navBar = new QWidget(this);
    navBar->setObjectName("navBar");
    navBar->setFixedHeight(44);
    auto *nl = new QHBoxLayout(navBar);
    nl->setContentsMargins(8, 5, 10, 5);
    nl->setSpacing(4);
    for (auto *b : {m_back, m_forward, m_up, m_refresh}) {
        b->setFixedSize(32, 32);
        b->setFocusPolicy(Qt::NoFocus);
    }

    m_pathStack = new QStackedWidget(navBar);
    m_pathStack->setFixedHeight(32);

    m_breadcrumbBar = new QWidget(m_pathStack);
    m_breadcrumbBar->setObjectName("breadcrumbBar");
    m_breadcrumbLayout = new QHBoxLayout(m_breadcrumbBar);
    m_breadcrumbLayout->setContentsMargins(6, 2, 6, 2);
    m_breadcrumbLayout->setSpacing(2);

    m_pathStack->addWidget(m_breadcrumbBar);
    m_pathStack->addWidget(m_pathEdit);
    m_pathStack->setCurrentIndex(0);

    m_searchEdit->setFixedWidth(210);
    m_searchEdit->setPlaceholderText("Zoeken in map...");
    m_contentSearchBtn = new QPushButton("Inhoud", navBar);
    m_contentSearchBtn->setCheckable(true);
    m_contentSearchBtn->setFixedHeight(30);
    m_contentSearchBtn->setToolTip("Zoek ook in de tekstinhoud van bestanden (Enter)");
    m_contentSearchBtn->setFocusPolicy(Qt::NoFocus);
    m_contentSearchBtn->setStyleSheet(
        "QPushButton { font-size: 11px; padding: 3px 8px; border: 1px solid rgba(128,128,128,60); border-radius: 6px; }"
        "QPushButton:checked { background: #0067c0; color: white; border-color: #0067c0; font-weight: bold; }");
    connect(m_contentSearchBtn, &QPushButton::toggled, this, [this](bool on) {
        m_contentSearchMode = on;
        m_searchEdit->setPlaceholderText(on ? "Zoek in bestandsinhoud (Enter)..." : "Zoeken in map...");
    });
    connect(m_searchEdit, &QLineEdit::returnPressed, this, [this] {
        if (m_contentSearchMode && !m_searchQuery.isEmpty())
            runContentSearch();
    });
    nl->addWidget(m_back);
    nl->addWidget(m_forward);
    nl->addWidget(m_up);
    nl->addWidget(m_refresh);
    nl->addSpacing(4);
    nl->addWidget(m_pathStack, 1);
    nl->addSpacing(6);
    nl->addWidget(m_searchEdit);
    nl->addWidget(m_contentSearchBtn);

    // 3. Full Windows 11 Command Bar
    auto *cmdBar = new QWidget(this);
    cmdBar->setObjectName("cmdBar");
    cmdBar->setFixedHeight(44);
    auto *cl = new QHBoxLayout(cmdBar);
    cl->setContentsMargins(10, 4, 10, 4);
    cl->setSpacing(4);

    auto makeCmd = [&](const QString &txt, const QString &tip) {
        auto *b = new QPushButton(txt, cmdBar);
        b->setObjectName("cmdBtn");
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };
    auto *btnNew = makeCmd("\u2295 Nieuw \u2304", "Nieuwe map of bestand");
    auto *btnCut = makeCmd("\u2702", "Knippen (Ctrl+X)");
    auto *btnCopy = makeCmd("\u2750", "Kopiëren (Ctrl+C)");
    auto *btnPaste = makeCmd("\U0001F4CB", "Plakken (Ctrl+V)");
    auto *btnRen = makeCmd("A|", "Naam wijzigen (F2)");
    auto *btnShare = makeCmd("\u21AA", "Delen (pad kopiëren naar klembord)");
    auto *btnDel = makeCmd("\U0001F5D1", "Verwijderen (Del)");
    auto *btnSort = makeCmd("\u21C5 Sorteren \u2304", "Sorteren");
    auto *btnGroup = makeCmd("\u25A4 Groeperen \u2304", "Groeperen op Naam / Datum / Type / Grootte");
    auto *btnView = makeCmd("\u2261 Weergeven \u2304", "Weergave");
    auto *btnFilter = makeCmd("\u25BD Filter \u2304", "Filterchips tonen/verbergen");
    m_checkboxBtn = makeCmd("\u2611 Selectie", "Selectievakjes bij items in-/uitschakelen");
    m_checkboxBtn->setCheckable(true);
    m_splitBtn = makeCmd("\u25EB Split", "Split-view met 2 panelen naast elkaar (F3)");
    m_splitBtn->setCheckable(true);
    auto *btnMore = makeCmd("\u2022\u2022\u2022", "Meer opties");
    auto *btnDetails = makeCmd("\u25AD Details", "Detailvenster tonen/verbergen");

    setFluentButton(addTabBtn, "add", "");
    setFluentButton(m_back, "back", "", "Terug");
    setFluentButton(m_forward, "forward", "", "Vooruit");
    setFluentButton(m_up, "up", "", "Omhoog");
    setFluentButton(m_refresh, "refresh", "", "Vernieuwen");
    setFluentButton(btnNew, "new", "Nieuw \u2304");
    setFluentButton(btnCut, "cut", "");
    setFluentButton(btnCopy, "copy", "");
    setFluentButton(btnPaste, "paste", "");
    setFluentButton(btnRen, "rename", "");
    setFluentButton(btnShare, "share", "");
    setFluentButton(btnDel, "delete", "");
    setFluentButton(btnSort, "sort", "Sorteren \u2304");
    setFluentButton(btnGroup, "view", "Groeperen \u2304");
    setFluentButton(btnView, "view", "Weergeven \u2304");
    setFluentButton(btnFilter, "filter", "Filter \u2304");
    setFluentButton(m_checkboxBtn, "checkbox", "Selectie");
    setFluentButton(m_splitBtn, "details", "Split");
    setFluentButton(btnMore, "more", "", "Meer opties");
    setFluentButton(btnDetails, "details", "Details");
    FluentFont::retint(this, m_dark);

    cl->addWidget(btnNew);
    cl->addWidget(btnCut);
    cl->addWidget(btnCopy);
    cl->addWidget(btnPaste);
    cl->addWidget(btnRen);
    cl->addWidget(btnShare);
    cl->addWidget(btnDel);
    cl->addSpacing(6);
    cl->addWidget(btnSort);
    cl->addWidget(btnGroup);
    cl->addWidget(btnView);
    cl->addWidget(btnFilter);
    cl->addWidget(m_checkboxBtn);
    cl->addWidget(m_splitBtn);
    cl->addWidget(btnMore);
    cl->addStretch();
    cl->addWidget(btnDetails);

    connect(btnNew, &QPushButton::clicked, this, [this, btnNew] {
        QMenu m(this);
        m.addAction("Map", this, &Explorer::newFolder);
        m.addAction("Tekstdocument (.txt)", this, &Explorer::newTextFile);
        m.exec(btnNew->mapToGlobal(QPoint(0, btnNew->height())));
    });
    connect(btnCut, &QPushButton::clicked, this, [this] { copySelected(true); });
    connect(btnCopy, &QPushButton::clicked, this, [this] { copySelected(false); });
    connect(btnPaste, &QPushButton::clicked, this, &Explorer::pasteClipboard);
    connect(btnRen, &QPushButton::clicked, this, &Explorer::renameSelected);
    connect(btnShare, &QPushButton::clicked, this, &Explorer::shareSelected);
    connect(btnDel, &QPushButton::clicked, this, &Explorer::deleteSelected);
    connect(btnFilter, &QPushButton::clicked, this, [this, btnFilter] {
        QMenu m(this);
        m.addAction("Alle bestanden", this, [this] {
            m_typeFilters.clear();
            applyNameFilters();
        });
        m.addAction("Afbeeldingen (*.png, *.jpg, *.webp)", this, [this] {
            m_typeFilters = {"*.png", "*.jpg", "*.jpeg", "*.webp", "*.gif", "*.bmp"};
            applyNameFilters();
        });
        m.addAction("Documenten (*.txt, *.md, *.pdf)", this, [this] {
            m_typeFilters = {"*.txt", "*.md", "*.pdf", "*.doc", "*.docx"};
            applyNameFilters();
        });
        m.addAction("Archieven (*.zip, *.tar.gz)", this, [this] {
            m_typeFilters = {"*.zip", "*.tar", "*.gz", "*.xz", "*.7z"};
            applyNameFilters();
        });
        m.exec(btnFilter->mapToGlobal(QPoint(0, btnFilter->height())));
    });
    connect(btnGroup, &QPushButton::clicked, this, [this, btnGroup] {
        QMenu m(this);
        auto addG = [&](const QString &lbl, GroupByMode mode) {
            auto *a = m.addAction(lbl, this, [this, mode] { setGroupByMode(mode); });
            a->setCheckable(true);
            a->setChecked(m_groupByMode == mode);
        };
        addG("Geen groepering", GroupByMode::None);
        m.addSeparator();
        addG("Naam (A-G / H-P / Q-Z)", GroupByMode::Name);
        addG("Datum (Vandaag / Deze week / Eerder)", GroupByMode::Date);
        addG("Type (Bestandsextensie)", GroupByMode::Type);
        addG("Grootte (<1 MB / 1-100 MB / >100 MB)", GroupByMode::Size);
        m.exec(btnGroup->mapToGlobal(QPoint(0, btnGroup->height())));
    });
    connect(m_checkboxBtn, &QPushButton::toggled, this, &Explorer::setItemCheckboxesEnabled);
    connect(m_splitBtn, &QPushButton::clicked, this, &Explorer::toggleSplitView);
    connect(btnMore, &QPushButton::clicked, this, [this, btnMore] {
        QMenu m(this);
        m.addAction("Alles selecteren (Ctrl+A)", this, [this] {
            if (auto *v = activeView()) v->selectAll();
        });
        m.addAction("Ongedaan maken (Ctrl+Z)", this, &Explorer::undoLastAction);
        m.addAction("Opnieuw (Ctrl+Y)", this, &Explorer::redoLastAction);
        m.addSeparator();
        m.addAction("Eigenschappen (Alt+Enter)", this, &Explorer::showProperties);
        m.addAction("Comprimeren naar ZIP / 7z / TAR", this, &Explorer::compressSelected);
        m.addAction("Schijfruimte analyseren (Grootste mappen)...", this, [this] { openDiskTreemap(currentDirPath()); });
        m.addAction("Netwerk / Cloud verbinden (GVFS)...", this, &Explorer::showGvfsConnectDialog);
        m.addAction("Contextmenu aanpassen (24H2)...", this, &Explorer::showCustomizeContextMenuDialog);
        m.addSeparator();
        auto *hidAct = m.addAction("Verborgen bestanden tonen");
        hidAct->setCheckable(true);
        hidAct->setChecked(m_model->filter().testFlag(QDir::Hidden));
        connect(hidAct, &QAction::triggered, this, [this](bool on) {
            auto f = m_model->filter() | QDir::AllDirs | QDir::Files | QDir::Drives | QDir::NoDotAndDotDot;
            if (on) f |= QDir::Hidden;
            else f &= ~QDir::Hidden;
            m_model->setFilter(f);
        });
        m.exec(btnMore->mapToGlobal(QPoint(0, btnMore->height())));
    });
    connect(btnSort, &QPushButton::clicked, this, [this, btnSort] {
        QMenu m(this);
        m.addAction("Naam (A-Z)", this, [this] { sortBy(0, Qt::AscendingOrder); });
        m.addAction("Naam (Z-A)", this, [this] { sortBy(0, Qt::DescendingOrder); });
        m.addAction("Grootte", this, [this] { sortBy(1, Qt::DescendingOrder); });
        m.addAction("Type", this, [this] { sortBy(2, Qt::AscendingOrder); });
        m.addAction("Gewijzigd op", this, [this] { sortBy(3, Qt::DescendingOrder); });
        m.exec(btnSort->mapToGlobal(QPoint(0, btnSort->height())));
    });
    connect(btnView, &QPushButton::clicked, this, [this, btnView] {
        QMenu m(this);
        m.addAction("Grote pictogrammen", this, [this] { setViewMode(0); });
        m.addAction("Normale pictogrammen", this, [this] { setViewMode(1); });
        m.addAction("Lijst", this, [this] { setViewMode(2); });
        m.addAction("Details", this, [this] { setViewMode(3); });
        m.addAction("Compacte weergave", this, [this] { setViewMode(4); });
        m.addSeparator();
        auto *chkAct = m.addAction("Selectievakjes bij items");
        chkAct->setCheckable(true);
        chkAct->setChecked(m_itemCheckboxes);
        connect(chkAct, &QAction::triggered, this, &Explorer::setItemCheckboxesEnabled);
        auto *splAct = m.addAction("Split-view (2 panelen, F3)");
        splAct->setCheckable(true);
        splAct->setChecked(m_splitViewVisible);
        connect(splAct, &QAction::triggered, this, &Explorer::toggleSplitView);
        m.addAction("Kolommen aanpassen...", this, [this, btnView] {
            showDetailsColumnMenu(m_treeView->header()->mapFromGlobal(btnView->mapToGlobal(QPoint(0, btnView->height()))));
        });
        m.addSeparator();
        m.addAction("Voorbeeld- en detailvenster (Alt+P)", this, &Explorer::toggleDetailsPane);
        m.exec(btnView->mapToGlobal(QPoint(0, btnView->height())));
    });
    connect(btnDetails, &QPushButton::clicked, this, &Explorer::toggleDetailsPane);

    // 4. File model + Icon/List View + Details TreeView + Deze pc Drive View
    m_model->setIconProvider(sharedIconProvider());
    m_model->setFilter(QDir::AllDirs | QDir::Files | QDir::Drives | QDir::NoDotAndDotDot);
    m_model->setRootPath(QDir::rootPath());
    m_model->setReadOnly(false);
    m_model->setNameFilterDisables(false);

    // Icon / List view
    m_view->setModel(m_model);
    m_view->setViewMode(QListView::IconMode);
    m_view->setResizeMode(QListView::Adjust);
    m_view->setGridSize(QSize(128, 100));
    m_view->setIconSize(QSize(48, 48));
    m_view->setWordWrap(true);
    m_view->setUniformItemSizes(true);
    m_view->setDragEnabled(true);
    m_view->setAcceptDrops(true);
    m_view->setDropIndicatorShown(true);
    m_view->setDragDropMode(QAbstractItemView::DragDrop);
    m_view->setDefaultDropAction(Qt::MoveAction);
    m_view->setEditTriggers(QAbstractItemView::EditKeyPressed);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);

    // Real Windows 11 Details view (QTreeView with sortable columns)
    m_treeView->setModel(m_model);
    m_treeView->setItemsExpandable(false);
    m_treeView->setRootIsDecorated(false);
    m_treeView->setSortingEnabled(true);
    m_treeView->setObjectName("detailsView");
    // Clicking a column header sorts the model directly: remember it for the grouped view
    connect(m_treeView->header(), &QHeaderView::sortIndicatorChanged, this, &Explorer::rememberSort);
    m_treeView->setUniformRowHeights(true);
    m_treeView->setIconSize(QSize(20, 20));
    m_treeView->setDragEnabled(true);
    m_treeView->setAcceptDrops(true);
    m_treeView->setDropIndicatorShown(true);
    m_treeView->setDragDropMode(QAbstractItemView::DragDrop);
    m_treeView->setDefaultDropAction(Qt::MoveAction);
    m_treeView->setEditTriggers(QAbstractItemView::EditKeyPressed);
    m_treeView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_treeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_treeView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_treeView->header()->setStretchLastSection(true);
    m_treeView->header()->setSortIndicatorShown(true);
    m_treeView->header()->setSectionsMovable(true);
    m_treeView->header()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_treeView->header(), &QHeaderView::customContextMenuRequested, this, &Explorer::showDetailsColumnMenu);
    connect(m_treeView->header(), &QHeaderView::sectionResized, this, [this](int, int, int) {
        if (!m_restoringColumns && !isVirtualUri(m_currentPath) && !m_currentPath.isEmpty())
            saveColumnWidthsForFolder(m_currentPath);
    });
    m_treeView->setColumnWidth(0, 320);
    m_treeView->setColumnWidth(1, 100);
    m_treeView->setColumnWidth(2, 130);

    // Collapsible Group-By & Tag-Filter Tree Widget (page 5)
    m_groupedTree = new QTreeWidget(this);
    m_groupedTree->setHeaderLabels({"Naam", "Grootte", "Type", "Gewijzigd", "Rechten", "Auteur", "Afmetingen", "Duur", "Bitrate"});
    m_groupedTree->setAlternatingRowColors(false);
    m_groupedTree->setUniformRowHeights(true);
    m_groupedTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_groupedTree->header()->setSectionsMovable(true);
    m_groupedTree->header()->setStretchLastSection(true);
    m_groupedTree->header()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_groupedTree->header(), &QHeaderView::customContextMenuRequested, this, &Explorer::showDetailsColumnMenu);
    // Grouped view: its items are not QFileSystemModel indexes (and file actions work on the
    // normal views' selection), so it gets the background menu, e.g. to switch grouping off.
    m_groupedTree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_groupedTree, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        popupContextMenu(QPersistentModelIndex(), m_groupedTree->viewport()->mapToGlobal(pos));
    });
    connect(m_groupedTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) {
        if (!item) return;
        const QString p = item->data(0, Qt::UserRole).toString();
        if (p.isEmpty()) return;
        const QFileInfo fi(p);
        if (fi.isDir()) navigate(p);
        else {
            const QModelIndex idx = m_model->index(p);
            if (idx.isValid()) openItem(idx);
            else QDesktopServices::openUrl(QUrl::fromLocalFile(p));
        }
    });

    // Deze pc, Galerij & Netwerk pages
    for (auto *sa : {m_thisPcPage, m_galleryPage, m_networkPage}) {
        sa->setWidgetResizable(true);
        sa->setFrameShape(QFrame::NoFrame);
    }

    m_viewStack = new QStackedWidget(this);
    m_viewStack->addWidget(m_view);        // index 0: Icon / List / Compact
    m_viewStack->addWidget(m_treeView);    // index 1: Details
    m_viewStack->addWidget(m_thisPcPage);  // index 2: Deze pc
    m_viewStack->addWidget(m_galleryPage); // index 3: Galerij (timeline)
    m_viewStack->addWidget(m_networkPage); // index 4: Netwerk & Cloud
    m_viewStack->addWidget(m_groupedTree); // index 5: Grouped / Tag View

    m_view->viewport()->installEventFilter(this);
    m_treeView->viewport()->installEventFilter(this);
    static_cast<FileDragListView *>(m_view)->dragStarter = [this](QAbstractItemView *v) { startFileDrag(v); };
    static_cast<FileDragTreeView *>(m_treeView)->dragStarter = [this](QAbstractItemView *v) { startFileDrag(v); };
    m_places->setAcceptDrops(true);
    m_places->viewport()->setAcceptDrops(true);
    m_places->viewport()->installEventFilter(this);

    // 5. Left Navigation Sidebar (with right-click Unpin / Safe Eject)
    m_places->setMinimumWidth(185);
    m_places->setMaximumWidth(260);
    m_places->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_places, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        auto *it = m_places->itemAt(pos);
        if (!it) return;
        const QString p = it->data(Qt::UserRole).toString();
        QMenu m(this);
        if (!isVirtualUri(p))
            m.addAction("Openen in nieuw tabblad", this, [this, p] { addTab(p); });
        const QStringList pinned = QSettings("Arento", "ArentoOS").value("explorer/pinnedFolders").toStringList();
        if (pinned.contains(p))
            m.addAction("Losmaken van Snelle toegang", this, [this, p] { togglePinFolder(p); });
        if (p.startsWith("/media/") || p.startsWith("/mnt/") || p.startsWith("/run/media/")) {
            m.addSeparator();
            m.addAction("Veilig verwijderen (uitwerpen)", this, [this, p] { ejectExternalDrive(p); });
        }
        if (!m.isEmpty())
            m.exec(m_places->viewport()->mapToGlobal(pos));
    });
    rebuildPlaces();

    // 6. Right Live Preview & Details Pane (Alt+P)
    m_detailsPane->setObjectName("detailsPane");
    m_detailsPane->setFixedWidth(274);
    auto *dl = new QVBoxLayout(m_detailsPane);
    dl->setContentsMargins(16, 16, 16, 16);
    dl->setSpacing(10);
    m_detIcon->setAlignment(Qt::AlignCenter);
    m_detTitle->setWordWrap(true);
    m_detTitle->setAlignment(Qt::AlignCenter);
    m_detTitle->setObjectName("detTitle");
    m_detMeta->setWordWrap(true);
    m_detMeta->setObjectName("detMeta");
    m_detTextPreview = new QPlainTextEdit(m_detailsPane);
    m_detTextPreview->setReadOnly(true);
    m_detTextPreview->setMaximumHeight(220);
    m_detTextPreview->setStyleSheet("QPlainTextEdit { font-family: monospace; font-size: 11px; border: 1px solid rgba(128,128,128,50); border-radius: 6px; padding: 6px; }");
    m_detTextPreview->hide();

    auto *detBtnRow = new QHBoxLayout();
    detBtnRow->setSpacing(6);
    m_detOpenBtn = new QPushButton("Openen", m_detailsPane);
    m_detOpenBtn->setObjectName("actionBtn");
    m_detOpenBtn->setFocusPolicy(Qt::NoFocus);
    m_detPropsBtn = new QPushButton("Eigenschappen", m_detailsPane);
    m_detPropsBtn->setObjectName("homePill");
    m_detPropsBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_detOpenBtn, &QPushButton::clicked, this, [this] {
        const auto sel = selectedFileIndexes();
        if (!sel.isEmpty()) openItem(sel.first());
    });
    connect(m_detPropsBtn, &QPushButton::clicked, this, &Explorer::showProperties);
    detBtnRow->addWidget(m_detOpenBtn);
    detBtnRow->addWidget(m_detPropsBtn);

    dl->addWidget(m_detIcon);
    dl->addWidget(m_detTitle);
    dl->addWidget(m_detTextPreview);
    dl->addWidget(m_detMeta);
    dl->addLayout(detBtnRow);
    dl->addStretch();
    m_detailsPane->hide();

    // Center wrapper: Home pills + Trash action banner + view stack
    auto *centerWrap = new QWidget(this);
    auto *cwl = new QVBoxLayout(centerWrap);
    cwl->setContentsMargins(0, 0, 0, 0);
    cwl->setSpacing(0);

    m_homePills = new QWidget(centerWrap);
    m_homePills->setObjectName("homePills");
    auto *hpl = new QHBoxLayout(m_homePills);
    hpl->setContentsMargins(16, 10, 16, 8);
    hpl->setSpacing(8);
    auto makePill = [&](const QString &txt, bool active) {
        auto *b = new QPushButton(txt, m_homePills);
        b->setFocusPolicy(Qt::NoFocus);
        b->setProperty("pillActive", active);
        b->setObjectName("homePill");
        return b;
    };
    auto *pRec = makePill("Recente", true);
    auto *pFav = makePill("Favorieten", false);
    auto *pShr = makePill("Gedeeld", false);
    auto activatePill = [pRec, pFav, pShr](QPushButton *target) {
        for (auto *b : {pRec, pFav, pShr}) {
            b->setProperty("pillActive", b == target);
            b->style()->unpolish(b);
            b->style()->polish(b);
        }
    };
    connect(pRec, &QPushButton::clicked, this, [this, pRec, activatePill] {
        activatePill(pRec);
        sortBy(3, Qt::DescendingOrder);
    });
    connect(pFav, &QPushButton::clicked, this, [this, pFav, activatePill] {
        activatePill(pFav);
        sortBy(0, Qt::AscendingOrder);
    });
    connect(pShr, &QPushButton::clicked, this, [this, pShr, activatePill] {
        activatePill(pShr);
        navigate(QDir::homePath());
    });
    hpl->addWidget(pRec);
    hpl->addWidget(pFav);
    hpl->addWidget(pShr);
    hpl->addStretch();
    cwl->addWidget(m_homePills);

    // Recycle Bin banner (visible only when viewing Trash)
    m_trashBar = new QWidget(centerWrap);
    m_trashBar->setObjectName("trashBar");
    auto *tbl = new QHBoxLayout(m_trashBar);
    tbl->setContentsMargins(16, 8, 16, 8);
    tbl->setSpacing(10);
    auto *trashInfo = new QLabel("Prullenbak — verwijderde bestanden kunnen worden teruggezet of definitief gewist.", m_trashBar);
    trashInfo->setObjectName("trashInfo");
    auto *btnRestore = new QPushButton("Terugzetten", m_trashBar);
    btnRestore->setObjectName("actionBtn");
    btnRestore->setFocusPolicy(Qt::NoFocus);
    auto *btnEmpty = new QPushButton("Prullenbak leegmaken", m_trashBar);
    btnEmpty->setObjectName("dangerBtn");
    btnEmpty->setFocusPolicy(Qt::NoFocus);
    connect(btnRestore, &QPushButton::clicked, this, &Explorer::restoreFromTrash);
    connect(btnEmpty, &QPushButton::clicked, this, &Explorer::emptyTrash);
    tbl->addWidget(trashInfo, 1);
    tbl->addWidget(btnRestore);
    tbl->addWidget(btnEmpty);
    m_trashBar->hide();
    cwl->addWidget(m_trashBar);

    // Advanced Search Filter Chips Bar (Type, >100 MB, Vandaag/Deze week/Dit jaar, Submappen)
    m_filterChipsBar = new QWidget(centerWrap);
    m_filterChipsBar->setObjectName("filterChipsBar");
    auto *fcl = new QHBoxLayout(m_filterChipsBar);
    fcl->setContentsMargins(14, 5, 14, 5);
    fcl->setSpacing(6);
    auto makeChip = [&](const QString &txt, bool checkable = true) {
        auto *b = new QPushButton(txt, m_filterChipsBar);
        b->setObjectName("homePill");
        b->setCheckable(checkable);
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };
    auto *chipImg = makeChip("Afbeeldingen");
    auto *chipDoc = makeChip("Documenten");
    auto *chipVid = makeChip("Video");
    auto *chipBig = makeChip(">100 MB");
    auto *chipDay = makeChip("Vandaag");
    auto *chipWeek = makeChip("Deze week");
    auto *chipYear = makeChip("Dit jaar");
    auto *chipSub = makeChip("Submappen");
    chipSub->setChecked(true);
    auto syncChipStyle = [](QPushButton *b) {
        b->setProperty("pillActive", b->isChecked());
        b->style()->unpolish(b);
        b->style()->polish(b);
    };
    syncChipStyle(chipSub);

    auto rebuildTypeChips = [this, chipImg, chipDoc, chipVid, syncChipStyle]() {
        m_typeFilters.clear();
        if (chipImg->isChecked()) m_typeFilters << "*.png" << "*.jpg" << "*.jpeg" << "*.webp" << "*.gif" << "*.bmp";
        if (chipDoc->isChecked()) m_typeFilters << "*.txt" << "*.md" << "*.pdf" << "*.doc" << "*.docx" << "*.odt";
        if (chipVid->isChecked()) m_typeFilters << "*.mp4" << "*.mkv" << "*.webm" << "*.mov" << "*.avi";
        for (auto *b : {chipImg, chipDoc, chipVid}) syncChipStyle(b);
        applyNameFilters();
    };
    connect(chipImg, &QPushButton::toggled, this, rebuildTypeChips);
    connect(chipDoc, &QPushButton::toggled, this, rebuildTypeChips);
    connect(chipVid, &QPushButton::toggled, this, rebuildTypeChips);
    connect(chipBig, &QPushButton::toggled, this, [this, chipBig, syncChipStyle](bool on) {
        syncChipStyle(chipBig);
        setSearchSizeFilterMb(on ? 100 : 0);
    });
    auto setDateChip = [this, chipDay, chipWeek, chipYear, syncChipStyle](QPushButton *src, int days) {
        const bool on = src->isChecked();
        for (auto *b : {chipDay, chipWeek, chipYear}) {
            if (b != src && b->isChecked()) {
                b->blockSignals(true);
                b->setChecked(false);
                b->blockSignals(false);
            }
            syncChipStyle(b);
        }
        setSearchModifiedDays(on ? days : 0);
    };
    connect(chipDay, &QPushButton::toggled, this, [chipDay, setDateChip](bool) { setDateChip(chipDay, 1); });
    connect(chipWeek, &QPushButton::toggled, this, [chipWeek, setDateChip](bool) { setDateChip(chipWeek, 7); });
    connect(chipYear, &QPushButton::toggled, this, [chipYear, setDateChip](bool) { setDateChip(chipYear, 365); });
    connect(chipSub, &QPushButton::toggled, this, [this, chipSub, syncChipStyle](bool on) {
        syncChipStyle(chipSub);
        setSearchIncludeSubfolders(on);
    });
    for (auto *b : {chipImg, chipDoc, chipVid, chipBig, chipDay, chipWeek, chipYear, chipSub})
        fcl->addWidget(b);
    fcl->addStretch();
    cwl->addWidget(m_filterChipsBar);

    m_paneSplitter = new QSplitter(Qt::Horizontal, centerWrap);
    m_paneSplitter->setHandleWidth(2);
    m_paneSplitter->addWidget(m_viewStack);
    auto *splitDragView = new FileDragTreeView(m_paneSplitter);
    splitDragView->dragStarter = [this](QAbstractItemView *v) { startFileDrag(v); };
    m_splitView = splitDragView;
    m_splitView->setModel(m_model);
    m_splitView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_splitView->setDragEnabled(true);
    m_splitView->setAcceptDrops(true);
    m_splitView->setDragDropMode(QAbstractItemView::DragDrop);
    m_splitView->viewport()->installEventFilter(this);
    m_splitView->setItemsExpandable(false);
    m_splitView->setRootIsDecorated(false);
    m_splitView->setSortingEnabled(true);
    m_splitView->setUniformRowHeights(true);
    m_splitView->setIconSize(QSize(20, 20));
    m_splitView->header()->setSectionsMovable(true);
    m_splitView->header()->setStretchLastSection(true);
    connect(m_splitView, &QTreeView::doubleClicked, this, [this](const QModelIndex &idx) {
        const QString p = m_model->filePath(idx);
        if (m_model->isDir(idx)) m_splitView->setRootIndex(m_model->index(p));
        else openItem(idx);
    });
    m_splitView->hide();
    m_paneSplitter->addWidget(m_splitView);
    // Remember which pane the user worked in last: Ctrl+C, Ctrl+Shift+C, Delete, F2 ... act there
    m_focusConn = connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        if (!now || !m_splitView) return;
        if (now == m_splitView || m_splitView->isAncestorOf(now))
            setSplitPaneActive(true);
        else if (now == m_view || now == m_treeView || m_view->isAncestorOf(now) || m_treeView->isAncestorOf(now))
            setSplitPaneActive(false);
    });
    connect(m_splitView->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        if (m_splitPaneFocused) {
            updateStatus();
            updateDetailsPane();
        }
    });
    connect(m_splitView->header(), &QHeaderView::sortIndicatorChanged, this, &Explorer::rememberSort);
    m_paneSplitter->setStretchFactor(0, 1);
    m_paneSplitter->setStretchFactor(1, 1);
    cwl->addWidget(m_paneSplitter, 1);

    auto *split = new QSplitter(this);
    split->setHandleWidth(1);
    split->addWidget(m_places);
    split->addWidget(centerWrap);
    split->addWidget(m_detailsPane);
    split->setStretchFactor(1, 1);
    split->setSizes({200, 860, 235});

    m_status->setObjectName("statusBar");

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(tabStrip);
    layout->addWidget(navBar);
    layout->addWidget(cmdBar);
    layout->addWidget(split, 1);
    layout->addWidget(m_status);

    connect(m_back, &QPushButton::clicked, this, &Explorer::goBack);
    connect(m_forward, &QPushButton::clicked, this, &Explorer::goForward);
    connect(m_up, &QPushButton::clicked, this, &Explorer::goUp);
    connect(m_refresh, &QPushButton::clicked, this, &Explorer::refreshView);
    connect(m_pathEdit, &QLineEdit::returnPressed, this, [this] {
        const QString target = m_pathEdit->text().trimmed();
        m_pathStack->setCurrentIndex(0);
        navigate(target);
    });
    connect(m_pathEdit, &QLineEdit::editingFinished, this, [this] {
        m_pathStack->setCurrentIndex(0);
    });
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
        m_searchQuery = t.trimmed();
        applyNameFilters();
    });
    connect(m_places, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) {
        const QString p = it->data(Qt::UserRole).toString();
        if (p.isEmpty()) return;
        if (p == kGvfsConnectUri) {
            showGvfsConnectDialog();
            return;
        }
        if (!isVirtualUri(p))
            QDir().mkpath(p);
        navigate(p);
    });
    connect(m_model, &QFileSystemModel::fileRenamed, this, [this](const QString &dir, const QString &oldName, const QString &newName) {
        UndoEntry u;
        u.kind = UndoEntry::Rename;
        u.pairs.append({QDir(dir).filePath(oldName), QDir(dir).filePath(newName)});
        m_undoStack.append(u);
        m_redoStack.clear();
    });
    connect(m_view, &QListView::doubleClicked, this, &Explorer::openItem);
    connect(m_view, &QListView::customContextMenuRequested, this, &Explorer::showContextMenu);
    connect(m_treeView, &QTreeView::doubleClicked, this, &Explorer::openItem);
    connect(m_treeView, &QTreeView::customContextMenuRequested, this, &Explorer::showContextMenu);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        updateStatus();
        updateDetailsPane();
    });
    connect(m_treeView->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        updateStatus();
        updateDetailsPane();
    });
    connect(m_model, &QFileSystemModel::directoryLoaded, this, &Explorer::updateStatus);

    setDarkTheme(false);
    addTab(startPath.isEmpty() ? QDir::homePath() : startPath);
}

Explorer::~Explorer()
{
    // Children are deleted after this body; focus moves then must not reach the lambda
    QObject::disconnect(m_focusConn);
}

void Explorer::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(
            "Explorer { background: #191919; }"
            "QWidget { color: #f3f3f3; }"
            "QWidget#tabStrip { background: #202020; border-bottom: 1px solid #2d2d2d; }"
            "QTabBar::tab { background: transparent; color: #b4b4b4; padding: 7px 14px; margin-top: 4px; margin-left: 4px; border-top-left-radius: 7px; border-top-right-radius: 7px; font-size: 12px; min-width: 110px; }"
            "QTabBar::tab:selected { background: #2c2c2c; color: #ffffff; font-weight: bold; }"
            "QTabBar::tab:hover:!selected { background: rgba(255,255,255,14); }"
            "QWidget#navBar, QWidget#cmdBar { background: #2c2c2c; border-bottom: 1px solid #383838; }"
            "QWidget#breadcrumbBar { background: #202020; border: 1px solid #3d3d3d; border-radius: 6px; }"
            "QLineEdit { background: #202020; border: 1px solid #3d3d3d; border-radius: 6px; padding: 5px 10px; font-size: 12px; color: #ffffff; }"
            "QLineEdit:focus { border: 1px solid #60cdff; }"
            "QPushButton { background: transparent; border: none; border-radius: 5px; font-size: 14px; padding: 4px 8px; color: #f3f3f3; }"
            "QPushButton:hover { background: rgba(255,255,255,16); }"
            "QPushButton:disabled { color: #666666; }"
            "QPushButton#cmdBtn { font-size: 12px; padding: 6px 10px; color: #f3f3f3; }"
            "QPushButton#crumbBtn { font-size: 12px; padding: 3px 7px; border-radius: 4px; color: #f3f3f3; }"
            "QPushButton#crumbBtn:hover { background: rgba(255,255,255,20); }"
            "QPushButton#homePill { background: #2d2d2d; color: #f3f3f3; border: 1px solid #404040; border-radius: 14px; padding: 5px 14px; font-size: 12px; }"
            "QPushButton#homePill[pillActive=\"true\"] { background: #60cdff; color: #000000; border: none; font-weight: bold; }"
            "QPushButton#actionBtn { background: #0067c0; color: #ffffff; border-radius: 6px; padding: 5px 12px; font-size: 12px; font-weight: bold; }"
            "QPushButton#dangerBtn { background: #c42b1c; color: #ffffff; border-radius: 6px; padding: 5px 12px; font-size: 12px; font-weight: bold; }"
            "QWidget#homePills, QWidget#filterChipsBar { background: #191919; border-bottom: 1px solid #2d2d2d; }"
            "QWidget#trashBar { background: #1e293b; border-bottom: 1px solid #334155; }"
            "QSplitter::handle { background: #2d2d2d; width: 1px; }"
            "QListWidget { background: #202020; border: none; outline: none; padding: 6px; }"
            "QListWidget::item { padding: 7px 10px; border-radius: 6px; font-size: 12px; color: #f3f3f3; }"
            "QListWidget::item:selected { background: #333333; font-weight: bold; }"
            "QListWidget::item:hover:!selected { background: rgba(255,255,255,12); }"
            "QListView, QTreeView, QScrollArea { background: #191919; border: none; outline: none; color: #f3f3f3; }"
            "QListView::item:selected, QTreeView::item:selected { background: #2d4a66; color: #ffffff; border-radius: 5px; }"
            "QListView::item:hover:!selected, QTreeView::item:hover:!selected { background: rgba(255,255,255,12); border-radius: 5px; }"
            "QHeaderView::section { background: #202020; color: #cccccc; border: none; border-bottom: 1px solid #333333; padding: 6px 8px; font-size: 12px; }"
            "QWidget#detailsPane { background: #202020; border-left: 1px solid #333333; }"
            "QLabel#detTitle { font-size: 13px; font-weight: bold; color: #ffffff; }"
            "QLabel#detMeta { font-size: 11px; color: #b4b4b4; }"
            "QLabel#statusBar { color: #b4b4b4; padding: 5px 14px; font-size: 11px; background: #202020; border-top: 1px solid #333333; }");
    } else {
        setStyleSheet(
            "Explorer { background: #ffffff; }"
            "QWidget { color: #1a1a1a; }"
            "QWidget#tabStrip { background: #e8edf2; border-bottom: 1px solid #d4d8de; }"
            "QTabBar::tab { background: transparent; color: #3f3f46; padding: 7px 14px; margin-top: 4px; margin-left: 4px; border-top-left-radius: 7px; border-top-right-radius: 7px; font-size: 12px; min-width: 110px; }"
            "QTabBar::tab:selected { background: #f8f9fb; color: #1a1a1a; font-weight: bold; }"
            "QTabBar::tab:hover:!selected { background: rgba(255,255,255,120); }"
            "QWidget#navBar, QWidget#cmdBar { background: #f8f9fb; border-bottom: 1px solid #e5e7eb; }"
            "QWidget#breadcrumbBar { background: #ffffff; border: 1px solid #d4d4d8; border-radius: 6px; }"
            "QLineEdit { background: #ffffff; border: 1px solid #d4d4d8; border-radius: 6px; padding: 5px 10px; font-size: 12px; color: #1a1a1a; }"
            "QLineEdit:focus { border: 1px solid #0067c0; }"
            "QPushButton { background: transparent; border: none; border-radius: 5px; font-size: 14px; padding: 4px 8px; color: #1a1a1a; }"
            "QPushButton:hover { background: rgba(0,0,0,10); }"
            "QPushButton:disabled { color: #a1a1aa; }"
            "QPushButton#cmdBtn { font-size: 12px; padding: 6px 10px; color: #1a1a1a; }"
            "QPushButton#cmdBtn:hover { background: rgba(0,0,0,10); }"
            "QPushButton#crumbBtn { font-size: 12px; padding: 3px 7px; border-radius: 4px; color: #1a1a1a; }"
            "QPushButton#crumbBtn:hover { background: rgba(0,0,0,10); }"
            "QPushButton#homePill { background: #f3f3f6; color: #1a1a1a; border: 1px solid #e2e2e6; border-radius: 14px; padding: 5px 14px; font-size: 12px; }"
            "QPushButton#homePill:hover { background: #e8e8ee; }"
            "QPushButton#homePill[pillActive=\"true\"] { background: #0067c0; color: #ffffff; border: none; font-weight: bold; }"
            "QPushButton#actionBtn { background: #0067c0; color: #ffffff; border-radius: 6px; padding: 5px 12px; font-size: 12px; font-weight: bold; }"
            "QPushButton#dangerBtn { background: #c42b1c; color: #ffffff; border-radius: 6px; padding: 5px 12px; font-size: 12px; font-weight: bold; }"
            "QWidget#homePills, QWidget#filterChipsBar { background: #ffffff; border-bottom: 1px solid #f0f0f4; }"
            "QWidget#trashBar { background: #eff6ff; border-bottom: 1px solid #bfdbfe; }"
            "QSplitter::handle { background: #e5e7eb; width: 1px; }"
            "QListWidget { background: #f5f6f8; border: none; outline: none; padding: 6px; }"
            "QListWidget::item { padding: 7px 10px; border-radius: 6px; font-size: 12px; color: #1a1a1a; }"
            "QListWidget::item:selected { background: #e1e8f0; font-weight: bold; }"
            "QListWidget::item:hover:!selected { background: rgba(0,0,0,8); }"
            "QListView, QTreeView, QScrollArea { background: #ffffff; border: none; outline: none; color: #1a1a1a; }"
            "QListView { padding: 8px; }"
            "QListView::item:selected, QTreeView::item:selected { background: #e5f1fb; color: #1a1a1a; border-radius: 6px; }"
            "QListView::item:hover:!selected, QTreeView::item:hover:!selected { background: rgba(0,0,0,7); border-radius: 6px; }"
            "QHeaderView::section { background: #f8f9fb; color: #52525b; border: none; border-bottom: 1px solid #e5e7eb; padding: 6px 8px; font-size: 12px; }"
            "QWidget#detailsPane { background: #f8f9fb; border-left: 1px solid #e5e7eb; }"
            "QLabel#detTitle { font-size: 13px; font-weight: bold; color: #1a1a1a; }"
            "QLabel#detMeta { font-size: 11px; color: #52525b; }"
            "QLabel#statusBar { color: #52525b; padding: 5px 14px; font-size: 11px; background: #f5f6f8; border-top: 1px solid #e5e7eb; }");
    }
    if (m_currentPath == kThisPcUri)
        rebuildThisPcPage();
    else if (m_currentPath == kGalleryUri)
        rebuildGalleryPage();
    else if (m_currentPath == kNetworkUri)
        rebuildNetworkPage();
    FluentFont::retint(this, dark);
}

bool Explorer::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop) {
        const bool fileViewport = watched == m_view->viewport() || watched == m_treeView->viewport()
            || (m_splitView && watched == m_splitView->viewport()) || watched == m_places->viewport();
        if (fileViewport)
            return handleFileDropEvent(watched, event);
    }
    if (event->type() == QEvent::MouseButtonRelease) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::MiddleButton) {
            QAbstractItemView *view = nullptr;
            if (watched == m_view->viewport()) view = m_view;
            else if (watched == m_treeView->viewport()) view = m_treeView;
            if (view) {
                const QModelIndex idx = view->indexAt(me->pos());
                if (idx.isValid() && m_model->isDir(idx)) {
                    addTab(m_model->filePath(idx));
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void Explorer::keyPressEvent(QKeyEvent *event)
{
    if (event->modifiers() == Qt::AltModifier && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        showProperties();
        return;
    }
    if ((event->modifiers() == Qt::AltModifier ||
         event->modifiers() == (Qt::AltModifier | Qt::ShiftModifier)) && event->key() == Qt::Key_P) {
        toggleDetailsPane();
        return;
    }
    if (event->key() == Qt::Key_F3) {
        toggleSplitView();
        return;
    }
    if (event->key() == Qt::Key_Delete) {
        deleteSelected();
        return;
    }
    if (event->key() == Qt::Key_F5) {
        refreshView();
        return;
    }
    if (event->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier)) {
        if (event->key() == Qt::Key_T) { reopenClosedTab(); return; }
        if (event->key() == Qt::Key_Z) { redoLastAction(); return; }
        if (event->key() == Qt::Key_C) { shareSelected(); return; } // Als pad kopiëren
        if (event->key() == Qt::Key_N) { newFolder(); return; }
    }
    if (event->modifiers() == Qt::ControlModifier) {
        if (event->key() == Qt::Key_T) { addTab(currentDirPath()); return; }
        if (event->key() == Qt::Key_D) { duplicateTab(); return; }
        if (event->key() == Qt::Key_W) { closeTab(m_tabs->currentIndex()); return; }
        if (event->key() == Qt::Key_Z) { undoLastAction(); return; }
        if (event->key() == Qt::Key_Y) { redoLastAction(); return; }
        if (event->key() == Qt::Key_C) { copySelected(false); return; }
        if (event->key() == Qt::Key_X) { copySelected(true); return; }
        if (event->key() == Qt::Key_V) { pasteClipboard(); return; }
        if (event->key() == Qt::Key_L) {
            m_pathStack->setCurrentIndex(1);
            m_pathEdit->selectAll();
            m_pathEdit->setFocus();
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

QAbstractItemView *Explorer::activeView() const
{
    if (m_viewStack->currentIndex() >= 2)
        return nullptr;
    return (m_viewStack->currentIndex() == 1) ? static_cast<QAbstractItemView *>(m_treeView)
                                              : static_cast<QAbstractItemView *>(m_view);
}

void Explorer::setSplitPaneActive(bool split)
{
    if (m_splitPaneFocused == split) return;
    m_splitPaneFocused = split;
    // The details pane and status bar describe the pane the user works in
    updateStatus();
    updateDetailsPane();
}

QString Explorer::activePanePath() const
{
    if (m_splitView && m_splitViewVisible && m_splitPaneFocused && m_splitView->rootIndex().isValid())
        return m_model->filePath(m_splitView->rootIndex());
    return m_currentPath;
}

QAbstractItemView *Explorer::focusedFileView() const
{
    if (m_splitView && m_splitViewVisible && m_splitPaneFocused)
        return m_splitView;
    return activeView();
}

QModelIndexList Explorer::selectedFileIndexes() const
{
    QModelIndexList out;
    auto *v = focusedFileView();
    if (!v || !v->selectionModel())
        return out;
    for (const QModelIndex &i : v->selectionModel()->selectedIndexes()) {
        if (i.column() == 0)
            out << i;
    }
    return out;
}

QString Explorer::currentDirPath() const
{
    return isVirtualUri(m_currentPath) ? QDir::homePath() : m_currentPath;
}

void Explorer::rebuildPlaces()
{
    m_places->clear();
    auto addPlace = [&](const QString &name, const QIcon &ic, const QString &path) {
        auto *it = new QListWidgetItem(ic, name, m_places);
        it->setData(Qt::UserRole, path);
    };
    addPlace("Thuis", WinIcons::folder(18), QDir::homePath());
    addPlace("Galerij", WinIcons::fluentGlyph("palette", 18, m_dark ? QColor("#60cdff") : QColor("#0067c0")), kGalleryUri);
    addPlace("Bureaublad", WinIcons::folder(18), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    addPlace("Documenten", WinIcons::folder(18), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    addPlace("Downloads", WinIcons::folder(18), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    addPlace("Muziek", WinIcons::folder(18), QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
    addPlace("Video's", WinIcons::folder(18), QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));

    // User-pinned Quick Access favorites
    const QStringList pinned = QSettings("Arento", "ArentoOS").value("explorer/pinnedFolders").toStringList();
    for (const QString &pf : pinned) {
        if (QDir(pf).exists())
            addPlace("\u2605 " + QFileInfo(pf).fileName(), WinIcons::folder(16), pf);
    }

    // Cloud sync folders if present
    for (const QString &cname : QStringList{"Nextcloud", "OneDrive", "Google Drive", "Dropbox"}) {
        const QString cp = QDir::home().filePath(cname);
        if (QDir(cp).exists())
            addPlace(cname, WinIcons::network(16, QColor("#0067c0")), cp);
    }

    addPlace("Deze pc", WinIcons::thisPc(18), kThisPcUri);
    addPlace("Lokale schijf (/)", WinIcons::thisPc(18), QDir::rootPath());

    // Automatically list mounted external / USB drives
    for (const QStorageInfo &st : QStorageInfo::mountedVolumes()) {
        if (!st.isValid() || !st.isReady())
            continue;
        const QString root = st.rootPath();
        if (root.startsWith("/media/") || root.startsWith("/mnt/") || root.startsWith("/run/media/")) {
            const QString label = st.displayName().isEmpty() ? QFileInfo(root).fileName() : st.displayName();
            addPlace("  " + label, WinIcons::thisPc(16), root);
        }
    }

    addPlace("Netwerk", WinIcons::network(18, m_dark ? QColor("#60cdff") : QColor("#0067c0")), kNetworkUri);

    // Live mounted GVFS/GIO shares (SMB, SFTP, FTP, MTP, gphoto2, WebDAV/Nextcloud, Google Drive)
    const QString gvfsDir = QString("/run/user/%1/gvfs").arg(static_cast<int>(getuid()));
    for (const QFileInfo &fi : QDir(gvfsDir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        addPlace("  \U0001F517 " + fi.fileName(), WinIcons::network(16, QColor("#0067c0")), fi.absoluteFilePath());
    }
    addPlace("+ Netwerk / Cloud (GVFS)...", WinIcons::network(16, m_dark ? QColor("#60cdff") : QColor("#0067c0")), kGvfsConnectUri);

    // File Tags & Color Labels directly in sidebar
    for (const QString &lbl : ExplorerExtras::FileTagStore::presetColorLabels()) {
        addPlace("Tag: " + lbl, colorDotIcon(tagColorForName(lbl)), kTagUriPrefix + lbl);
    }

    addPlace("Prullenbak", WinIcons::trash(18), trashFilesDir());
}

void Explorer::rebuildBreadcrumbs(const QString &path)
{
    while (QLayoutItem *item = m_breadcrumbLayout->takeAt(0)) {
        if (item->widget())
            item->widget()->deleteLater();
        delete item;
    }

    auto addSeg = [&](const QString &label, const QString &target) {
        auto *b = new QPushButton(label, m_breadcrumbBar);
        b->setObjectName("crumbBtn");
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QPushButton::clicked, this, [this, target] { navigate(target); });
        m_breadcrumbLayout->addWidget(b);
    };
    auto addSep = [&] {
        auto *sep = new QLabel("\u203A", m_breadcrumbBar);
        sep->setStyleSheet("color: #888; font-size: 13px; padding: 0 2px;");
        m_breadcrumbLayout->addWidget(sep);
    };

    if (path == kThisPcUri) {
        addSeg("Deze pc", kThisPcUri);
    } else if (path == kGalleryUri) {
        addSeg("Galerij", kGalleryUri);
    } else if (path == kNetworkUri) {
        addSeg("Netwerk", kNetworkUri);
    } else if (path.startsWith(kTagUriPrefix)) {
        addSeg("Tag: " + path.mid(kTagUriPrefix.size()), path);
    } else {
        addSeg("Deze pc", kThisPcUri);
        const QString homeCanon = QFileInfo(QDir::homePath()).canonicalFilePath();
        if (path == homeCanon) {
            addSep();
            addSeg("Thuis", homeCanon);
        } else {
            const QStringList parts = path.split('/', Qt::SkipEmptyParts);
            QString acc;
            for (const QString &part : parts) {
                acc += '/' + part;
                addSep();
                addSeg(part, acc);
            }
            if (parts.isEmpty()) {
                addSep();
                addSeg("Lokale schijf (/)", "/");
            }
        }
    }

    // Clicking empty area in breadcrumb bar switches to editable QLineEdit
    auto *editTrigger = new QPushButton(m_breadcrumbBar);
    editTrigger->setFlat(true);
    editTrigger->setFocusPolicy(Qt::NoFocus);
    editTrigger->setStyleSheet("background: transparent; border: none;");
    editTrigger->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    connect(editTrigger, &QPushButton::clicked, this, [this] {
        m_pathEdit->setText(m_currentPath == kThisPcUri ? QDir::rootPath() : m_currentPath);
        m_pathStack->setCurrentIndex(1);
        m_pathEdit->selectAll();
        m_pathEdit->setFocus();
    });
    m_breadcrumbLayout->addWidget(editTrigger, 1);
}

void Explorer::rebuildThisPcPage()
{
    auto *container = new QWidget(m_thisPcPage);
    const QString bg = m_dark ? "#191919" : "#ffffff";
    const QString cardBg = m_dark ? "#252525" : "#f8f9fb";
    const QString cardHover = m_dark ? "#303030" : "#eef4fa";
    const QString border = m_dark ? "#383838" : "#e5e7eb";
    const QString subCol = m_dark ? "#a1a1aa" : "#52525b";
    container->setStyleSheet(QString("QWidget#thisPcContainer { background: %1; }").arg(bg));
    container->setObjectName("thisPcContainer");

    auto *vl = new QVBoxLayout(container);
    vl->setContentsMargins(24, 18, 24, 24);
    vl->setSpacing(16);

    // Folders section
    auto *hdr1 = new QLabel("Mappen", container);
    hdr1->setStyleSheet("font-size: 13px; font-weight: bold;");
    vl->addWidget(hdr1);

    auto *fGrid = new QGridLayout();
    fGrid->setSpacing(10);
    struct FolderEntry { QString name; QString path; };
    const QList<FolderEntry> folders = {
        {"Bureaublad", QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)},
        {"Documenten", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)},
        {"Downloads", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)},
        {"Afbeeldingen", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)},
        {"Muziek", QStandardPaths::writableLocation(QStandardPaths::MusicLocation)},
        {"Video's", QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)},
    };
    for (int i = 0; i < folders.size(); ++i) {
        const auto &fe = folders[i];
        auto *btn = new QPushButton(WinIcons::folder(32), "  " + fe.name, container);
        btn->setIconSize(QSize(32, 32));
        btn->setFixedHeight(54);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setStyleSheet(QString(
            "QPushButton { background: %1; border: 1px solid %2; border-radius: 8px; text-align: left; padding: 8px 14px; font-size: 13px; }"
            "QPushButton:hover { background: %3; }").arg(cardBg, border, cardHover));
        connect(btn, &QPushButton::clicked, this, [this, p = fe.path] {
            QDir().mkpath(p);
            navigate(p);
        });
        fGrid->addWidget(btn, i / 3, i % 3);
    }
    vl->addLayout(fGrid);

    // Drives section with real Windows 11 storage bars + Disk Space Treemap Analyzer button
    auto *hdr2Row = new QHBoxLayout();
    auto *hdr2 = new QLabel("Apparaten en stations", container);
    hdr2->setStyleSheet("font-size: 13px; font-weight: bold; margin-top: 8px;");
    auto *treemapBtn = new QPushButton("\U0001F4CA Grootste mappen (Schijfruimte-analyser)", container);
    treemapBtn->setObjectName("actionBtn");
    treemapBtn->setFocusPolicy(Qt::NoFocus);
    treemapBtn->setToolTip("Open de snelle treemap-analyser om de grootste mappen op schijf te vinden");
    connect(treemapBtn, &QPushButton::clicked, this, [this] { openDiskTreemap(QDir::homePath()); });
    hdr2Row->addWidget(hdr2);
    hdr2Row->addStretch();
    hdr2Row->addWidget(treemapBtn);
    vl->addLayout(hdr2Row);

    auto *dGrid = new QGridLayout();
    dGrid->setSpacing(12);
    int dIdx = 0;
    QStringList seenRoots;
    for (const QStorageInfo &st : QStorageInfo::mountedVolumes()) {
        if (!st.isValid() || !st.isReady() || st.bytesTotal() <= 0)
            continue;
        const QString root = st.rootPath();
        if (root.startsWith("/snap") || root.startsWith("/boot") || root.startsWith("/run/user") || seenRoots.contains(root))
            continue;
        seenRoots << root;

        auto *card = new QPushButton(container);
        card->setFocusPolicy(Qt::NoFocus);
        card->setFixedHeight(86);
        card->setStyleSheet(QString(
            "QPushButton { background: %1; border: 1px solid %2; border-radius: 8px; }"
            "QPushButton:hover { background: %3; }").arg(cardBg, border, cardHover));

        auto *hl = new QHBoxLayout(card);
        hl->setContentsMargins(14, 10, 14, 10);
        hl->setSpacing(12);

        auto *icLbl = new QLabel(card);
        icLbl->setPixmap(WinIcons::thisPc(40).pixmap(40, 40));
        icLbl->setAttribute(Qt::WA_TransparentForMouseEvents);

        auto *infoCol = new QVBoxLayout();
        infoCol->setSpacing(4);
        const QString title = (root == "/") ? "Lokale schijf (/)"
                                            : (st.displayName().isEmpty() ? root : QString("%1 (%2)").arg(st.displayName(), root));
        auto *titleLbl = new QLabel(title, card);
        titleLbl->setStyleSheet("font-size: 13px; font-weight: bold;");
        titleLbl->setAttribute(Qt::WA_TransparentForMouseEvents);

        const double totalGb = st.bytesTotal() / (1024.0 * 1024.0 * 1024.0);
        const double freeGb = st.bytesAvailable() / (1024.0 * 1024.0 * 1024.0);
        const int pct = qBound(0, int(((totalGb - freeGb) / qMax(0.01, totalGb)) * 100.0), 100);

        auto *bar = new QProgressBar(card);
        bar->setRange(0, 100);
        bar->setValue(pct);
        bar->setTextVisible(false);
        bar->setFixedHeight(10);
        bar->setAttribute(Qt::WA_TransparentForMouseEvents);
        const QString chunkCol = (pct >= 90) ? "#c42b1c" : "#0067c0";
        bar->setStyleSheet(QString(
            "QProgressBar { background: %1; border-radius: 4px; border: none; }"
            "QProgressBar::chunk { background: %2; border-radius: 4px; }")
            .arg(m_dark ? "#3a3a3a" : "#e2e4e9", chunkCol));

        auto *subLbl = new QLabel(QString("%1 GB beschikbaar van %2 GB")
                                      .arg(freeGb, 0, 'f', 1).arg(totalGb, 0, 'f', 1), card);
        subLbl->setStyleSheet(QString("font-size: 11px; color: %1;").arg(subCol));
        subLbl->setAttribute(Qt::WA_TransparentForMouseEvents);

        infoCol->addWidget(titleLbl);
        infoCol->addWidget(bar);
        infoCol->addWidget(subLbl);

        hl->addWidget(icLbl);
        hl->addLayout(infoCol, 1);

        connect(card, &QPushButton::clicked, this, [this, root] { navigate(root); });
        dGrid->addWidget(card, dIdx / 2, dIdx % 2);
        ++dIdx;
    }
    vl->addLayout(dGrid);
    vl->addStretch();
    m_thisPcPage->setWidget(container);
}

void Explorer::applyNameFilters()
{
    if (m_groupByMode != GroupByMode::None && !isVirtualUri(m_currentPath)) {
        rebuildGroupedView();
        return;
    }

    if ((m_searchMinMb > 0 || m_searchMaxDays > 0) && !isVirtualUri(m_currentPath) && QDir(m_currentPath).exists()) {
        const qint64 minBytes = static_cast<qint64>(m_searchMinMb) * 1024LL * 1024LL;
        const QDateTime cutoff = (m_searchMaxDays > 0) ? QDateTime::currentDateTime().addDays(-m_searchMaxDays) : QDateTime();
        QStringList matched;
        const auto flags = m_searchSubfolders ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags;
        QDirIterator it(m_currentPath, QDir::Files | QDir::NoDotAndDotDot, flags);
        int scanned = 0;
        while (it.hasNext() && scanned < 600) {
            it.next();
            ++scanned;
            const QFileInfo fi = it.fileInfo();
            if (minBytes > 0 && fi.size() < minBytes) continue;
            if (cutoff.isValid() && fi.lastModified() < cutoff) continue;
            if (!m_searchQuery.isEmpty() && !fi.fileName().contains(m_searchQuery, Qt::CaseInsensitive)) continue;
            if (!m_typeFilters.isEmpty()) {
                bool typeOk = false;
                for (const QString &pat : m_typeFilters) {
                    const QString ext = pat.startsWith("*.") ? pat.mid(2) : pat;
                    if (fi.suffix().compare(ext, Qt::CaseInsensitive) == 0) { typeOk = true; break; }
                }
                if (!typeOk) continue;
            }
            matched << fi.fileName();
        }
        m_model->setNameFilters(matched.isEmpty() ? QStringList{"__no_match__"} : matched);
        m_status->setText(QString("Filter actief: %1 item(s) gevonden").arg(matched.size()));
        return;
    }

    QStringList combined;
    if (m_typeFilters.isEmpty()) {
        if (!m_searchQuery.isEmpty())
            combined << QString("*%1*").arg(m_searchQuery);
    } else if (m_searchQuery.isEmpty()) {
        combined = m_typeFilters;
    } else {
        for (const QString &extPat : m_typeFilters) {
            const QString suffix = extPat.startsWith('*') ? extPat.mid(1) : extPat;
            combined << QString("*%1*%2").arg(m_searchQuery, suffix);
        }
    }
    m_model->setNameFilters(combined);
}

void Explorer::addTab(const QString &path)
{
    TabState st;
    m_tabStates << st;
    const int idx = m_tabs->addTab(WinIcons::folder(16), "Thuis");
    auto *closeBtn = new QPushButton("\u2715", m_tabs);
    closeBtn->setFixedSize(18, 18);
    closeBtn->setFocusPolicy(Qt::NoFocus);
    closeBtn->setStyleSheet("QPushButton { color: #71717a; background: transparent; border: none; border-radius: 4px; font-size: 10px; padding: 0; }"
                            "QPushButton:hover { background: rgba(128,128,128,45); }");
    connect(closeBtn, &QPushButton::clicked, this, [this, closeBtn] {
        for (int i = 0; i < m_tabs->count(); ++i) {
            if (m_tabs->tabButton(i, QTabBar::RightSide) == closeBtn) {
                closeTab(i);
                return;
            }
        }
    });
    m_tabs->setTabButton(idx, QTabBar::RightSide, closeBtn);
    m_tabs->setCurrentIndex(idx);
    navigate(path, true);
}

void Explorer::switchTab(int index)
{
    if (index < 0 || index >= m_tabStates.size())
        return;
    const auto &st = m_tabStates[index];
    if (st.pos >= 0 && st.pos < st.history.size())
        navigate(st.history[st.pos], false);
}

void Explorer::closeTab(int index)
{
    if (m_tabs->count() <= 1 || index < 0 || index >= m_tabStates.size())
        return;
    const auto &st = m_tabStates[index];
    if (st.pos >= 0 && st.pos < st.history.size())
        m_closedTabPaths.append(st.history[st.pos]);
    m_tabStates.removeAt(index);
    m_tabs->removeTab(index);
}

void Explorer::duplicateTab(int index)
{
    const int idx = (index >= 0 && index < m_tabStates.size()) ? index : m_tabs->currentIndex();
    if (idx < 0 || idx >= m_tabStates.size()) {
        addTab(currentDirPath());
        return;
    }
    const auto &st = m_tabStates[idx];
    const QString path = (st.pos >= 0 && st.pos < st.history.size()) ? st.history[st.pos] : currentDirPath();
    addTab(path);
}

bool Explorer::reopenClosedTab()
{
    if (m_closedTabPaths.isEmpty())
        return false;
    addTab(m_closedTabPaths.takeLast());
    return true;
}

int Explorer::tabCount() const
{
    return m_tabs ? m_tabs->count() : 0;
}

void Explorer::toggleSplitView()
{
    m_splitViewVisible = !m_splitViewVisible;
    if (m_splitBtn) {
        m_splitBtn->blockSignals(true);
        m_splitBtn->setChecked(m_splitViewVisible);
        m_splitBtn->blockSignals(false);
    }
    if (m_splitView) {
        m_splitView->setVisible(m_splitViewVisible);
        if (m_splitViewVisible) {
            m_splitView->setRootIndex(m_model->index(currentDirPath()));
            if (m_paneSplitter)
                m_paneSplitter->setSizes({440, 440});
        }
    }
    m_status->setText(m_splitViewVisible ? "Split-view actief (F3 om te sluiten)" : "Enkelvoudige weergave");
}

void Explorer::setGroupByMode(GroupByMode mode)
{
    m_groupByMode = mode;
    if (mode == GroupByMode::None) {
        if (!isVirtualUri(m_currentPath))
            m_viewStack->setCurrentIndex(m_viewMode == 3 ? 1 : 0);
        m_status->setText("Groepering uitgeschakeld");
        return;
    }
    if (!isVirtualUri(m_currentPath)) {
        rebuildGroupedView();
        m_viewStack->setCurrentIndex(5);
    }
    m_status->setText("Gegroepeerd weergegeven (inklapbare groepskoppen)");
}

void Explorer::setItemCheckboxesEnabled(bool enabled)
{
    m_itemCheckboxes = enabled;
    if (m_checkboxBtn) {
        m_checkboxBtn->blockSignals(true);
        m_checkboxBtn->setChecked(enabled);
        m_checkboxBtn->blockSignals(false);
    }
    const auto selMode = enabled ? QAbstractItemView::MultiSelection : QAbstractItemView::ExtendedSelection;
    if (m_view) m_view->setSelectionMode(selMode);
    if (m_treeView) m_treeView->setSelectionMode(selMode);
    if (m_groupedTree) m_groupedTree->setSelectionMode(selMode);
    m_status->setText(enabled ? "Selectievakjes ingeschakeld (multi-selectie zonder Ctrl)" : "Standaardselectie");
}

void Explorer::setSearchSizeFilterMb(int minMb)
{
    m_searchMinMb = qMax(0, minMb);
    applyNameFilters();
}

void Explorer::setSearchModifiedDays(int maxDays)
{
    m_searchMaxDays = qMax(0, maxDays);
    applyNameFilters();
}

void Explorer::setSearchIncludeSubfolders(bool include)
{
    m_searchSubfolders = include;
    if (m_searchMinMb > 0 || m_searchMaxDays > 0 || !m_searchQuery.isEmpty())
        applyNameFilters();
}

int Explorer::groupedHeaderCount() const
{
    return m_groupedTree ? m_groupedTree->topLevelItemCount() : 0;
}

int Explorer::sidebarItemCount() const
{
    return m_places ? m_places->count() : 0;
}

void Explorer::saveColumnWidthsForFolder(const QString &folder)
{
    if (!m_treeView || folder.isEmpty()) return;
    QSettings cfg("Arento", "ArentoOS");
    QVariantMap all = cfg.value("explorer/folderColumnWidths").toMap();
    QVariantList widths;
    for (int c = 0; c < 4; ++c)
        widths << m_treeView->columnWidth(c);
    all.insert(folder, widths);
    cfg.setValue("explorer/folderColumnWidths", all);
}

void Explorer::restoreColumnWidthsForFolder(const QString &folder)
{
    if (!m_treeView || folder.isEmpty()) return;
    QSettings cfg("Arento", "ArentoOS");
    const QVariantMap all = cfg.value("explorer/folderColumnWidths").toMap();
    if (!all.contains(folder)) return;
    const QVariantList widths = all.value(folder).toList();
    m_restoringColumns = true;
    for (int c = 0; c < qMin(4, widths.size()); ++c) {
        const int w = widths.at(c).toInt();
        if (w >= 40) m_treeView->setColumnWidth(c, w);
    }
    m_restoringColumns = false;
}

void Explorer::setExtraColumnVisible(const QString &colKey, bool visible)
{
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue("explorer/extraCol/" + colKey, visible);
    static const QStringList extraKeys = {"rechten", "auteur", "afmetingen", "duur", "bitrate"};
    const int idx = extraKeys.indexOf(colKey);
    if (idx >= 0 && m_groupedTree)
        m_groupedTree->setColumnHidden(4 + idx, !visible);
}

bool Explorer::isExtraColumnVisible(const QString &colKey) const
{
    QSettings cfg("Arento", "ArentoOS");
    return cfg.value("explorer/extraCol/" + colKey, colKey == "rechten" || colKey == "auteur").toBool();
}

void Explorer::showDetailsColumnMenu(const QPoint &pos)
{
    QMenu m(this);
    const QStringList baseNames = {"Naam", "Grootte", "Type", "Gewijzigd"};
    for (int c = 1; c < baseNames.size(); ++c) {
        auto *a = m.addAction(baseNames[c]);
        a->setCheckable(true);
        a->setChecked(!m_treeView->isColumnHidden(c));
        connect(a, &QAction::triggered, this, [this, c](bool vis) {
            m_treeView->setColumnHidden(c, !vis);
            if (m_groupedTree) m_groupedTree->setColumnHidden(c, !vis);
        });
    }
    m.addSeparator();
    const QList<QPair<QString, QString>> extras = {
        {"rechten", "Rechten (POSIX)"},
        {"auteur", "Auteur / Eigenaar"},
        {"afmetingen", "Afmetingen"},
        {"duur", "Duur"},
        {"bitrate", "Bitrate"}
    };
    for (const auto &ex : extras) {
        auto *a = m.addAction(ex.second);
        a->setCheckable(true);
        a->setChecked(isExtraColumnVisible(ex.first));
        connect(a, &QAction::triggered, this, [this, key = ex.first](bool vis) {
            setExtraColumnVisible(key, vis);
        });
    }
    m.exec(m_treeView->header()->mapToGlobal(pos));
}

QDir::SortFlags Explorer::dirSortFlags(int column, Qt::SortOrder order)
{
    QDir::SortFlags f = QDir::DirsFirst | QDir::IgnoreCase;
    switch (column) {
    case 1: f |= QDir::Size; break; // QDir: largest first
    case 2: f |= QDir::Type; break;
    case 3: f |= QDir::Time; break; // QDir: newest first
    default: f |= QDir::Name; break;
    }
    // Name/Type are naturally ascending, Size/Time naturally descending
    const bool naturallyDescending = (column == 1 || column == 3);
    if ((order == Qt::DescendingOrder) != naturallyDescending)
        f |= QDir::Reversed;
    return f;
}

void Explorer::sortBy(int column, Qt::SortOrder order)
{
    m_model->sort(column, order);
    rememberSort(column, order);
}

void Explorer::rememberSort(int column, Qt::SortOrder order)
{
    m_sortColumn = column;
    m_sortOrder = order;
    // Page 5 also shows tag pages (tag://...); only a real folder is regrouped
    if (m_viewStack && m_viewStack->currentIndex() == 5 && m_groupByMode != GroupByMode::None
        && !isVirtualUri(m_currentPath))
        rebuildGroupedView();
}

QStringList Explorer::groupedItemNames() const
{
    QStringList out;
    if (!m_groupedTree) return out;
    for (int g = 0; g < m_groupedTree->topLevelItemCount(); ++g) {
        auto *hdr = m_groupedTree->topLevelItem(g);
        for (int c = 0; c < hdr->childCount(); ++c)
            out << hdr->child(c)->text(0);
    }
    return out;
}

void Explorer::rebuildGroupedView()
{
    if (!m_groupedTree) return;
    m_groupedTree->clear();
    static const QStringList extraKeys = {"rechten", "auteur", "afmetingen", "duur", "bitrate"};
    for (int i = 0; i < extraKeys.size(); ++i)
        m_groupedTree->setColumnHidden(4 + i, !isExtraColumnVisible(extraKeys[i]));

    const QDir dir(currentDirPath());
    const QFileInfoList entries = dir.entryInfoList(
        QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot, dirSortFlags(m_sortColumn, m_sortOrder));
    const QFileInfoList groupOrderEntries = dir.entryInfoList(
        QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot, QDir::Name | QDir::DirsFirst);

    const qint64 minBytes = static_cast<qint64>(m_searchMinMb) * 1024LL * 1024LL;
    const QDateTime cutoff = (m_searchMaxDays > 0) ? QDateTime::currentDateTime().addDays(-m_searchMaxDays) : QDateTime();
    const QDate today = QDate::currentDate();

    auto groupKeyOf = [&](const QFileInfo &fi) {
        QString groupKey;
        if (m_groupByMode == GroupByMode::Name) {
            const QChar ch = fi.fileName().isEmpty() ? QChar('#') : fi.fileName().at(0).toUpper();
            if (ch >= 'A' && ch <= 'G') groupKey = "A \u2013 G";
            else if (ch >= 'H' && ch <= 'P') groupKey = "H \u2013 P";
            else if (ch >= 'Q' && ch <= 'Z') groupKey = "Q \u2013 Z";
            else groupKey = "0 \u2013 9 / Overig";
        } else if (m_groupByMode == GroupByMode::Date) {
            const QDate d = fi.lastModified().date();
            if (d == today) groupKey = "Vandaag";
            else if (d.daysTo(today) <= 7) groupKey = "Deze week";
            else if (d.daysTo(today) <= 31) groupKey = "Deze maand";
            else groupKey = "Eerder";
        } else if (m_groupByMode == GroupByMode::Type) {
            groupKey = fi.isDir() ? "Bestandsmappen" : (fi.suffix().isEmpty() ? "Bestand" : fi.suffix().toUpper());
        } else { // Size
            if (fi.isDir()) groupKey = "Mappen";
            else if (fi.size() < 1024 * 1024) groupKey = "Klein (< 1 MB)";
            else if (fi.size() < 100LL * 1024 * 1024) groupKey = "Middel (1 \u2013 100 MB)";
            else groupKey = "Groot (> 100 MB)";
        }
        return groupKey;
    };
    auto passes = [&](const QFileInfo &fi) {
        if (minBytes > 0 && !fi.isDir() && fi.size() < minBytes) return false;
        if (cutoff.isValid() && fi.lastModified() < cutoff) return false;
        if (!m_searchQuery.isEmpty() && !fi.fileName().contains(m_searchQuery, Qt::CaseInsensitive)) return false;
        return true;
    };

    QMap<QString, QFileInfoList> buckets;
    QStringList order;
    for (const QFileInfo &fi : groupOrderEntries) {
        if (!passes(fi)) continue;
        const QString gk = groupKeyOf(fi);
        if (!order.contains(gk)) order << gk;
    }
    for (const QFileInfo &fi : entries) {
        if (passes(fi))
            buckets[groupKeyOf(fi)] << fi;
    }

    for (const QString &gk : order) {
        const auto &list = buckets[gk];
        auto *hdr = new QTreeWidgetItem(m_groupedTree);
        hdr->setText(0, QString("%1 (%2)").arg(gk).arg(list.size()));
        QFont bf = hdr->font(0);
        bf.setBold(true);
        hdr->setFont(0, bf);
        hdr->setFirstColumnSpanned(true);
        for (const QFileInfo &fi : list) {
            auto *child = new QTreeWidgetItem(hdr);
            child->setIcon(0, fi.isDir() ? WinIcons::folder(16) : WinIcons::fileDoc(16));
            child->setText(0, fi.fileName());
            child->setText(1, fi.isDir() ? "" : formatSize(fi.size()));
            child->setText(2, fi.isDir() ? "Bestandsmap" : (fi.suffix().isEmpty() ? "Bestand" : fi.suffix().toUpper()));
            child->setText(3, fi.lastModified().toString("dd-MM-yyyy HH:mm"));
            child->setText(4, QString("%1").arg(static_cast<int>(fi.permissions()), 0, 16));
            child->setText(5, fi.owner());
            child->setData(0, Qt::UserRole, fi.absoluteFilePath());
        }
        hdr->setExpanded(true);
    }
}

void Explorer::rebuildTagView(const QString &tag)
{
    if (!m_groupedTree) return;
    m_groupedTree->clear();
    const QStringList files = ExplorerExtras::FileTagStore::filesWithTag(tag);
    auto *hdr = new QTreeWidgetItem(m_groupedTree);
    hdr->setText(0, QString("Tag: %1 (%2 item(s))").arg(tag).arg(files.size()));
    QFont bf = hdr->font(0);
    bf.setBold(true);
    hdr->setFont(0, bf);
    hdr->setFirstColumnSpanned(true);
    for (const QString &fp : files) {
        const QFileInfo fi(fp);
        auto *child = new QTreeWidgetItem(hdr);
        child->setIcon(0, fi.isDir() ? WinIcons::folder(16) : WinIcons::fileDoc(16));
        child->setText(0, fi.fileName().isEmpty() ? fp : fi.fileName());
        child->setText(1, fi.exists() && !fi.isDir() ? formatSize(fi.size()) : "");
        child->setText(2, fi.absolutePath());
        child->setText(3, fi.exists() ? fi.lastModified().toString("dd-MM-yyyy HH:mm") : "");
        child->setData(0, Qt::UserRole, fp);
    }
    hdr->setExpanded(true);
}

void Explorer::showGvfsConnectDialog()
{
    QDialog dlg(this);
    dlg.setWindowTitle("Netwerk / Cloud verbinden (GVFS + Sleutelhanger)");
    dlg.setFixedWidth(460);
    auto *vl = new QVBoxLayout(&dlg);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    auto *form = new QFormLayout();
    auto *schemeBox = new QComboBox(&dlg);
    for (const QString &s : ExplorerExtras::supportedGvfsSchemes())
        schemeBox->addItem(s);
    auto *hostEdit = new QLineEdit(&dlg);
    hostEdit->setPlaceholderText("192.168.1.10/gedeeld  of  nextcloud.domein.nl/remote.php/dav/files/user");
    auto *userEdit = new QLineEdit(&dlg);
    userEdit->setPlaceholderText("Optioneel (gebruikersnaam)");
    auto *passEdit = new QLineEdit(&dlg);
    passEdit->setEchoMode(QLineEdit::Password);
    passEdit->setPlaceholderText("Wordt veilig opgeslagen in de sleutelhanger");
    form->addRow("Protocol:", schemeBox);
    form->addRow("Server / Pad:", hostEdit);
    form->addRow("Gebruikersnaam:", userEdit);
    form->addRow("Wachtwoord:", passEdit);
    vl->addLayout(form);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    vl->addWidget(bb);

    if (dlg.exec() != QDialog::Accepted) return;
    const QString host = hostEdit->text().trimmed();
    if (host.isEmpty()) return;
    const QString uri = host.contains("://") ? host : (schemeBox->currentText() + host);
    const bool ok = ExplorerExtras::mountGvfsUri(uri, userEdit->text().trimmed(), passEdit->text());
    m_status->setText(ok ? ("GVFS-verbinding gestart: " + uri) : ("Ongeldige GVFS-URI: " + uri));
    rebuildPlaces();
}

void Explorer::showCustomizeContextMenuDialog()
{
    QDialog dlg(this);
    dlg.setWindowTitle("Contextmenu aanpassen (24H2)");
    dlg.setFixedWidth(380);
    auto *vl = new QVBoxLayout(&dlg);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(8);
    vl->addWidget(new QLabel("<b>Schakel contextmenu-extensies in of uit:</b>", &dlg));

    QList<QPair<QString, QCheckBox *>> boxes;
    for (const auto &ext : ExplorerExtras::availableContextExtensions()) {
        auto *cb = new QCheckBox(ext.second, &dlg);
        cb->setChecked(ExplorerExtras::isContextExtensionEnabled(ext.first));
        vl->addWidget(cb);
        boxes.append({ext.first, cb});
    }
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    vl->addWidget(bb);

    if (dlg.exec() != QDialog::Accepted) return;
    for (const auto &b : boxes)
        ExplorerExtras::setContextExtensionEnabled(b.first, b.second->isChecked());
    m_status->setText("Contextmenu-extensies bijgewerkt");
}

void Explorer::openDiskTreemap(const QString &dirPath)
{
    const QString target = dirPath.isEmpty() ? QDir::homePath() : dirPath;
    DiskTreemapDialog dlg(target, m_dark, this);
    dlg.exec();
}

void Explorer::navigate(const QString &path, bool addToHistory)
{
    const int ti = m_tabs->currentIndex();
    if (ti < 0 || ti >= m_tabStates.size())
        return;
    auto &st = m_tabStates[ti];

    QString p;
    if (isVirtualUri(path)) {
        p = path;
    } else {
        const QFileInfo fi(path);
        if (!fi.exists() || !fi.isDir()) {
            m_pathEdit->setText(st.pos >= 0 ? st.history.at(st.pos) : QDir::homePath());
            return;
        }
        p = fi.canonicalFilePath();
    }

    if (addToHistory) {
        while (st.history.size() > st.pos + 1)
            st.history.removeLast();
        st.history << p;
        st.pos = st.history.size() - 1;
    }

    m_currentPath = p;
    m_pathEdit->setText(p);
    rebuildBreadcrumbs(p);

    const QString homeCanon = QFileInfo(QDir::homePath()).canonicalFilePath();
    const QString trashCanon = QFileInfo(trashFilesDir()).canonicalFilePath();
    const bool isHome = (p == homeCanon);
    const bool isTrash = (!trashCanon.isEmpty() && p == trashCanon);

    if (m_homePills)
        m_homePills->setVisible(isHome);
    if (m_trashBar)
        m_trashBar->setVisible(isTrash);

    if (p == kThisPcUri) {
        rebuildThisPcPage();
        m_viewStack->setCurrentIndex(2);
    } else if (p == kGalleryUri) {
        rebuildGalleryPage();
        m_viewStack->setCurrentIndex(3);
    } else if (p == kNetworkUri) {
        rebuildNetworkPage();
        m_viewStack->setCurrentIndex(4);
    } else if (p.startsWith(kTagUriPrefix)) {
        rebuildTagView(p.mid(kTagUriPrefix.size()));
        m_viewStack->setCurrentIndex(5);
    } else {
        const QModelIndex rootIdx = m_model->index(p);
        m_view->setRootIndex(rootIdx);
        m_treeView->setRootIndex(rootIdx);
        restoreColumnWidthsForFolder(p);
        if (m_groupByMode != GroupByMode::None) {
            rebuildGroupedView();
            m_viewStack->setCurrentIndex(5);
        } else {
            m_viewStack->setCurrentIndex(m_viewMode == 3 ? 1 : 0);
        }
    }

    QString name;
    if (p == kThisPcUri) name = "Deze pc";
    else if (p == kGalleryUri) name = "Galerij";
    else if (p == kNetworkUri) name = "Netwerk";
    else if (p.startsWith(kTagUriPrefix)) name = "Tag: " + p.mid(kTagUriPrefix.size());
    else if (isHome) name = "Thuis";
    else if (isTrash) name = "Prullenbak";
    else name = QFileInfo(p).fileName().isEmpty() ? "Lokale schijf (/)" : QFileInfo(p).fileName();

    m_tabs->setTabText(ti, name);
    m_searchEdit->setPlaceholderText(QString("Zoeken in %1").arg(name));
    setWindowTitle(QString("%1 \u2014 Verkenner").arg(name));
    updateButtons();
    updateStatus();
    updateDetailsPane();
}

void Explorer::goBack()
{
    const int ti = m_tabs->currentIndex();
    if (ti >= 0 && m_tabStates[ti].pos > 0) {
        --m_tabStates[ti].pos;
        navigate(m_tabStates[ti].history.at(m_tabStates[ti].pos), false);
    }
}

void Explorer::goForward()
{
    const int ti = m_tabs->currentIndex();
    if (ti >= 0 && m_tabStates[ti].pos + 1 < m_tabStates[ti].history.size()) {
        ++m_tabStates[ti].pos;
        navigate(m_tabStates[ti].history.at(m_tabStates[ti].pos), false);
    }
}

void Explorer::goUp()
{
    if (m_currentPath == kThisPcUri)
        return;
    QDir d(m_currentPath);
    if (d.cdUp())
        navigate(d.absolutePath());
    else
        navigate(kThisPcUri);
}

void Explorer::refreshView()
{
    rebuildPlaces();
    navigate(m_currentPath, false);
}

void Explorer::updateButtons()
{
    const int ti = m_tabs->currentIndex();
    const bool valid = (ti >= 0 && ti < m_tabStates.size());
    m_back->setEnabled(valid && m_tabStates[ti].pos > 0);
    m_forward->setEnabled(valid && m_tabStates[ti].pos + 1 < m_tabStates[ti].history.size());
    m_up->setEnabled(m_currentPath != kThisPcUri);
}

void Explorer::setViewMode(int mode)
{
    m_viewMode = mode;
    if (mode == 3) {
        if (!isVirtualUri(m_currentPath))
            m_viewStack->setCurrentIndex(1);
        return;
    }
    if (!isVirtualUri(m_currentPath))
        m_viewStack->setCurrentIndex(0);
    if (mode == 0) {
        m_view->setViewMode(QListView::IconMode);
        m_view->setGridSize(QSize(150, 120));
        m_view->setIconSize(QSize(64, 64));
        m_view->setSpacing(4);
    } else if (mode == 1) {
        m_view->setViewMode(QListView::IconMode);
        m_view->setGridSize(QSize(128, 100));
        m_view->setIconSize(QSize(48, 48));
        m_view->setSpacing(2);
    } else if (mode == 4) {
        // Windows 11 Compact View
        m_view->setViewMode(QListView::ListMode);
        m_view->setGridSize(QSize(0, 24));
        m_view->setIconSize(QSize(16, 16));
        m_view->setSpacing(0);
    } else {
        m_view->setViewMode(QListView::ListMode);
        m_view->setGridSize(QSize());
        m_view->setIconSize(QSize(20, 20));
        m_view->setSpacing(2);
    }
}

void Explorer::toggleDetailsPane()
{
    m_detailsPane->setVisible(!m_detailsPane->isVisible());
    updateDetailsPane();
}

void Explorer::updateDetailsPane()
{
    if (!m_detailsPane->isVisible())
        return;
    m_detTextPreview->hide();
    const auto sel = selectedFileIndexes();
    if (sel.isEmpty()) {
        const QString panePath = activePanePath();
        m_detIcon->setPixmap(WinIcons::folder(64).pixmap(64, 64));
        m_detTitle->setText(panePath == kThisPcUri ? "Deze pc"
                          : (panePath == kGalleryUri ? "Galerij"
                          : (panePath == kNetworkUri ? "Netwerk" : QFileInfo(panePath).fileName())));
        m_detMeta->setText(QString("Pad: %1").arg(panePath));
        m_detOpenBtn->setEnabled(false);
        return;
    }

    m_detOpenBtn->setEnabled(true);
    const QFileInfo fi(m_model->filePath(sel.first()));
    const QString ext = fi.suffix().toLower();
    m_detTitle->setText(fi.fileName());

    QString extraMeta;
    static const QStringList imgExts = {"png", "jpg", "jpeg", "webp", "bmp", "gif"};
    static const QStringList txtExts = {"txt", "md", "json", "xml", "yml", "yaml", "ini", "conf", "sh", "py", "cpp", "h", "c", "js", "ts", "css", "html", "log", "csv"};

    if (!fi.isDir() && imgExts.contains(ext)) {
        QImageReader r(fi.absoluteFilePath());
        r.setAutoTransform(true);
        const QSize origSz = r.size();
        const QImage img = r.read();
        if (!img.isNull()) {
            m_detIcon->setPixmap(QPixmap::fromImage(img).scaled(236, 176, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            if (origSz.isValid())
                extraMeta = QString("\nAfmetingen: %1 \u00D7 %2 px").arg(origSz.width()).arg(origSz.height());
        } else {
            m_detIcon->setPixmap(sharedIconProvider()->icon(fi).pixmap(64, 64));
        }
    } else if (!fi.isDir() && txtExts.contains(ext) && fi.size() < 2 * 1024 * 1024) {
        m_detIcon->setPixmap(sharedIconProvider()->icon(fi).pixmap(48, 48));
        QFile f(fi.absoluteFilePath());
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QByteArray raw = f.read(4096);
            m_detTextPreview->setPlainText(QString::fromUtf8(raw));
            m_detTextPreview->show();
            extraMeta = QString("\nRegels (voorbeeld): %1").arg(raw.count('\n') + 1);
        }
    } else if (!fi.isDir() && ext == "pdf" && !QStandardPaths::findExecutable("pdftoppm").isEmpty()) {
        const QString tmpBase = QDir::tempPath() + "/arento_pdf_prev";
        QProcess proc;
        proc.start("pdftoppm", {"-png", "-f", "1", "-l", "1", "-singlefile", "-scale-to", "236", fi.absoluteFilePath(), tmpBase});
        if (proc.waitForFinished(2500) && QFile::exists(tmpBase + ".png")) {
            QPixmap pm(tmpBase + ".png");
            m_detIcon->setPixmap(pm.scaled(236, 176, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            QFile::remove(tmpBase + ".png");
        } else {
            m_detIcon->setPixmap(sharedIconProvider()->icon(fi).pixmap(64, 64));
        }
    } else {
        m_detIcon->setPixmap(sharedIconProvider()->icon(fi).pixmap(64, 64));
        if (fi.isDir()) {
            const int cnt = QDir(fi.absoluteFilePath()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size();
            extraMeta = QString("\nInhoud: %1 item(s)").arg(cnt);
        }
    }

    const auto rich = ExplorerExtras::probeRichMetadata(fi.absoluteFilePath());
    if (!rich.exifSummary.isEmpty()) extraMeta += "\nEXIF: " + rich.exifSummary;
    if (!rich.audioSummary.isEmpty()) extraMeta += "\nAudio: " + rich.audioSummary;
    if (!rich.videoSummary.isEmpty()) extraMeta += "\nVideo: " + rich.videoSummary;
    if (!rich.shareStatus.isEmpty()) extraMeta += "\nDeelstatus: " + rich.shareStatus;
    const QStringList tags = ExplorerExtras::FileTagStore::tagsForFile(fi.absoluteFilePath());
    if (!tags.isEmpty()) extraMeta += "\nTags: " + tags.join(", ");

    const QString sz = fi.isDir() ? "Bestandsmap" : formatSize(fi.size());
    m_detMeta->setText(QString("Type: %1%2\nGewijzigd: %3\nPad: %4")
        .arg(sz, extraMeta, fi.lastModified().toString("dd-MM-yyyy HH:mm"), fi.absolutePath()));
}

void Explorer::updateStatus()
{
    const bool splitActive = m_splitView && m_splitViewVisible && m_splitPaneFocused;
    if (splitActive && m_splitView && m_splitView->rootIndex().isValid()) {
        // Split pane: always a real folder; count and selection both come from that pane
        updateStatusFor(m_model->rowCount(m_splitView->rootIndex()));
        return;
    }
    if (m_currentPath == kThisPcUri) {
        m_status->setText("Deze pc — Apparaten en stations");
        return;
    }
    if (m_currentPath == kGalleryUri) {
        m_status->setText("Galerij — Chronologisch foto-overzicht");
        return;
    }
    if (m_currentPath == kNetworkUri) {
        m_status->setText("Netwerk — SMB / SFTP-shares & Cloudopslag");
        return;
    }
    if (m_currentPath.startsWith(kTagUriPrefix)) {
        const QString tag = m_currentPath.mid(kTagUriPrefix.size());
        m_status->setText(QString("Tag '%1' — %2 item(s)")
            .arg(tag).arg(ExplorerExtras::FileTagStore::filesWithTag(tag).size()));
        return;
    }
    updateStatusFor(m_model->rowCount(m_view->rootIndex()));
}

void Explorer::updateStatusFor(int total)
{
    const auto sel = selectedFileIndexes();
    if (!sel.isEmpty()) {
        qint64 totalBytes = 0;
        for (const auto &idx : sel) {
            const QFileInfo fi(m_model->filePath(idx));
            if (fi.isFile()) totalBytes += fi.size();
        }
        m_status->setText(QString("%1 items   |   %2 geselecteerd (%3)")
            .arg(total).arg(sel.size()).arg(formatSize(totalBytes)));
    } else {
        m_status->setText(QString("%1 items").arg(total));
    }
}

void Explorer::openItem(const QModelIndex &index)
{
    const QString path = m_model->filePath(index);
    if (m_model->isDir(index)) {
        navigate(path);
        return;
    }
    const QString ext = QFileInfo(path).suffix().toLower();
    static const QStringList imgExts = {"png", "jpg", "jpeg", "webp", "bmp", "gif"};
    static const QStringList docExts = {"docx", "doc", "xlsx", "xls", "pptx", "ppt", "odt", "ods", "odp"};
    if (ext == "exe" || ext == "msi")
        Gaming::launchWindowsBinary(path, this);
    else if (imgExts.contains(ext) && QSettings("Arento", "ArentoOS").value("apps/photosOpensImages", true).toBool())
        emit openImageRequested(path);
    else if (docExts.contains(ext)) {
        QProcess chk;
        chk.start("flatpak", {"info", "org.onlyoffice.desktopeditors"});
        if (chk.waitForFinished(800) && chk.exitCode() == 0)
            QProcess::startDetached("flatpak", {"run", "org.onlyoffice.desktopeditors", path});
        else
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    } else
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void Explorer::showContextMenu(const QPoint &pos)
{
    auto *v = activeView();
    if (!v) return;
    popupContextMenu(QPersistentModelIndex(v->indexAt(pos)), v->viewport()->mapToGlobal(pos));
}

void Explorer::popupContextMenu(const QPersistentModelIndex &idx, const QPoint &gpos)
{
    auto classic = [this, idx](QMenu *m) { fillClassicContextMenu(m, idx); };
    if (ContextMenu::classicRequested()) {
        ContextMenu::showClassic(this, gpos, classic);
        return;
    }
    QMenu *menu = ContextMenu::create(this);
    if (idx.isValid())
        buildItemContextMenu(menu, idx);
    else
        buildBackgroundContextMenu(menu);
    menu->addSeparator();
    ContextMenu::addShowMoreOptions(menu, classic);
    menu->exec(gpos);
}

void Explorer::buildItemContextMenu(QMenu *menu, const QPersistentModelIndex &idx)
{
    const QString path = m_model->filePath(idx);
    const QFileInfo fi(path);
    const QString lower = path.toLower();
    const QString trashCanon = QFileInfo(trashFilesDir()).canonicalFilePath();
    const bool inTrash = !trashCanon.isEmpty() && QFileInfo(m_currentPath).canonicalFilePath() == trashCanon;

    if (inTrash) {
        ContextMenu::addItem(menu, "undo", "Terugzetten", [this] { restoreFromTrash(); });
        ContextMenu::addItem(menu, "delete", "Verwijderen", [this] { deleteSelected(); }, "Delete");
        ContextMenu::addItem(menu, "properties", "Eigenschappen", [this] { showProperties(); }, "Alt+Enter");
        return;
    }

    ContextMenu::addItem(menu, "open", "Openen", [this, idx] { if (idx.isValid()) openItem(idx); }, "Enter");
    if (fi.isDir()) {
        ContextMenu::addItem(menu, "new_tab", "Openen in nieuw tabblad", [this, path] { addTab(path); });
        const QStringList pinned = QSettings("Arento", "ArentoOS").value("explorer/pinnedFolders").toStringList();
        ContextMenu::addItem(menu, "pin", pinned.contains(path) ? "Losmaken van Snelle toegang" : "Aan Snelle toegang vastmaken",
                             [this, path] { togglePinFolder(path); });
    } else {
        ContextMenu::addItem(menu, "apps", "Openen met...", [this, path] { showOpenWithDialog(path); });
    }
    menu->addSeparator();
    const bool isArchive = lower.endsWith(".zip") || lower.endsWith(".tar") || lower.endsWith(".tar.gz")
                           || lower.endsWith(".tar.xz") || lower.endsWith(".tgz") || lower.endsWith(".7z")
                           || lower.endsWith(".rar");
    if (isArchive)
        ContextMenu::addItem(menu, "zip", "Alles uitpakken...", [this, path] { extractArchive(path); });
    else if (lower.endsWith(".iso"))
        ContextMenu::addItem(menu, "storage", "Koppelen", [this, path] { mountIsoFile(path); });
    ContextMenu::addItem(menu, "zip", "Comprimeren naar ZIP-bestand", [this] { compressSelected(); });
    ContextMenu::addItem(menu, "link", "Als pad kopiëren", [this] { shareSelected(); }, "Ctrl+Shift+C");
    ContextMenu::addItem(menu, "properties", "Eigenschappen", [this] { showProperties(); }, "Alt+Enter");
    if (fi.isDir()) {
        menu->addSeparator();
        ContextMenu::addItem(menu, "terminal", "Openen in Terminal", [path] {
            if (!AppProcess::launch("terminal", {}, path))
                QProcess::startDetached("x-terminal-emulator", {"--working-directory=" + path});
        });
    }

    ContextMenu::addCommandBar(menu, {
        {"cut", "Knippen (Ctrl+X)", [this] { copySelected(true); }},
        {"copy", "Kopiëren (Ctrl+C)", [this] { copySelected(false); }},
        {"rename", "Naam wijzigen (F2)", [this] { renameSelected(); }},
        {"share", "Delen", [this, path] {
            SettingsPro::NearbyShareDialog dlg({path}, m_dark, this);
            dlg.exec();
        }},
        {"delete", "Verwijderen (Delete)", [this] { deleteSelected(); }},
    });
}

void Explorer::buildBackgroundContextMenu(QMenu *menu)
{
    QMenu *view = ContextMenu::addSubmenu(menu, "view", "Beeld");
    const QList<QPair<QString, int>> modes = {
        {"Grote pictogrammen", 0}, {"Normale pictogrammen", 1}, {"Lijst", 2}, {"Details", 3}, {"Compact", 4}};
    for (const auto &m : modes)
        ContextMenu::addChoice(view, m.first, m_viewMode == m.second, [this, mode = m.second] { setViewMode(mode); });

    QMenu *sort = ContextMenu::addSubmenu(menu, "sort", "Sorteren op");
    ContextMenu::addItem(sort, QString(), "Naam", [this] { sortBy(0, Qt::AscendingOrder); });
    ContextMenu::addItem(sort, QString(), "Gewijzigd op", [this] { sortBy(3, Qt::DescendingOrder); });
    ContextMenu::addItem(sort, QString(), "Type", [this] { sortBy(2, Qt::AscendingOrder); });
    ContextMenu::addItem(sort, QString(), "Grootte", [this] { sortBy(1, Qt::DescendingOrder); });

    QMenu *group = ContextMenu::addSubmenu(menu, "filter", "Groeperen op");
    const QList<QPair<QString, GroupByMode>> groups = {
        {"Naam", GroupByMode::Name}, {"Gewijzigd op", GroupByMode::Date},
        {"Type", GroupByMode::Type}, {"Grootte", GroupByMode::Size}, {"(Geen)", GroupByMode::None}};
    for (const auto &g : groups)
        ContextMenu::addChoice(group, g.first, m_groupByMode == g.second, [this, mode = g.second] { setGroupByMode(mode); });

    if (!m_undoStack.isEmpty() || !m_redoStack.isEmpty()) {
        menu->addSeparator();
        if (!m_undoStack.isEmpty())
            ContextMenu::addItem(menu, "undo", "Ongedaan maken", [this] { undoLastAction(); }, "Ctrl+Z");
        if (!m_redoStack.isEmpty())
            ContextMenu::addItem(menu, "redo", "Opnieuw", [this] { redoLastAction(); }, "Ctrl+Y");
    }
    const bool canWrite = !isVirtualUri(m_currentPath);
    if (canWrite) {
        menu->addSeparator();
        QAction *paste = ContextMenu::addItem(menu, "paste", "Plakken", [this] { pasteClipboard(); }, "Ctrl+V");
        paste->setEnabled(!clipboardFilePaths().isEmpty());
        QMenu *nw = ContextMenu::addSubmenu(menu, "add", "Nieuw");
        ContextMenu::addItem(nw, "folder", "Map", [this] { newFolder(); }, "Ctrl+Shift+N");
        nw->addSeparator();
        ContextMenu::addItem(nw, "document", "Tekstdocument", [this] { newTextFile(); });
        menu->addSeparator();
        const QString dir = currentDirPath();
        ContextMenu::addItem(menu, "terminal", "Openen in Terminal", [dir] {
            if (!AppProcess::launch("terminal", {}, dir))
                QProcess::startDetached("x-terminal-emulator", {"--working-directory=" + dir});
        });
    }
}

void Explorer::fillClassicContextMenu(QMenu *menuPtr, const QPersistentModelIndex &pidx)
{
    // The full ("Meer opties weergeven") menu with every Arento extra
    QMenu &menu = *menuPtr;
    const QModelIndex idx = pidx;
    if (idx.isValid()) {
        const QString path = m_model->filePath(idx);
        const QFileInfo fi(path);
        const QString lower = path.toLower();
        const QString trashCanonMenu = QFileInfo(trashFilesDir()).canonicalFilePath();
        if (!trashCanonMenu.isEmpty() && QFileInfo(m_currentPath).canonicalFilePath() == trashCanonMenu) {
            menu.addAction("Terugzetten", this, &Explorer::restoreFromTrash);
            menu.addSeparator();
        }
        menu.addAction("Openen", this, [this, idx] { openItem(idx); });
        if (fi.isDir()) {
            menu.addAction("Openen in nieuw tabblad", this, [this, path] { addTab(path); });
            const QStringList pinned = QSettings("Arento", "ArentoOS").value("explorer/pinnedFolders").toStringList();
            menu.addAction(pinned.contains(path) ? "Losmaken van Snelle toegang" : "Aan Snelle toegang vastmaken",
                           this, [this, path] { togglePinFolder(path); });
            menu.addAction("Toegang verlenen tot (Netwerk delen via Samba)", this, [this, path, name = fi.fileName()] {
                QString err;
                if (SysBackends::shareFolderSamba(path, name, &err))
                    m_status->setText("Map gedeeld op lokaal netwerk (Samba): " + name);
                else
                    QMessageBox::warning(this, "Netwerk delen (Samba)", "Delen mislukt: " + err);
            });
        } else {
            menu.addAction("Openen met...", this, [this, path] { showOpenWithDialog(path); });
            if (fi.isExecutable() || lower.endsWith(".appimage") || lower.endsWith(".exe")) {
                menu.addAction("Uitvoeren met krachtige GPU (dGPU / PRIME)", this, [this, path] {
                    HardwarePro::launchWithDedicatedGpu(path);
                    m_status->setText("Gestart met dedicated GPU: " + QFileInfo(path).fileName());
                });
            }
        }
        menu.addSeparator();
        menu.addAction("Knippen", this, [this] { copySelected(true); });
        menu.addAction("Kopiëren", this, [this] { copySelected(false); });
        menu.addAction("Kopiëren naar map...", this, [this] { copyOrMoveSelectedTo(false); });
        menu.addAction("Verplaatsen naar map...", this, [this] { copyOrMoveSelectedTo(true); });
        menu.addAction("Pad kopiëren", this, &Explorer::shareSelected);
        menu.addAction("Delen in de buurt (LocalSend)...", this, [this, path] {
            SettingsPro::NearbyShareDialog dlg({path}, m_dark, this);
            dlg.exec();
        });
        menu.addAction("Naam wijzigen", this, &Explorer::renameSelected);
        menu.addAction("Verwijderen", this, &Explorer::deleteSelected);
        if (lower.endsWith(".zip") || lower.endsWith(".tar") || lower.endsWith(".tar.gz")
            || lower.endsWith(".tar.xz") || lower.endsWith(".tgz") || lower.endsWith(".7z")
            || lower.endsWith(".rar")) {
            menu.addSeparator();
            menu.addAction("Inhoud bekijken (Archief-browser)...", this, [this, path, lower] {
                QDialog dlg(this);
                dlg.setWindowTitle("Archief bekijken — " + QFileInfo(path).fileName());
                dlg.resize(520, 420);
                auto *vl = new QVBoxLayout(&dlg);
                auto *lst = new QListWidget(&dlg);
                lst->addItem("Inhoud van archief ophalen...");
                vl->addWidget(lst, 1);
                auto *row = new QHBoxLayout();
                auto *extBtn = new QPushButton("Alles uitpakken...", &dlg);
                auto *clsBtn = new QPushButton("Sluiten", &dlg);
                row->addWidget(extBtn);
                row->addStretch();
                row->addWidget(clsBtn);
                vl->addLayout(row);
                connect(clsBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
                connect(extBtn, &QPushButton::clicked, &dlg, [this, path, &dlg] { dlg.accept(); extractArchive(path); });
                const QString prog = lower.endsWith(".zip") ? "unzip" : "tar";
                const QStringList args = lower.endsWith(".zip") ? QStringList{"-Z1", path} : QStringList{"-tf", path};
                QPointer<QListWidget> safeLst(lst);
                AsyncProc::run(prog, args, &dlg, [safeLst](int code, const QString &out, const QString &) {
                    if (!safeLst) return;
                    safeLst->clear();
                    if (code != 0 || out.isEmpty()) { safeLst->addItem("Kon archiefinhoud niet lezen."); return; }
                    for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) safeLst->addItem(ln);
                });
                dlg.exec();
            });
            menu.addAction("Alles uitpakken...", this, [this, path] { extractArchive(path); });
        } else if (lower.endsWith(".iso")) {
            menu.addSeparator();
            menu.addAction("Koppelen (ISO als virtuele schijf)", this, [this, path] { mountIsoFile(path); });
        }
        menu.addAction("Comprimeren naar ZIP", this, &Explorer::compressSelected);
        menu.addAction("Comprimeren naar .tar.gz", this, [this, path] {
            const QFileInfo fi(path);
            const QString out = fi.completeBaseName() + ".tar.gz";
            m_status->setText("Archief maken: " + out + "...");
            AsyncProc::run("tar", {"-czf", QDir(fi.absolutePath()).filePath(out), "-C", fi.absolutePath(), fi.fileName()},
                           this, [this, out](int code, const QString &, const QString &) {
                refreshView();
                m_status->setText(code == 0 ? ("Gecomprimeerd naar " + out) : "Comprimeren naar .tar.gz mislukt");
            });
        });
        if (lower.endsWith(".png") || lower.endsWith(".jpg") || lower.endsWith(".jpeg")
            || lower.endsWith(".webp") || lower.endsWith(".bmp")) {
            menu.addAction("Afbeelding schalen (PowerToys)...", this, [this, path] {
                ImageResizerDialog dlg({path}, this);
                if (dlg.exec() == QDialog::Accepted) navigate(m_currentPath, false);
            });
        }
        menu.addAction("Batch-hernoemen (PowerRename)...", this, [this, path] {
            QStringList targets;
            if (!m_currentPath.isEmpty() && QDir(m_currentPath).exists()) {
                const auto entries = QDir(m_currentPath).entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
                for (const QFileInfo &fi : entries) targets << fi.absoluteFilePath();
            }
            if (targets.isEmpty()) targets << path;
            PowerRenameDialog dlg(targets, this);
            if (dlg.exec() == QDialog::Accepted) navigate(m_currentPath, false);
        });
        menu.addAction("Scannen met Arento Beveiliging", this, [this, path] { Security::scanPathWithClamAV(path, this); });
        // Tags & Color Labels submenu
        auto *tagMenu = menu.addMenu("Tags && Kleurlabels");
        const QStringList curTags = ExplorerExtras::FileTagStore::tagsForFile(path);
        for (const QString &lbl : ExplorerExtras::FileTagStore::presetColorLabels()) {
            auto *ta = tagMenu->addAction(colorDotIcon(tagColorForName(lbl)), lbl);
            ta->setCheckable(true);
            ta->setChecked(curTags.contains(lbl));
            connect(ta, &QAction::triggered, this, [this, path, lbl](bool on) {
                if (on) ExplorerExtras::FileTagStore::addTag(path, lbl);
                else ExplorerExtras::FileTagStore::removeTag(path, lbl);
                updateDetailsPane();
                m_status->setText(on ? ("Tag toegevoegd: " + lbl) : ("Tag verwijderd: " + lbl));
            });
        }
        // Plug-in API Explorer Context Actions
        const auto plugActs = ArentoPlugin::Registry::instance().explorerActions();
        for (const auto &pa : plugActs) {
            menu.addAction(pa.label, this, [fn = pa.onTrigger, path] { if (fn) fn(path); });
        }
        menu.addSeparator();
        menu.addAction("Eigenschappen", this, &Explorer::showProperties);
        menu.addSeparator();
    }
    if (!clipboardFilePaths().isEmpty() && !isVirtualUri(m_currentPath))
        menu.addAction("Plakken", this, &Explorer::pasteClipboard);
    menu.addAction("Netwerk / Cloud verbinden (GVFS + Sleutelhanger)...", this, &Explorer::showGvfsConnectDialog);
    if (!m_undoStack.isEmpty())
        menu.addAction("Ongedaan maken (Ctrl+Z)", this, &Explorer::undoLastAction);
    if (!m_redoStack.isEmpty())
        menu.addAction("Opnieuw (Ctrl+Y)", this, &Explorer::redoLastAction);
    menu.addAction("Nieuwe map", this, &Explorer::newFolder);
    menu.addAction("Nieuw tekstdocument", this, &Explorer::newTextFile);
    menu.addSeparator();
    menu.addAction("Contextmenu aanpassen (24H2)...", this, &Explorer::showCustomizeContextMenuDialog);
}


bool Explorer::createFolder(const QString &name)
{
    if (isVirtualUri(m_currentPath) || name.trimmed().isEmpty())
        return false;
    const QString fullPath = QDir(currentDirPath()).filePath(name.trimmed());
    if (!QDir().mkdir(fullPath))
        return false;
    UndoEntry u;
    u.kind = UndoEntry::NewFolder;
    u.pairs.append({QString(), fullPath});
    m_undoStack.append(u);
    m_redoStack.clear();
    refreshView();
    return true;
}

void Explorer::newFolder()
{
    if (isVirtualUri(m_currentPath)) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Nieuwe map", "Naam:", QLineEdit::Normal, "Nieuwe map", &ok);
    if (ok && !name.isEmpty())
        createFolder(name);
}

void Explorer::newTextFile()
{
    if (m_currentPath == kThisPcUri) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Nieuw tekstdocument", "Naam:", QLineEdit::Normal, "Nieuw document.txt", &ok);
    if (ok && !name.isEmpty()) {
        QFile f(QDir(currentDirPath()).filePath(name));
        if (f.open(QIODevice::WriteOnly)) f.close();
    }
}

void Explorer::copySelected(bool cut)
{
    m_clipPaths.clear();
    m_clipCut = cut;
    for (const QModelIndex &i : selectedFileIndexes())
        m_clipPaths << m_model->filePath(i);
    if (m_clipPaths.isEmpty())
        return;

    // Publish on the system clipboard so other apps / file managers / Explorer windows can paste
    QList<QUrl> urls;
    QByteArray gnome = cut ? "cut" : "copy";
    for (const QString &p : m_clipPaths) {
        const QUrl u = QUrl::fromLocalFile(p);
        urls << u;
        gnome += '\n' + u.toEncoded();
    }
    auto *mime = new QMimeData;
    mime->setUrls(urls);
    mime->setText(m_clipPaths.join('\n'));
    mime->setData("x-special/gnome-copied-files", gnome);
    mime->setData("application/x-kde-cutselection", cut ? "1" : "0");
    QApplication::clipboard()->setMimeData(mime);
    m_status->setText(QString("%1 item(s) %2").arg(m_clipPaths.size()).arg(cut ? "geknipt" : "gekopieerd"));
}

QStringList Explorer::clipboardFilePaths(bool *cut) const
{
    if (cut) *cut = m_clipCut;
    const QMimeData *md = QApplication::clipboard()->mimeData();
    if (md && md->hasUrls()) {
        QStringList paths;
        for (const QUrl &u : md->urls())
            if (u.isLocalFile()) paths << QDir::cleanPath(u.toLocalFile());
        if (!paths.isEmpty()) {
            if (cut) {
                *cut = false;
                if (md->hasFormat("x-special/gnome-copied-files"))
                    *cut = md->data("x-special/gnome-copied-files").startsWith("cut");
                else if (md->hasFormat("application/x-kde-cutselection"))
                    *cut = md->data("application/x-kde-cutselection").trimmed() == "1";
            }
            return paths;
        }
    }
    return m_clipPaths;
}

FileOpProgressDialog *Explorer::runFileOperation(const QStringList &sources, const QString &destDir, bool move)
{
    if (sources.isEmpty() || destDir.isEmpty() || isVirtualUri(destDir) || !QFileInfo(destDir).isDir())
        return nullptr;

    // Dropping / pasting onto the Prullenbak = move to trash (with .trashinfo)
    const QString trashCanon = QFileInfo(trashFilesDir()).canonicalFilePath();
    if (!trashCanon.isEmpty() && QFileInfo(destDir).canonicalFilePath() == trashCanon) {
        UndoEntry u;
        u.kind = UndoEntry::Trash;
        for (const QString &p : sources) {
            QString trashed;
            if (QFile::moveToTrash(p, &trashed))
                u.pairs.append({p, trashed});
        }
        if (!u.pairs.isEmpty()) {
            m_undoStack.append(u);
            m_redoStack.clear();
        }
        refreshView();
        m_status->setText(QString("%1 item(s) naar de Prullenbak verplaatst").arg(u.pairs.size()));
        return nullptr;
    }

    auto *dlg = new FileOpProgressDialog(sources, destDir, move, m_dark, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    connect(dlg, &FileOpProgressDialog::operationFinished, this, [this, dlg, move] {
        const FileOpResult res = dlg->result();
        if (move && !res.movedPairs.isEmpty()) {
            UndoEntry u;
            u.kind = UndoEntry::Move;
            u.pairs = res.movedPairs;
            m_undoStack.append(u);
            m_redoStack.clear();
        }
        refreshView();
        if (res.cancelled)
            m_status->setText("Bestandsbewerking geannuleerd");
        else if (!res.errors.isEmpty())
            QMessageBox::warning(this, move ? "Verplaatsen" : "Kopiëren",
                                 QString("%1 item(s) verwerkt, %2 fout(en):\n\n%3")
                                     .arg(res.processedCount).arg(res.errors.size())
                                     .arg(res.errors.mid(0, 8).join('\n')));
        else
            m_status->setText(QString("%1 item(s) %2%3").arg(res.processedCount)
                                  .arg(move ? "verplaatst" : "gekopieerd")
                                  .arg(res.skippedCount ? QString(", %1 overgeslagen").arg(res.skippedCount) : QString()));
    });
    dlg->start();
    return dlg;
}

void Explorer::copyOrMoveSelectedTo(bool move)
{
    QStringList paths;
    for (const QModelIndex &i : selectedFileIndexes())
        paths << m_model->filePath(i);
    if (paths.isEmpty()) return;
    const QString dir = QFileDialog::getExistingDirectory(this, move ? "Verplaatsen naar map" : "Kopiëren naar map",
                                                          currentDirPath());
    if (!dir.isEmpty())
        runFileOperation(paths, dir, move);
}

void Explorer::startFileDrag(QAbstractItemView *view)
{
    if (!view || !view->selectionModel() || view->model() != m_model) return;
    QStringList paths;
    QModelIndex first;
    for (const QModelIndex &i : view->selectionModel()->selectedIndexes()) {
        if (i.column() != 0) continue;
        if (!first.isValid()) first = i;
        paths << m_model->filePath(i);
    }
    if (paths.isEmpty()) return;

    QList<QUrl> urls;
    for (const QString &p : paths) urls << QUrl::fromLocalFile(p);
    auto *mime = new QMimeData;
    mime->setUrls(urls);                 // text/uri-list: Firefox, Thunderbird, desktop, other Explorers
    mime->setText(paths.join('\n'));

    QPixmap pm = m_model->fileIcon(first).pixmap(48, 48);
    if (pm.isNull()) { pm = QPixmap(48, 48); pm.fill(Qt::transparent); }
    if (paths.size() > 1) {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const QRect badge(pm.width() - 22, 0, 22, 18);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#0067c0"));
        p.drawRoundedRect(badge, 9, 9);
        p.setPen(Qt::white);
        QFont f = p.font(); f.setBold(true); f.setPixelSize(11); p.setFont(f);
        p.drawText(badge, Qt::AlignCenter, QString::number(paths.size()));
    }
    auto *drag = new QDrag(view);
    drag->setMimeData(mime);
    drag->setPixmap(pm);
    drag->setHotSpot(QPoint(pm.width() / 2, pm.height() / 2));
    // Copy by default; Shift = move, Ctrl = copy (Qt maps the modifiers on the source side too)
    drag->exec(Qt::CopyAction | Qt::MoveAction, Qt::CopyAction);
}

QString Explorer::dropTargetDir(QObject *viewport, const QPoint &pos) const
{
    if (viewport == m_places->viewport()) {
        auto *it = m_places->itemAt(pos);
        if (!it) return QString();
        const QString p = it->data(Qt::UserRole).toString();
        return (!p.isEmpty() && !isVirtualUri(p) && QFileInfo(p).isDir()) ? p : QString();
    }
    QAbstractItemView *view = nullptr;
    if (viewport == m_view->viewport()) view = m_view;
    else if (viewport == m_treeView->viewport()) view = m_treeView;
    else if (m_splitView && viewport == m_splitView->viewport()) view = m_splitView;
    if (!view) return QString();
    const QModelIndex idx = view->indexAt(pos);
    if (idx.isValid() && m_model->isDir(idx))
        return m_model->filePath(idx);
    if (view == m_splitView) {
        const QString root = m_model->filePath(m_splitView->rootIndex());
        return root.isEmpty() ? QString() : root;
    }
    if (isVirtualUri(m_currentPath)) return QString();
    return m_currentPath;
}

bool Explorer::handleFileDropEvent(QObject *viewport, QEvent *event)
{
    auto *de = static_cast<QDropEvent *>(event);
    const QMimeData *md = de->mimeData();
    QStringList paths;
    if (md && md->hasUrls()) {
        for (const QUrl &u : md->urls())
            if (u.isLocalFile()) paths << QDir::cleanPath(u.toLocalFile());
    }
    if (paths.isEmpty()) {
        de->ignore();
        return true;
    }

    const QString target = QDir::cleanPath(dropTargetDir(viewport, de->position().toPoint()));
    bool allowed = !target.isEmpty() && target != "." && QFileInfo(target).isDir();
    if (allowed) {
        bool allInTarget = true;
        for (const QString &p : paths) {
            if (p == target) { allowed = false; break; }           // onto itself
            if (QFileInfo(p).absolutePath() != target) allInTarget = false;
        }
        if (allInTarget) allowed = false;                          // same folder: Windows does nothing
    }

    Qt::DropAction act = FileOps::dropActionForModifiers(de->modifiers());
    if (!(de->possibleActions() & act))
        act = (de->possibleActions() & Qt::CopyAction) ? Qt::CopyAction
            : (de->possibleActions() & Qt::MoveAction) ? Qt::MoveAction : Qt::IgnoreAction;
    if (act == Qt::IgnoreAction) allowed = false;

    if (event->type() == QEvent::DragEnter) {
        // Always accept the enter so we keep receiving DragMove (target changes per hovered folder)
        de->setDropAction(act == Qt::IgnoreAction ? Qt::CopyAction : act);
        de->accept();
        return true;
    }
    if (!allowed) {
        de->ignore();
        return true;
    }
    de->setDropAction(act);
    de->accept();
    if (event->type() == QEvent::Drop) {
        const bool move = (act == Qt::MoveAction);
        // Defer: the drag source may still be inside QDrag::exec()
        QTimer::singleShot(0, this, [this, paths, target, move] { runFileOperation(paths, target, move); });
    }
    return true;
}

void Explorer::shareSelected()
{
    QStringList paths;
    for (const QModelIndex &i : selectedFileIndexes())
        paths << m_model->filePath(i);
    if (paths.isEmpty() && m_currentPath != kThisPcUri)
        paths << m_currentPath;
    if (!paths.isEmpty()) {
        QApplication::clipboard()->setText(paths.join('\n'));
        m_status->setText(QString("Gekopieerd naar klembord (%1 pad(en))").arg(paths.size()));
    }
}

void Explorer::pasteClipboard()
{
    if (isVirtualUri(m_currentPath)) return;
    bool cut = false;
    const QStringList paths = clipboardFilePaths(&cut);
    if (paths.isEmpty()) return;
    auto *dlg = runFileOperation(paths, currentDirPath(), cut);
    if (dlg && cut) {
        connect(dlg, &FileOpProgressDialog::operationFinished, this, [this] {
            // A cut can only be pasted once (Windows behaviour)
            m_clipPaths.clear();
            QApplication::clipboard()->clear();
        });
    }
}

void Explorer::renameSelected()
{
    auto *v = focusedFileView();
    if (!v) return;
    const QModelIndex idx = v->currentIndex();
    if (idx.isValid())
        v->edit(idx.siblingAtColumn(0));
}

void Explorer::deleteSelected()
{
    const auto sel = selectedFileIndexes();
    if (sel.isEmpty()) return;
    if (QMessageBox::question(this, "Verwijderen",
            QString("Weet je zeker dat je %1 item(s) naar de Prullenbak wilt verplaatsen?").arg(sel.size()))
        != QMessageBox::Yes)
        return;

    QStringList failedTrash;
    UndoEntry trashUndo;
    trashUndo.kind = UndoEntry::Trash;
    for (const QModelIndex &i : sel) {
        const QString path = m_model->filePath(i);
        QString trashedPath;
        if (QFile::moveToTrash(path, &trashedPath)) {
            trashUndo.pairs.append({path, trashedPath});
        } else {
            failedTrash << path;
        }
    }
    if (!trashUndo.pairs.isEmpty()) {
        m_undoStack.append(trashUndo);
        m_redoStack.clear();
    }
    if (!failedTrash.isEmpty()) {
        if (QMessageBox::warning(this, "Definitief verwijderen",
                QString("%1 item(s) konden niet naar de Prullenbak worden verplaatst.\nWil je ze definitief verwijderen?")
                    .arg(failedTrash.size()),
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
            for (const QString &p : failedTrash) {
                const QFileInfo fi(p);
                if (fi.isDir()) QDir(p).removeRecursively();
                else QFile::remove(p);
            }
        }
    }
}

void Explorer::showProperties()
{
    const auto sel = selectedFileIndexes();
    const QString path = sel.isEmpty() ? currentDirPath() : m_model->filePath(sel.first());
    const QFileInfo fi(path);
    if (!fi.exists()) return;

    QDialog dlg(this);
    dlg.setWindowTitle(QString("Eigenschappen van %1").arg(fi.fileName().isEmpty() ? path : fi.fileName()));
    dlg.setFixedSize(440, 410);
    auto *vl = new QVBoxLayout(&dlg);
    vl->setContentsMargins(14, 12, 14, 12);

    auto *tabs = new QTabWidget(&dlg);

    // Tab 1: Algemeen
    auto *tGen = new QWidget(tabs);
    auto *gl = new QVBoxLayout(tGen);
    auto *hdr = new QHBoxLayout();
    auto *ic = new QLabel(tGen);
    ic->setPixmap(sharedIconProvider()->icon(fi).pixmap(44, 44));
    auto *nm = new QLabel(QString("<b style='font-size:14px;'>%1</b>").arg(fi.fileName().isEmpty() ? path : fi.fileName()), tGen);
    nm->setWordWrap(true);
    hdr->addWidget(ic);
    hdr->addWidget(nm, 1);
    gl->addLayout(hdr);

    auto *form = new QFormLayout();
    form->addRow("Type:", new QLabel(fi.isDir() ? "Bestandsmap" : (fi.suffix().isEmpty() ? "Bestand" : fi.suffix().toUpper() + "-bestand"), tGen));
    auto *locLbl = new QLabel(fi.absolutePath(), tGen);
    locLbl->setWordWrap(true);
    form->addRow("Locatie:", locLbl);
    if (fi.isDir()) {
        const int cnt = QDir(path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size();
        form->addRow("Inhoud:", new QLabel(QString("%1 item(s)").arg(cnt), tGen));
    } else {
        form->addRow("Grootte:", new QLabel(QString("%1 (%2 bytes)").arg(formatSize(fi.size())).arg(fi.size()), tGen));
    }
    form->addRow("Eigenaar / Groep:", new QLabel(QString("%1 : %2").arg(fi.owner(), fi.group()), tGen));
    form->addRow("Gewijzigd:", new QLabel(fi.lastModified().toString("dd-MM-yyyy HH:mm:ss"), tGen));
    gl->addLayout(form);
    gl->addStretch();
    tabs->addTab(tGen, "Algemeen");

    // Tab 2: Beveiliging (Interactieve bestandsrechten)
    auto *tSec = new QWidget(tabs);
    auto *sl = new QVBoxLayout(tSec);
    sl->addWidget(new QLabel("<b>Bestandsmachtigingen (POSIX)</b>", tSec));
    const auto p = fi.permissions();
    auto *oR = new QCheckBox("Eigenaar: Lezen", tSec);      oR->setChecked(p.testFlag(QFileDevice::ReadOwner));
    auto *oW = new QCheckBox("Eigenaar: Schrijven", tSec);  oW->setChecked(p.testFlag(QFileDevice::WriteOwner));
    auto *oX = new QCheckBox("Eigenaar: Uitvoeren (programma/script)", tSec); oX->setChecked(p.testFlag(QFileDevice::ExeOwner));
    auto *gR = new QCheckBox("Groep: Lezen", tSec);         gR->setChecked(p.testFlag(QFileDevice::ReadGroup));
    auto *aR = new QCheckBox("Overigen: Lezen", tSec);      aR->setChecked(p.testFlag(QFileDevice::ReadOther));
    for (auto *cb : {oR, oW, oX, gR, aR}) sl->addWidget(cb);
    auto *permStatus = new QLabel("", tSec);
    permStatus->setStyleSheet("color:#16a34a; font-size:11px;");
    auto *applyPermBtn = new QPushButton("Machtigingen toepassen", tSec);
    applyPermBtn->setStyleSheet("background:#0067c0; color:white; border:none; border-radius:6px; padding:6px 14px; font-weight:bold;");
    connect(applyPermBtn, &QPushButton::clicked, &dlg, [=] {
        QFileDevice::Permissions np = fi.permissions();
        auto setFlag = [&](QFileDevice::Permission flag, bool on) {
            if (on) np |= flag; else np &= ~flag;
        };
        setFlag(QFileDevice::ReadOwner, oR->isChecked());
        setFlag(QFileDevice::WriteOwner, oW->isChecked());
        setFlag(QFileDevice::ExeOwner, oX->isChecked());
        setFlag(QFileDevice::ReadGroup, gR->isChecked());
        setFlag(QFileDevice::ReadOther, aR->isChecked());
        const bool ok = QFile::setPermissions(path, np);
        permStatus->setText(ok ? "✓ Machtigingen bijgewerkt." : "Kon machtigingen niet wijzigen (rechten vereist).");
    });
    sl->addWidget(applyPermBtn, 0, Qt::AlignLeft);
    sl->addWidget(permStatus);
    sl->addStretch();
    tabs->addTab(tSec, "Beveiliging");

    // Tab 3: Details & SHA-256
    auto *tDet = new QWidget(tabs);
    auto *dl = new QVBoxLayout(tDet);
    auto *dForm = new QFormLayout();
    dForm->addRow("Volledig pad:", new QLabel(fi.canonicalFilePath().isEmpty() ? path : fi.canonicalFilePath(), tDet));
    dForm->addRow("Symlink:", new QLabel(fi.isSymLink() ? ("Ja → " + fi.symLinkTarget()) : "Nee", tDet));
    if (!fi.isDir()) {
        QImageReader ir(path);
        if (ir.canRead() && ir.size().isValid())
            dForm->addRow("Afbeelding:", new QLabel(QString("%1 × %2 px (%3)").arg(ir.size().width()).arg(ir.size().height()).arg(QString::fromLatin1(ir.format()).toUpper()), tDet));
    }
    dl->addLayout(dForm);
    auto *hashLbl = new QLabel("SHA-256: (klik hieronder om te berekenen)", tDet);
    hashLbl->setWordWrap(true);
    hashLbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
    hashLbl->setStyleSheet("font-family:monospace; font-size:11px; color:#52525b;");
    auto *hashBtn = new QPushButton("SHA-256 controlegetal berekenen", tDet);
    hashBtn->setEnabled(!fi.isDir());
    connect(hashBtn, &QPushButton::clicked, &dlg, [path, hashLbl] {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            QCryptographicHash h(QCryptographicHash::Sha256);
            h.addData(&f);
            hashLbl->setText("SHA-256: " + QString::fromLatin1(h.result().toHex()));
        }
    });
    dl->addWidget(hashBtn, 0, Qt::AlignLeft);
    dl->addWidget(hashLbl);
    dl->addStretch();
    tabs->addTab(tDet, "Details");

    // Tab 4: Vorige versies (Timeshift / Btrfs snapshots)
    auto *tVer = new QWidget(tabs);
    auto *vvl = new QVBoxLayout(tVer);
    vvl->addWidget(new QLabel("<b>Vorige versies (Timeshift / Btrfs-snapshots)</b>", tVer));
    const QDir snapDir("/timeshift/snapshots");
    if (snapDir.exists()) {
        const auto snaps = snapDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
        vvl->addWidget(new QLabel(snaps.isEmpty()
            ? "Geen snapshots gevonden in /timeshift/snapshots."
            : QString("%1 herstelpunt(en) beschikbaar:\n• %2").arg(snaps.size()).arg(snaps.mid(0, 6).join("\n• ")), tVer));
    } else {
        vvl->addWidget(new QLabel("Geen lokale Timeshift-snapshots gevonden.\nMaak een herstelpunt aan via Instellingen › Systeem › Systeemherstel.", tVer));
    }
    vvl->addStretch();
    tabs->addTab(tVer, "Vorige versies");

    vl->addWidget(tabs, 1);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok, &dlg);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    vl->addWidget(bb);
    dlg.exec();
}

void Explorer::extractArchive(const QString &path)
{
    const QFileInfo fi(path);
    QString outDir = QDir(fi.absolutePath()).filePath(fi.completeBaseName());
    int suffix = 1;
    while (QFileInfo::exists(outDir))
        outDir = QDir(fi.absolutePath()).filePath(QString("%1_%2").arg(fi.completeBaseName()).arg(suffix++));
    QDir().mkpath(outDir);

    const QString lower = path.toLower();
    QProcess proc;
    if (lower.endsWith(".zip"))
        proc.start("unzip", {"-n", path, "-d", outDir});
    else if (lower.endsWith(".7z"))
        proc.start("7z", {"x", "-y", "-o" + outDir, path});
    else if (lower.endsWith(".rar")) {
        if (!QStandardPaths::findExecutable("unrar").isEmpty())
            proc.start("unrar", {"x", "-o-", path, outDir + "/"});
        else
            proc.start("7z", {"x", "-y", "-o" + outDir, path});
    } else
        proc.start("tar", {"-xf", path, "-C", outDir});

    const bool finished = proc.waitForFinished(30000);
    const bool ok = finished && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
    refreshView();
    if (ok)
        m_status->setText("Uitgepakt naar " + outDir);
    else
        m_status->setText("Uitpakken mislukt (controleer of unzip/tar/7z geïnstalleerd is)");
}

void Explorer::compressSelected()
{
    const auto sel = selectedFileIndexes();
    if (sel.isEmpty()) return;
    QStringList paths;
    for (const auto &i : sel)
        paths << m_model->filePath(i);
    const auto plan = compressPlan(paths);
    if (plan.first.isEmpty()) return;
    const QString zipName = plan.second.at(1);
    QProcess proc;
    proc.setWorkingDirectory(plan.first);
    proc.start("zip", plan.second);
    const bool ok = proc.waitForFinished(10000) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
    refreshView();
    m_status->setText(ok ? "Gecomprimeerd naar " + zipName : "Comprimeren naar " + zipName + " is mislukt");
}

QPair<QString, QStringList> Explorer::compressPlan(const QStringList &paths)
{
    if (paths.isEmpty()) return {};
    // The selection may come from the split pane, which can show another folder than the
    // main view: work in the folder of the selected items, not in the current folder.
    const QString workDir = QFileInfo(paths.first()).absolutePath();
    const QDir base(workDir);
    QStringList args = {"-r", QFileInfo(paths.first()).completeBaseName() + ".zip"};
    for (const QString &p : paths)
        args << base.relativeFilePath(QFileInfo(p).absoluteFilePath());
    return {workDir, args};
}

void Explorer::emptyTrash()
{
    if (QMessageBox::warning(this, "Prullenbak leegmaken",
            "Weet je zeker dat je alle items in de Prullenbak definitief wilt verwijderen?",
            QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
        return;
    int failed = 0;
    for (const auto &e : QDir(trashFilesDir()).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot)) {
        const bool removed = e.isDir() ? QDir(e.absoluteFilePath()).removeRecursively()
                                       : QFile::remove(e.absoluteFilePath());
        if (removed)
            QFile::remove(QDir(trashInfoDir()).filePath(e.fileName() + ".trashinfo"));
        else
            ++failed;
    }
    refreshView();
    if (failed > 0)
        m_status->setText(QString("%1 item(s) konden niet uit de Prullenbak worden verwijderd").arg(failed));
}

void Explorer::restoreFromTrash()
{
    const auto sel = selectedFileIndexes();
    if (sel.isEmpty()) return;
    const QString filesDir = QDir::cleanPath(trashFilesDir());
    const QString filesCanon = QFileInfo(filesDir).canonicalFilePath();
    const QString trashDir = QFileInfo(filesDir).path(); // .../Trash
    QList<QPair<QString, QString>> items;
    QHash<QString, QString> infoForSrc;
    for (const auto &i : sel) {
        const QString src = QDir::cleanPath(m_model->filePath(i));
        const QFileInfo sfi(src);
        // Only top-level entries of Trash/files carry a .trashinfo
        if (QFileInfo(sfi.absolutePath()).canonicalFilePath() != filesCanon) continue;
        const QString infoFile = QDir(trashInfoDir()).filePath(sfi.fileName() + ".trashinfo");
        QString target;
        QFile f(infoFile);
        if (f.open(QIODevice::ReadOnly))
            target = FileOps::trashInfoOriginalPath(QString::fromUtf8(f.readAll()), trashDir);
        if (target.isEmpty())
            target = QDir(QDir::homePath()).filePath(sfi.fileName());
        QDir().mkpath(QFileInfo(target).absolutePath());
        items.append({src, target});
        infoForSrc.insert(src, infoFile);
    }
    if (items.isEmpty()) {
        m_status->setText("Selecteer items in de Prullenbak om terug te zetten");
        return;
    }
    auto *dlg = new FileOpProgressDialog(items, true, m_dark, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setOperationVerb("Terugzetten");
    connect(dlg, &FileOpProgressDialog::operationFinished, this, [this, dlg, infoForSrc] {
        const FileOpResult res = dlg->result();
        for (const auto &pr : res.movedPairs)
            QFile::remove(infoForSrc.value(QDir::cleanPath(pr.first)));
        refreshView();
        m_status->setText(QString("%1 item(s) teruggezet naar de oorspronkelijke locatie").arg(res.movedPairs.size()));
    });
    dlg->start();
}

void Explorer::rebuildGalleryPage()
{
    auto *container = new QWidget(m_galleryPage);
    const QString bg = m_dark ? "#191919" : "#ffffff";
    const QString cardBg = m_dark ? "#252528" : "#f8f9fb";
    const QString border = m_dark ? "#383840" : "#e5e7eb";
    const QString muted = m_dark ? "#a1a1aa" : "#52525b";
    container->setStyleSheet(QString("QWidget#galCont { background: %1; }").arg(bg));
    container->setObjectName("galCont");

    auto *vl = new QVBoxLayout(container);
    vl->setContentsMargins(24, 18, 24, 24);
    vl->setSpacing(14);

    auto *hdr = new QLabel("<b style='font-size:18px;'>Galerij</b>  <span style='font-size:12px; color:" + muted + ";'>Foto's en schermafbeeldingen op tijdlijn</span>", container);
    vl->addWidget(hdr);

    // Collect images from Pictures, Desktop, Downloads (max 60 newest)
    QList<QFileInfo> photos;
    static const QStringList imgFilters = {"*.png", "*.jpg", "*.jpeg", "*.webp", "*.bmp", "*.gif"};
    const QStringList dirs = {
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
        QStandardPaths::writableLocation(QStandardPaths::DesktopLocation),
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
        QDir::homePath()
    };
    QSet<QString> seen;
    for (const QString &d : dirs) {
        if (d.isEmpty() || !QDir(d).exists()) continue;
        for (const QFileInfo &fi : QDir(d).entryInfoList(imgFilters, QDir::Files, QDir::Time)) {
            if (!seen.contains(fi.absoluteFilePath())) {
                seen.insert(fi.absoluteFilePath());
                photos << fi;
            }
        }
    }
    std::sort(photos.begin(), photos.end(), [](const QFileInfo &a, const QFileInfo &b) {
        return a.lastModified() > b.lastModified();
    });
    if (photos.size() > 60) photos.resize(60);

    if (photos.isEmpty()) {
        auto *empty = new QLabel("Nog geen foto's gevonden in Afbeeldingen, Bureaublad of Downloads.", container);
        empty->setStyleSheet(QString("color: %1; font-size: 13px; padding: 24px 0;").arg(muted));
        vl->addWidget(empty);
    } else {
        // Group chronologically by date heading
        QMap<QString, QList<QFileInfo>> groups;
        QStringList order;
        const QDate today = QDate::currentDate();
        for (const QFileInfo &fi : photos) {
            const QDate d = fi.lastModified().date();
            QString key;
            if (d == today) key = "Vandaag";
            else if (d.daysTo(today) <= 7) key = "Deze week";
            else key = d.toString("MMMM yyyy");
            if (!groups.contains(key)) order << key;
            groups[key] << fi;
        }
        for (const QString &key : order) {
            auto *gLbl = new QLabel(QString("<b>%1</b>").arg(key), container);
            gLbl->setStyleSheet("font-size: 13px; margin-top: 6px;");
            vl->addWidget(gLbl);

            auto *grid = new QGridLayout();
            grid->setSpacing(10);
            const auto &list = groups[key];
            for (int i = 0; i < list.size(); ++i) {
                const QFileInfo &fi = list[i];
                auto *btn = new QPushButton(container);
                btn->setFixedSize(164, 138);
                btn->setFocusPolicy(Qt::NoFocus);
                btn->setCursor(Qt::PointingHandCursor);
                btn->setToolTip(fi.absoluteFilePath());
                btn->setStyleSheet(QString(
                    "QPushButton { background: %1; border: 1px solid %2; border-radius: 8px; }"
                    "QPushButton:hover { border: 2px solid #0067c0; }").arg(cardBg, border));
                auto *bl = new QVBoxLayout(btn);
                bl->setContentsMargins(6, 6, 6, 6);
                bl->setSpacing(4);
                auto *pic = new QLabel(btn);
                pic->setAlignment(Qt::AlignCenter);
                pic->setAttribute(Qt::WA_TransparentForMouseEvents);
                QImageReader r(fi.absoluteFilePath());
                r.setAutoTransform(true);
                r.setScaledSize(QSize(148, 96));
                const QImage img = r.read();
                if (!img.isNull())
                    pic->setPixmap(QPixmap::fromImage(img));
                auto *nm = new QLabel(fi.fileName(), btn);
                nm->setStyleSheet(QString("font-size: 10px; color: %1; background: transparent;").arg(muted));
                nm->setAlignment(Qt::AlignCenter);
                nm->setAttribute(Qt::WA_TransparentForMouseEvents);
                bl->addWidget(pic, 1);
                bl->addWidget(nm);
                const QString path = fi.absoluteFilePath();
                connect(btn, &QPushButton::clicked, this, [this, path] { emit openImageRequested(path); });
                grid->addWidget(btn, i / 4, i % 4);
            }
            vl->addLayout(grid);
        }
    }
    vl->addStretch();
    m_galleryPage->setWidget(container);
}

void Explorer::rebuildNetworkPage()
{
    auto *container = new QWidget(m_networkPage);
    const QString bg = m_dark ? "#191919" : "#ffffff";
    const QString cardBg = m_dark ? "#252528" : "#f8f9fb";
    const QString border = m_dark ? "#383840" : "#e5e7eb";
    const QString muted = m_dark ? "#a1a1aa" : "#52525b";
    container->setStyleSheet(QString("QWidget#netCont { background: %1; }").arg(bg));
    container->setObjectName("netCont");

    auto *vl = new QVBoxLayout(container);
    vl->setContentsMargins(24, 18, 24, 24);
    vl->setSpacing(14);

    auto *hdr = new QLabel("<b style='font-size:18px;'>Netwerk &amp; Cloud</b>", container);
    vl->addWidget(hdr);

    // Quick-connect card for SMB / SFTP / WebDAV via gio mount
    auto *connCard = new QWidget(container);
    connCard->setObjectName("netConnCard");
    connCard->setStyleSheet(QString("QWidget#netConnCard { background: %1; border: 1px solid %2; border-radius: 10px; }").arg(cardBg, border));
    auto *ccl = new QVBoxLayout(connCard);
    ccl->setContentsMargins(16, 14, 16, 14);
    ccl->setSpacing(8);
    auto *ct = new QLabel("<b>Netwerkstation of NAS koppelen (SMB / SFTP / WebDAV)</b>", connCard);
    ct->setStyleSheet("border: none; background: transparent;");
    auto *row = new QHBoxLayout();
    auto *uriEdit = new QLineEdit(connCard);
    uriEdit->setPlaceholderText("smb://192.168.1.10/gedeeld  of  sftp://gebruiker@server/pad");
    auto *connBtn = new QPushButton("Verbinden", connCard);
    connBtn->setObjectName("actionBtn");
    connBtn->setFocusPolicy(Qt::NoFocus);
    connect(connBtn, &QPushButton::clicked, this, [this, uriEdit] {
        const QString uri = uriEdit->text().trimmed();
        if (uri.isEmpty()) return;
        QProcess::startDetached("gio", {"mount", uri});
        m_status->setText("Verbinding maken met " + uri + "...");
    });
    row->addWidget(uriEdit, 1);
    row->addWidget(connBtn);
    ccl->addWidget(ct);
    ccl->addLayout(row);
    vl->addWidget(connCard);

    // Mounted GVFS network shares
    auto *gvfsHdr = new QLabel("<b>Gekoppelde netwerklocaties</b>", container);
    gvfsHdr->setStyleSheet("font-size: 13px;");
    vl->addWidget(gvfsHdr);

    const QString gvfsDir = QString("/run/user/%1/gvfs").arg(static_cast<int>(getuid()));
    const auto gvfsEntries = QDir(gvfsDir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (gvfsEntries.isEmpty()) {
        auto *none = new QLabel("Geen actieve netwerkshares gekoppeld. Gebruik de balk hierboven om een SMB- of SFTP-server toe te voegen.", container);
        none->setStyleSheet(QString("color: %1; font-size: 12px;").arg(muted));
        none->setWordWrap(true);
        vl->addWidget(none);
    } else {
        for (const QFileInfo &fi : gvfsEntries) {
            auto *btn = new QPushButton(WinIcons::network(22, QColor("#0067c0")), "  " + fi.fileName(), container);
            btn->setFixedHeight(44);
            btn->setStyleSheet(QString("QPushButton { background: %1; border: 1px solid %2; border-radius: 8px; text-align: left; padding: 6px 14px; }").arg(cardBg, border));
            const QString p = fi.absoluteFilePath();
            connect(btn, &QPushButton::clicked, this, [this, p] { navigate(p); });
            vl->addWidget(btn);
        }
    }

    // Cloud storage detection (Nextcloud, OneDrive, Google Drive, rclone)
    auto *cloudHdr = new QLabel("<b>Cloudopslag</b>", container);
    cloudHdr->setStyleSheet("font-size: 13px; margin-top: 6px;");
    vl->addWidget(cloudHdr);
    bool anyCloud = false;
    for (const QString &cname : QStringList{"Nextcloud", "OneDrive", "Google Drive", "Dropbox"}) {
        const QString cp = QDir::home().filePath(cname);
        if (QDir(cp).exists()) {
            anyCloud = true;
            auto *btn = new QPushButton(WinIcons::folder(22), "  " + cname + " (" + cp + ")", container);
            btn->setFixedHeight(44);
            btn->setStyleSheet(QString("QPushButton { background: %1; border: 1px solid %2; border-radius: 8px; text-align: left; padding: 6px 14px; }").arg(cardBg, border));
            connect(btn, &QPushButton::clicked, this, [this, cp] { navigate(cp); });
            vl->addWidget(btn);
        }
    }
    if (!anyCloud) {
        auto *cInfo = new QLabel("Geen lokale cloudmappen gevonden (~/Nextcloud, ~/OneDrive, ~/Google Drive). Je kunt ook rclone gebruiken om cloudopslag te koppelen.", container);
        cInfo->setStyleSheet(QString("color: %1; font-size: 12px;").arg(muted));
        cInfo->setWordWrap(true);
        vl->addWidget(cInfo);
    }

    vl->addStretch();
    m_networkPage->setWidget(container);
}

void Explorer::mountIsoFile(const QString &path)
{
    QProcess p;
    p.start("udisksctl", {"loop-setup", "-f", path});
    if (!p.waitForFinished(8000) || p.exitCode() != 0) {
        m_status->setText("ISO koppelen mislukt (controleer of udisks2 actief is)");
        return;
    }
    const QString out = QString::fromUtf8(p.readAllStandardOutput());
    const QRegularExpression re("(/dev/loop\\d+)");
    const auto m = re.match(out);
    if (m.hasMatch()) {
        const QString loopDev = m.captured(1);
        QProcess mp;
        mp.start("udisksctl", {"mount", "-b", loopDev});
        if (mp.waitForFinished(8000) && mp.exitCode() == 0) {
            const QString mout = QString::fromUtf8(mp.readAllStandardOutput());
            const int atIdx = mout.indexOf(" at ");
            if (atIdx != -1) {
                const QString mnt = mout.mid(atIdx + 4).trimmed().remove(QRegularExpression("\\.$"));
                rebuildPlaces();
                addTab(mnt);
                m_status->setText("ISO gekoppeld op " + mnt);
                return;
            }
        }
    }
    m_status->setText("ISO loop-apparaat aangemaakt");
}

void Explorer::showOpenWithDialog(const QString &path)
{
    QDialog dlg(this);
    dlg.setWindowTitle("Openen met...");
    dlg.setFixedWidth(380);
    auto *vl = new QVBoxLayout(&dlg);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    auto *hdr = new QLabel(QString("<b>Kies een app om %1 te openen</b>").arg(QFileInfo(path).fileName()), &dlg);
    vl->addWidget(hdr);

    auto *list = new QListWidget(&dlg);
    struct AppOpt { QString name; QString cmd; QString desktopId; };
    const QList<AppOpt> apps = {
        {"Zen Browser", "flatpak run app.zen_browser.zen", "app.zen_browser.zen.desktop"},
        {"ONLYOFFICE Desktop", "flatpak run org.onlyoffice.desktopeditors", "org.onlyoffice.desktopeditors.desktop"},
        {"VSCodium", "flatpak run com.vscodium.codium", "com.vscodium.codium.desktop"},
        {"VLC Mediaspeler", "flatpak run org.videolan.VLC", "org.videolan.VLC.desktop"},
        {"GIMP", "flatpak run org.gimp.GIMP", "org.gimp.GIMP.desktop"},
        {"Arento Foto's (ingebouwd)", "__photos__", ""},
        {"Standaard systeem-app (xdg-open)", "xdg-open", ""},
        {"Terminal", "x-terminal-emulator", ""}
    };
    for (const auto &a : apps) {
        auto *it = new QListWidgetItem(a.name, list);
        it->setData(Qt::UserRole, a.cmd);
        it->setData(Qt::UserRole + 1, a.desktopId);
    }
    list->setCurrentRow(0);
    vl->addWidget(list);

    auto *alwaysChk = new QCheckBox("Altijd deze app gebruiken voor dit bestandstype", &dlg);
    vl->addWidget(alwaysChk);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    vl->addWidget(bb);

    if (dlg.exec() != QDialog::Accepted || !list->currentItem())
        return;

    const QString cmd = list->currentItem()->data(Qt::UserRole).toString();
    const QString deskId = list->currentItem()->data(Qt::UserRole + 1).toString();
    if (alwaysChk->isChecked() && !deskId.isEmpty()) {
        QProcess mimeP;
        mimeP.start("xdg-mime", {"query", "filetype", path});
        if (mimeP.waitForFinished(1000)) {
            const QString mime = QString::fromUtf8(mimeP.readAllStandardOutput()).trimmed();
            if (!mime.isEmpty())
                QProcess::startDetached("xdg-mime", {"default", deskId, mime});
        }
    }

    if (cmd == "__photos__") {
        emit openImageRequested(path);
    } else if (cmd.startsWith("flatpak run ")) {
        QStringList args = cmd.split(' ');
        args.removeFirst();
        args << path;
        QProcess::startDetached("flatpak", args);
    } else {
        QProcess::startDetached(cmd, {path});
    }
}

void Explorer::togglePinFolder(const QString &path)
{
    QSettings cfg("Arento", "ArentoOS");
    QStringList pinned = cfg.value("explorer/pinnedFolders").toStringList();
    if (pinned.contains(path)) {
        pinned.removeAll(path);
        m_status->setText("Losgemaakt van Snelle toegang");
    } else {
        pinned << path;
        m_status->setText("Vastgemaakt aan Snelle toegang");
    }
    cfg.setValue("explorer/pinnedFolders", pinned);
    rebuildPlaces();
}

void Explorer::ejectExternalDrive(const QString &mountPoint)
{
    QProcess fp;
    fp.start("findmnt", {"-n", "-o", "SOURCE", mountPoint});
    QString dev;
    if (fp.waitForFinished(1500))
        dev = QString::fromUtf8(fp.readAllStandardOutput()).trimmed();
    if (dev.isEmpty()) {
        m_status->setText("Kon schijfapparaat niet bepalen voor " + mountPoint);
        return;
    }
    if (m_currentPath.startsWith(mountPoint))
        navigate(kThisPcUri);

    QProcess um;
    um.start("udisksctl", {"unmount", "-b", dev});
    if (um.waitForFinished(5000) && um.exitCode() == 0) {
        QProcess::startDetached("udisksctl", {"power-off", "-b", dev});
        rebuildPlaces();
        m_status->setText("Apparaat veilig verwijderd: " + mountPoint);
    } else {
        m_status->setText("Kon schijf niet uitwerpen (mogelijk nog in gebruik)");
    }
}

void Explorer::undoLastAction()
{
    if (m_undoStack.isEmpty()) {
        m_status->setText("Niets om ongedaan te maken");
        return;
    }
    const UndoEntry u = m_undoStack.takeLast();
    int undone = 0;
    for (const auto &pr : u.pairs) {
        const QString &origPath = pr.first;
        const QString &newPath = pr.second;
        if (u.kind == UndoEntry::NewFolder) {
            if (!newPath.isEmpty() && QDir(newPath).exists()) {
                if (QDir().rmdir(newPath) || QDir(newPath).removeRecursively())
                    ++undone;
            }
        } else if (!newPath.isEmpty() && QFileInfo::exists(newPath)) {
            QDir().mkpath(QFileInfo(origPath).absolutePath());
            if (QFile::rename(newPath, origPath)) {
                if (u.kind == UndoEntry::Trash)
                    QFile::remove(QDir(trashInfoDir()).filePath(QFileInfo(newPath).fileName() + ".trashinfo"));
                ++undone;
            }
        }
    }
    if (undone > 0)
        m_redoStack.append(u);
    refreshView();
    m_status->setText(QString("Ongedaan gemaakt (%1 item(s))").arg(undone));
}

void Explorer::redoLastAction()
{
    if (m_redoStack.isEmpty()) {
        m_status->setText("Niets om opnieuw uit te voeren");
        return;
    }
    const UndoEntry u = m_redoStack.takeLast();
    int redone = 0;
    for (const auto &pr : u.pairs) {
        const QString &origPath = pr.first;
        const QString &newPath = pr.second;
        if (u.kind == UndoEntry::NewFolder) {
            if (QDir().mkpath(newPath)) ++redone;
        } else if (!origPath.isEmpty() && QFileInfo::exists(origPath)) {
            QDir().mkpath(QFileInfo(newPath).absolutePath());
            if (QFile::rename(origPath, newPath)) ++redone;
        }
    }
    if (redone > 0)
        m_undoStack.append(u);
    refreshView();
    m_status->setText(QString("Opnieuw uitgevoerd (%1 item(s))").arg(redone));
}

void Explorer::runContentSearch()
{
    if (isVirtualUri(m_currentPath) || m_searchQuery.isEmpty())
        return;
    const QString needle = m_searchQuery;
    QStringList matchedNames;
    QDirIterator it(m_currentPath, QDir::Files);
    int scanned = 0;
    while (it.hasNext() && scanned < 250) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        if (fi.size() > 2 * 1024 * 1024) continue;
        ++scanned;
        QFile f(fi.absoluteFilePath());
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray data = f.read(128 * 1024);
            if (QString::fromUtf8(data).contains(needle, Qt::CaseInsensitive))
                matchedNames << fi.fileName();
        }
    }
    if (matchedNames.isEmpty()) {
        m_model->setNameFilters({"__no_match__"});
        m_status->setText(QString("Geen bestandsinhoud gevonden voor '%1'").arg(needle));
    } else {
        m_model->setNameFilters(matchedNames);
        m_status->setText(QString("Inhoudszoekopdracht: %1 bestand(en) bevatten '%2'").arg(matchedNames.size()).arg(needle));
    }
}
