#include "explorer.h"
#include "icons.h"
#include <QFileSystemModel>
#include <QFileIconProvider>
#include <QListView>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QTabBar>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QSplitter>
#include <QMenu>
#include <QInputDialog>
#include <QMessageBox>
#include <QDesktopServices>
#include <QUrl>
#include <QDir>
#include <QStandardPaths>
#include <QFileInfo>
#include <QDateTime>
#include <QProcess>

namespace {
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
        return info.isDir() ? WinIcons::folder(52) : WinIcons::fileDoc(52);
    }
};
} // namespace

Explorer::Explorer(const QString &startPath, QWidget *parent)
    : QWidget(parent)
    , m_tabs(new QTabBar(this))
    , m_model(new QFileSystemModel(this))
    , m_view(new QListView(this))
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
    resize(1040, 640);
    setStyleSheet(
        "Explorer { background: #ffffff; }"
        "QWidget { color: #1a1a1a; }"
        "QWidget#tabStrip { background: #e8edf2; border-bottom: 1px solid #d4d8de; }"
        "QTabBar::tab { background: transparent; color: #3f3f46; padding: 7px 14px; margin-top: 4px; margin-left: 4px; border-top-left-radius: 7px; border-top-right-radius: 7px; font-size: 12px; min-width: 110px; }"
        "QTabBar::tab:selected { background: #f8f9fb; color: #1a1a1a; font-weight: bold; }"
        "QTabBar::tab:hover:!selected { background: rgba(255,255,255,120); }"
        "QWidget#navBar { background: #f8f9fb; border-bottom: 1px solid #e5e7eb; }"
        "QLineEdit { background: #ffffff; border: 1px solid #d4d4d8; border-radius: 6px; padding: 5px 10px; font-size: 12px; color: #1a1a1a; }"
        "QLineEdit:focus { border: 1px solid #0067c0; }"
        "QPushButton { background: transparent; border: none; border-radius: 5px; font-size: 15px; padding: 4px 8px; color: #1a1a1a; }"
        "QPushButton:hover { background: rgba(0,0,0,10); }"
        "QPushButton:disabled { color: #a1a1aa; }"
        "QWidget#cmdBar { background: #f8f9fb; border-bottom: 1px solid #e5e7eb; }"
        "QPushButton#cmdBtn { font-size: 12px; padding: 6px 10px; color: #1a1a1a; }"
        "QPushButton#cmdBtn:hover { background: rgba(0,0,0,10); }"
        "QSplitter::handle { background: #e5e7eb; width: 1px; }"
        "QListWidget { background: #f5f6f8; border: none; outline: none; padding: 6px; }"
        "QListWidget::item { padding: 7px 10px; border-radius: 6px; font-size: 12px; color: #1a1a1a; }"
        "QListWidget::item:selected { background: #e1e8f0; font-weight: bold; }"
        "QListWidget::item:hover:!selected { background: rgba(0,0,0,8); }"
        "QListView { background: #ffffff; border: none; outline: none; padding: 8px; }"
        "QListView::item:selected { background: #e5f1fb; color: #1a1a1a; border-radius: 6px; }"
        "QListView::item:hover:!selected { background: rgba(0,0,0,7); border-radius: 6px; }"
        "QWidget#detailsPane { background: #f8f9fb; border-left: 1px solid #e5e7eb; }"
        "QScrollBar:vertical { background: #f5f6f8; width: 8px; margin: 2px; }"
        "QScrollBar::handle:vertical { background: #c4c4cc; border-radius: 4px; min-height: 28px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
        "QLabel#statusBar { color: #52525b; padding: 5px 14px; font-size: 11px; background: #f5f6f8; border-top: 1px solid #e5e7eb; }");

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

    // 2. Navigation + Breadcrumb Address + Live Search bar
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
    m_searchEdit->setFixedWidth(220);
    m_searchEdit->setPlaceholderText("Zoeken in map...");
    nl->addWidget(m_back);
    nl->addWidget(m_forward);
    nl->addWidget(m_up);
    nl->addWidget(m_refresh);
    nl->addSpacing(4);
    nl->addWidget(m_pathEdit, 1);
    nl->addSpacing(6);
    nl->addWidget(m_searchEdit);

    // 3. Full Windows 11 Command Bar (+ Nieuw ⌄ | ✂ ❐ 📋 A| 🗑 | Sorteren ⌄ Weergeven ⌄ | Details)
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
    auto *btnCut = makeCmd("\u2702", "Knippen");
    auto *btnCopy = makeCmd("\u2750", "Kopiëren");
    auto *btnPaste = makeCmd("\U0001F4CB", "Plakken");
    auto *btnRen = makeCmd("A|", "Naam wijzigen");
    auto *btnShare = makeCmd("\u21AA", "Delen (pad kopiëren)");
    auto *btnDel = makeCmd("\U0001F5D1", "Verwijderen");
    auto *btnSort = makeCmd("\u21C5 Sorteren \u2304", "Sorteren");
    auto *btnView = makeCmd("\u2261 Weergeven \u2304", "Weergave");
    auto *btnFilter = makeCmd("\u25BD Filter \u2304", "Filteren op type");
    auto *btnMore = makeCmd("\u2022\u2022\u2022", "Meer opties");
    auto *btnDetails = makeCmd("\u25AD Details", "Detailvenster tonen/verbergen");

    cl->addWidget(btnNew);
    cl->addWidget(btnCut);
    cl->addWidget(btnCopy);
    cl->addWidget(btnPaste);
    cl->addWidget(btnRen);
    cl->addWidget(btnShare);
    cl->addWidget(btnDel);
    cl->addSpacing(8);
    cl->addWidget(btnSort);
    cl->addWidget(btnView);
    cl->addWidget(btnFilter);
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
    connect(btnShare, &QPushButton::clicked, this, [this] { copySelected(false); });
    connect(btnDel, &QPushButton::clicked, this, &Explorer::deleteSelected);
    connect(btnFilter, &QPushButton::clicked, this, [this, btnFilter] {
        QMenu m(this);
        m.addAction("Alle bestanden", this, [this] { m_model->setNameFilters({}); });
        m.addAction("Afbeeldingen (*.png, *.jpg)", this, [this] { m_model->setNameFilters({"*.png", "*.jpg", "*.jpeg", "*.webp"}); });
        m.addAction("Documenten (*.txt, *.md, *.pdf)", this, [this] { m_model->setNameFilters({"*.txt", "*.md", "*.pdf"}); });
        m.exec(btnFilter->mapToGlobal(QPoint(0, btnFilter->height())));
    });
    connect(btnMore, &QPushButton::clicked, this, [this, btnMore] {
        QMenu m(this);
        m.addAction("Alles selecteren", m_view, &QListView::selectAll);
        m.addAction("Verborgen bestanden aan/uit", this, [this] {
            const auto f = m_model->filter();
            m_model->setFilter((f & QDir::Hidden) ? (QDir::AllEntries | QDir::NoDotAndDotDot)
                                                  : (QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot));
        });
        m.exec(btnMore->mapToGlobal(QPoint(0, btnMore->height())));
    });
    connect(btnSort, &QPushButton::clicked, this, [this, btnSort] {
        QMenu m(this);
        m.addAction("Naam (A-Z)", this, [this] { m_model->sort(0, Qt::AscendingOrder); });
        m.addAction("Naam (Z-A)", this, [this] { m_model->sort(0, Qt::DescendingOrder); });
        m.addAction("Grootte", this, [this] { m_model->sort(1, Qt::DescendingOrder); });
        m.addAction("Gewijzigd op", this, [this] { m_model->sort(3, Qt::DescendingOrder); });
        m.exec(btnSort->mapToGlobal(QPoint(0, btnSort->height())));
    });
    connect(btnView, &QPushButton::clicked, this, [this, btnView] {
        QMenu m(this);
        m.addAction("Grote pictogrammen", this, [this] { setViewMode(0); });
        m.addAction("Normale pictogrammen", this, [this] { setViewMode(1); });
        m.addAction("Lijst", this, [this] { setViewMode(2); });
        m.exec(btnView->mapToGlobal(QPoint(0, btnView->height())));
    });
    connect(btnDetails, &QPushButton::clicked, this, &Explorer::toggleDetailsPane);

    // 4. File model & view
    m_iconProvider = std::make_unique<WinFileIconProvider>();
    m_model->setIconProvider(m_iconProvider.get());
    m_model->setRootPath(QDir::rootPath());
    m_model->setNameFilterDisables(false);
    m_view->setModel(m_model);
    m_view->setViewMode(QListView::IconMode);
    m_view->setResizeMode(QListView::Adjust);
    m_view->setGridSize(QSize(128, 100));
    m_view->setIconSize(QSize(48, 48));
    m_view->setWordWrap(true);
    m_view->setUniformItemSizes(true);
    m_view->setMovement(QListView::Static);
    m_view->setEditTriggers(QAbstractItemView::EditKeyPressed);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);

    // 5. Left Navigation Sidebar (Thuis, Galerie, Deze pc + folders, Lokale schijf, Netwerk)
    auto addPlace = [&](const QString &name, const QIcon &ic, const QString &path) {
        auto *it = new QListWidgetItem(ic, name, m_places);
        it->setData(Qt::UserRole, path);
    };
    addPlace("Thuis", WinIcons::folder(18), QDir::homePath());
    addPlace("Galerie", WinIcons::folder(18), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
    addPlace("Bureaublad", WinIcons::folder(18), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    addPlace("Documenten", WinIcons::folder(18), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    addPlace("Downloads", WinIcons::folder(18), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    addPlace("Muziek", WinIcons::folder(18), QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
    addPlace("Video's", WinIcons::folder(18), QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
    addPlace("Deze pc", WinIcons::thisPc(18), QDir::rootPath());
    addPlace("Lokale schijf (/)", WinIcons::thisPc(18), QDir::rootPath());
    addPlace("Prullenbak", WinIcons::trash(18), QDir::homePath() + "/.local/share/Trash/files");
    m_places->setMinimumWidth(180);
    m_places->setMaximumWidth(260);

    // 6. Right Details Pane (Windows 11 Details sidebar)
    m_detailsPane->setObjectName("detailsPane");
    m_detailsPane->setFixedWidth(230);
    auto *dl = new QVBoxLayout(m_detailsPane);
    dl->setContentsMargins(16, 20, 16, 16);
    dl->setSpacing(10);
    m_detIcon->setAlignment(Qt::AlignCenter);
    m_detTitle->setWordWrap(true);
    m_detTitle->setAlignment(Qt::AlignCenter);
    m_detTitle->setStyleSheet("font-size: 13px; font-weight: bold; color: #1a1a1a;");
    m_detMeta->setWordWrap(true);
    m_detMeta->setStyleSheet("font-size: 11px; color: #52525b;");
    dl->addWidget(m_detIcon);
    dl->addWidget(m_detTitle);
    dl->addWidget(m_detMeta);
    dl->addStretch();
    m_detailsPane->hide();

    // Right center container with Windows 11 Thuis pill bar (Recente / Favorieten / Gedeeld)
    auto *centerWrap = new QWidget(this);
    auto *cwl = new QVBoxLayout(centerWrap);
    cwl->setContentsMargins(0, 0, 0, 0);
    cwl->setSpacing(0);

    m_homePills = new QWidget(centerWrap);
    m_homePills->setStyleSheet("background: #ffffff; border-bottom: 1px solid #f0f0f4;");
    auto *hpl = new QHBoxLayout(m_homePills);
    hpl->setContentsMargins(16, 10, 16, 8);
    hpl->setSpacing(8);
    auto makePill = [&](const QString &txt, bool active) {
        auto *b = new QPushButton(txt, m_homePills);
        b->setFocusPolicy(Qt::NoFocus);
        b->setStyleSheet(active
            ? "QPushButton { background: #0067c0; color: white; border: none; border-radius: 14px; padding: 5px 14px; font-size: 12px; font-weight: bold; }"
            : "QPushButton { background: #f3f3f6; color: #1a1a1a; border: 1px solid #e2e2e6; border-radius: 14px; padding: 5px 14px; font-size: 12px; }"
              "QPushButton:hover { background: #e8e8ee; }");
        return b;
    };
    auto *pRec = makePill("Recente", true);
    auto *pFav = makePill("Favorieten", false);
    auto *pShr = makePill("Gedeeld", false);
    connect(pRec, &QPushButton::clicked, this, [this] { m_model->sort(3, Qt::DescendingOrder); });
    connect(pFav, &QPushButton::clicked, this, [this] { m_model->sort(0, Qt::AscendingOrder); });
    connect(pShr, &QPushButton::clicked, this, [this] { navigate(QDir::homePath()); });
    hpl->addWidget(pRec);
    hpl->addWidget(pFav);
    hpl->addWidget(pShr);
    hpl->addStretch();
    cwl->addWidget(m_homePills);
    cwl->addWidget(m_view, 1);

    auto *split = new QSplitter(this);
    split->setHandleWidth(1);
    split->addWidget(m_places);
    split->addWidget(centerWrap);
    split->addWidget(m_detailsPane);
    split->setStretchFactor(1, 1);
    split->setSizes({200, 840, 230});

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
    connect(m_pathEdit, &QLineEdit::returnPressed, this, [this] { navigate(m_pathEdit->text()); });
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
        const QString q = t.trimmed();
        m_model->setNameFilters(q.isEmpty() ? QStringList() : QStringList{QString("*%1*").arg(q)});
    });
    connect(m_places, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) {
        const QString p = it->data(Qt::UserRole).toString();
        QDir().mkpath(p);
        navigate(p);
    });
    connect(m_view, &QListView::doubleClicked, this, &Explorer::openItem);
    connect(m_view, &QListView::customContextMenuRequested, this, &Explorer::showContextMenu);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        updateStatus();
        updateDetailsPane();
    });
    connect(m_model, &QFileSystemModel::directoryLoaded, this, &Explorer::updateStatus);

    addTab(startPath.isEmpty() ? QDir::homePath() : startPath);
}

Explorer::~Explorer() = default;

void Explorer::addTab(const QString &path)
{
    TabState st;
    m_tabStates << st;
    const int idx = m_tabs->addTab(WinIcons::folder(16), "Thuis");
    auto *closeBtn = new QPushButton("\u2715", m_tabs);
    closeBtn->setFixedSize(18, 18);
    closeBtn->setFocusPolicy(Qt::NoFocus);
    closeBtn->setStyleSheet("QPushButton { color: #52525b; background: transparent; border: none; border-radius: 4px; font-size: 10px; padding: 0; }"
                            "QPushButton:hover { background: rgba(0,0,0,16); color: #1a1a1a; }");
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
    if (m_tabs->count() <= 1)
        return;
    m_tabStates.removeAt(index);
    m_tabs->removeTab(index);
}

void Explorer::navigate(const QString &path, bool addToHistory)
{
    const QFileInfo fi(path);
    const int ti = m_tabs->currentIndex();
    if (ti < 0 || ti >= m_tabStates.size())
        return;
    auto &st = m_tabStates[ti];
    if (!fi.exists() || !fi.isDir()) {
        m_pathEdit->setText(st.pos >= 0 ? st.history.at(st.pos) : QDir::homePath());
        return;
    }
    const QString p = fi.canonicalFilePath();
    if (addToHistory) {
        while (st.history.size() > st.pos + 1)
            st.history.removeLast();
        st.history << p;
        st.pos = st.history.size() - 1;
    }
    m_view->setRootIndex(m_model->index(p));
    m_pathEdit->setText(p);
    const bool isHome = (p == QDir::homePath());
    if (m_homePills)
        m_homePills->setVisible(isHome);
    const QString name = isHome ? "Thuis" : (QFileInfo(p).fileName().isEmpty() ? "Deze pc" : QFileInfo(p).fileName());
    m_tabs->setTabText(ti, name);
    m_searchEdit->setPlaceholderText(QString("Zoeken in %1").arg(name));
    setWindowTitle(QString("%1 — Verkenner").arg(name));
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
    QDir d(m_pathEdit->text());
    if (d.cdUp())
        navigate(d.absolutePath());
}

void Explorer::refreshView()
{
    navigate(m_pathEdit->text(), false);
}

void Explorer::updateButtons()
{
    const int ti = m_tabs->currentIndex();
    const bool valid = (ti >= 0 && ti < m_tabStates.size());
    m_back->setEnabled(valid && m_tabStates[ti].pos > 0);
    m_forward->setEnabled(valid && m_tabStates[ti].pos + 1 < m_tabStates[ti].history.size());
    m_up->setEnabled(m_pathEdit->text() != QDir::rootPath());
}

void Explorer::setViewMode(int mode)
{
    if (mode == 0) {
        m_view->setViewMode(QListView::IconMode);
        m_view->setGridSize(QSize(150, 120));
        m_view->setIconSize(QSize(64, 64));
    } else if (mode == 1) {
        m_view->setViewMode(QListView::IconMode);
        m_view->setGridSize(QSize(128, 100));
        m_view->setIconSize(QSize(48, 48));
    } else {
        m_view->setViewMode(QListView::ListMode);
        m_view->setGridSize(QSize());
        m_view->setIconSize(QSize(20, 20));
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
    const auto sel = m_view->selectionModel()->selectedIndexes();
    if (sel.isEmpty()) {
        m_detIcon->setPixmap(WinIcons::folder(64).pixmap(64, 64));
        m_detTitle->setText(QFileInfo(m_pathEdit->text()).fileName());
        m_detMeta->setText(QString("Pad: %1").arg(m_pathEdit->text()));
        return;
    }
    const QFileInfo fi(m_model->filePath(sel.first()));
    m_detIcon->setPixmap((fi.isDir() ? WinIcons::folder(64) : WinIcons::fileDoc(64)).pixmap(64, 64));
    m_detTitle->setText(fi.fileName());
    const QString sz = fi.isDir() ? "Map" : QString("%1 KB").arg(qMax<qint64>(1, fi.size() / 1024));
    m_detMeta->setText(QString("Type: %1\nGewijzigd: %2\nPad: %3")
        .arg(sz, fi.lastModified().toString("dd-MM-yyyy HH:mm"), fi.absolutePath()));
}

void Explorer::updateStatus()
{
    const int total = m_model->rowCount(m_view->rootIndex());
    const int sel = m_view->selectionModel()->selectedIndexes().size();
    if (sel > 0)
        m_status->setText(QString("%1 items   |   %2 geselecteerd").arg(total).arg(sel));
    else
        m_status->setText(QString("%1 items").arg(total));
}

void Explorer::openItem(const QModelIndex &index)
{
    const QString path = m_model->filePath(index);
    if (m_model->isDir(index)) {
        navigate(path);
        return;
    }
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "exe")
        QProcess::startDetached("wine", {path});
    else if (ext == "msi")
        QProcess::startDetached("wine", {"msiexec", "/i", path});
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void Explorer::showContextMenu(const QPoint &pos)
{
    QMenu menu(this);
    const QModelIndex idx = m_view->indexAt(pos);
    if (idx.isValid()) {
        menu.addAction("Openen", this, [this, idx] { openItem(idx); });
        menu.addAction("Knippen", this, [this] { copySelected(true); });
        menu.addAction("Kopiëren", this, [this] { copySelected(false); });
        menu.addAction("Naam wijzigen", this, &Explorer::renameSelected);
        menu.addAction("Verwijderen", this, &Explorer::deleteSelected);
        menu.addSeparator();
    }
    if (!m_clipPaths.isEmpty())
        menu.addAction("Plakken", this, &Explorer::pasteClipboard);
    menu.addAction("Nieuwe map", this, &Explorer::newFolder);
    menu.addAction("Nieuw tekstdocument", this, &Explorer::newTextFile);
    menu.exec(m_view->viewport()->mapToGlobal(pos));
}

void Explorer::newFolder()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Nieuwe map", "Naam:", QLineEdit::Normal, "Nieuwe map", &ok);
    if (ok && !name.isEmpty())
        QDir(m_pathEdit->text()).mkdir(name);
}

void Explorer::newTextFile()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Nieuw tekstdocument", "Naam:", QLineEdit::Normal, "Nieuw document.txt", &ok);
    if (ok && !name.isEmpty()) {
        QFile f(QDir(m_pathEdit->text()).filePath(name));
        if (f.open(QIODevice::WriteOnly)) f.close();
    }
}

void Explorer::copySelected(bool cut)
{
    m_clipPaths.clear();
    m_clipCut = cut;
    for (const QModelIndex &i : m_view->selectionModel()->selectedIndexes())
        m_clipPaths << m_model->filePath(i);
}

void Explorer::pasteClipboard()
{
    const QString dstDir = m_pathEdit->text();
    for (const QString &src : m_clipPaths) {
        const QString dst = QDir(dstDir).filePath(QFileInfo(src).fileName());
        if (m_clipCut) QFile::rename(src, dst);
        else QFile::copy(src, dst);
    }
    if (m_clipCut) m_clipPaths.clear();
    refreshView();
}

void Explorer::renameSelected()
{
    const QModelIndex idx = m_view->currentIndex();
    if (idx.isValid())
        m_view->edit(idx);
}

void Explorer::deleteSelected()
{
    const auto sel = m_view->selectionModel()->selectedIndexes();
    if (sel.isEmpty()) return;
    if (QMessageBox::question(this, "Verwijderen",
            QString("Weet je zeker dat je %1 item(s) wilt verwijderen?").arg(sel.size()))
        != QMessageBox::Yes)
        return;
    for (const QModelIndex &i : sel) {
        const QString path = m_model->filePath(i);
        if (!QFile::moveToTrash(path)) {
            if (m_model->isDir(i)) QDir(path).removeRecursively();
            else QFile::remove(path);
        }
    }
}
