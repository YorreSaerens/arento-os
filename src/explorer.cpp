#include "explorer.h"
#include "icons.h"
#include <QFileSystemModel>
#include <QFileIconProvider>
#include <QListView>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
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
#include <QProcess>

Explorer::Explorer(const QString &startPath, QWidget *parent)
    : QWidget(parent)
    , m_model(new QFileSystemModel(this))
    , m_view(new QListView(this))
    , m_pathEdit(new QLineEdit(this))
    , m_back(new QPushButton("\u2190", this))
    , m_forward(new QPushButton("\u2192", this))
    , m_up(new QPushButton("\u2191", this))
    , m_places(new QListWidget(this))
    , m_status(new QLabel(this))
{
    setWindowTitle("Verkenner");
    resize(960, 600);
    setStyleSheet(
        "Explorer { background: #ffffff; }"
        "QWidget { color: #1a1a1a; }"
        "QLineEdit { background: #ffffff; border: 1px solid #d4d4d4; border-radius: 6px; padding: 6px 12px; font-size: 13px; color: #1a1a1a; }"
        "QLineEdit:focus { border: 1px solid #0067c0; }"
        "QPushButton { background: transparent; border: none; border-radius: 6px; font-size: 17px; padding: 4px 10px; color: #1a1a1a; }"
        "QPushButton:hover { background: rgba(0,0,0,12); }"
        "QPushButton:disabled { color: #a1a1aa; }"
        "QPushButton#cmdBtn { font-size: 13px; padding: 6px 12px; color: #1a1a1a; }"
        "QPushButton#cmdBtn:hover { background: rgba(0,0,0,12); }"
        "QWidget#cmdBar { background: #f9f9f9; border-top: 1px solid #e5e5e5; border-bottom: 1px solid #e5e5e5; }"
        "QSplitter::handle { background: #e5e5e5; width: 1px; }"
        "QListWidget { background: #f3f3f3; border: none; outline: none; padding: 6px; }"
        "QListView { background: #ffffff; border: none; outline: none; padding: 6px; }"
        "QListWidget::item { padding: 8px 12px; border-radius: 6px; font-size: 13px; color: #1a1a1a; }"
        "QListWidget::item:selected, QListView::item:selected { background: #e5f1fb; color: #1a1a1a; border-radius: 6px; }"
        "QListWidget::item:hover:!selected, QListView::item:hover:!selected { background: rgba(0,0,0,8); border-radius: 6px; }"
        "QScrollBar:vertical { background: #f3f3f3; width: 10px; margin: 2px; }"
        "QScrollBar::handle:vertical { background: #c4c4c4; border-radius: 4px; min-height: 28px; }"
        "QScrollBar::handle:vertical:hover { background: #999999; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
        "QScrollBar:horizontal { background: #f3f3f3; height: 10px; margin: 2px; }"
        "QScrollBar::handle:horizontal { background: #c4c4c4; border-radius: 4px; min-width: 28px; }"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0px; }"
        "QLabel { color: #52525b; padding: 6px 14px; font-size: 12px; background: #f3f3f3; border-top: 1px solid #e5e5e5; }");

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

    m_model->setIconProvider(new WinFileIconProvider);
    m_model->setRootPath(QDir::rootPath());
    m_view->setModel(m_model);
    m_view->setViewMode(QListView::IconMode);
    m_view->setResizeMode(QListView::Adjust);
    m_view->setGridSize(QSize(140, 108));
    m_view->setIconSize(QSize(52, 52));
    m_view->setWordWrap(true);
    m_view->setUniformItemSizes(true);
    m_view->setMovement(QListView::Static);
    m_view->setEditTriggers(QAbstractItemView::EditKeyPressed);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);

    struct Place { QString name; QStandardPaths::StandardLocation loc; };
    const Place places[] = {
        {"Start", QStandardPaths::HomeLocation},
        {"Bureaublad", QStandardPaths::DesktopLocation},
        {"Documenten", QStandardPaths::DocumentsLocation},
        {"Downloads", QStandardPaths::DownloadLocation},
        {"Afbeeldingen", QStandardPaths::PicturesLocation},
        {"Muziek", QStandardPaths::MusicLocation},
        {"Video's", QStandardPaths::MoviesLocation},
    };
    for (const auto &p : places) {
        auto *item = new QListWidgetItem(p.name, m_places);
        item->setData(Qt::UserRole, QStandardPaths::writableLocation(p.loc));
    }
    auto *root = new QListWidgetItem("Deze computer (/)", m_places);
    root->setData(Qt::UserRole, QDir::rootPath());
    m_places->setMinimumWidth(150);
    m_places->setMaximumWidth(300);

    auto *top = new QHBoxLayout;
    top->setContentsMargins(10, 8, 10, 8);
    top->setSpacing(4);
    top->addWidget(m_back);
    top->addWidget(m_forward);
    top->addWidget(m_up);
    top->addWidget(m_pathEdit, 1);

    auto *cmdBar = new QWidget(this);
    cmdBar->setObjectName("cmdBar");
    auto *cmdLayout = new QHBoxLayout(cmdBar);
    cmdLayout->setContentsMargins(10, 4, 10, 4);
    cmdLayout->setSpacing(6);
    auto *btnNew = new QPushButton("+ Nieuwe map", cmdBar);
    auto *btnRen = new QPushButton("Naam wijzigen", cmdBar);
    auto *btnDel = new QPushButton("Verwijderen", cmdBar);
    auto *btnView = new QPushButton("Weergave wisselen", cmdBar);
    for (auto *b : {btnNew, btnRen, btnDel, btnView}) {
        b->setObjectName("cmdBtn");
        b->setFocusPolicy(Qt::NoFocus);
    }
    cmdLayout->addWidget(btnNew);
    cmdLayout->addWidget(btnRen);
    cmdLayout->addWidget(btnDel);
    cmdLayout->addStretch();
    cmdLayout->addWidget(btnView);

    connect(btnNew, &QPushButton::clicked, this, &Explorer::newFolder);
    connect(btnRen, &QPushButton::clicked, this, &Explorer::renameSelected);
    connect(btnDel, &QPushButton::clicked, this, &Explorer::deleteSelected);
    connect(btnView, &QPushButton::clicked, this, &Explorer::toggleViewMode);

    auto *split = new QSplitter(this);
    split->setHandleWidth(1);
    split->addWidget(m_places);
    split->addWidget(m_view);
    split->setStretchFactor(1, 1);
    split->setSizes({200, 760});

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(top);
    layout->addWidget(cmdBar);
    layout->addWidget(split, 1);
    layout->addWidget(m_status);

    connect(m_back, &QPushButton::clicked, this, &Explorer::goBack);
    connect(m_forward, &QPushButton::clicked, this, &Explorer::goForward);
    connect(m_up, &QPushButton::clicked, this, &Explorer::goUp);
    connect(m_pathEdit, &QLineEdit::returnPressed, this, [this] {
        navigate(m_pathEdit->text());
    });
    connect(m_places, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) {
        navigate(it->data(Qt::UserRole).toString());
    });
    connect(m_view, &QListView::doubleClicked, this, &Explorer::openItem);
    connect(m_view, &QListView::customContextMenuRequested, this, &Explorer::showContextMenu);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &Explorer::updateStatus);
    connect(m_model, &QFileSystemModel::directoryLoaded, this, &Explorer::updateStatus);

    navigate(startPath.isEmpty() ? QDir::homePath() : startPath);
}

void Explorer::navigate(const QString &path, bool addToHistory)
{
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isDir()) {
        m_pathEdit->setText(m_pos >= 0 ? m_history.at(m_pos) : QDir::homePath());
        return;
    }
    const QString p = fi.canonicalFilePath();
    if (addToHistory) {
        while (m_history.size() > m_pos + 1)
            m_history.removeLast();
        m_history << p;
        m_pos = m_history.size() - 1;
    }
    m_view->setRootIndex(m_model->index(p));
    m_pathEdit->setText(p);
    const QString name = QFileInfo(p).fileName();
    setWindowTitle(name.isEmpty() ? "Verkenner" : QString("Verkenner — %1").arg(name));
    updateButtons();
    updateStatus();
}

void Explorer::toggleViewMode()
{
    if (m_view->viewMode() == QListView::IconMode) {
        m_view->setViewMode(QListView::ListMode);
        m_view->setGridSize(QSize());
        m_view->setIconSize(QSize(22, 22));
    } else {
        m_view->setViewMode(QListView::IconMode);
        m_view->setGridSize(QSize(140, 108));
        m_view->setIconSize(QSize(52, 52));
    }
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

void Explorer::goBack()
{
    if (m_pos > 0) { --m_pos; navigate(m_history.at(m_pos), false); }
}

void Explorer::goForward()
{
    if (m_pos + 1 < m_history.size()) { ++m_pos; navigate(m_history.at(m_pos), false); }
}

void Explorer::goUp()
{
    QDir d(m_pathEdit->text());
    if (d.cdUp())
        navigate(d.absolutePath());
}

void Explorer::updateButtons()
{
    m_back->setEnabled(m_pos > 0);
    m_forward->setEnabled(m_pos + 1 < m_history.size());
    m_up->setEnabled(m_pathEdit->text() != QDir::rootPath());
}

void Explorer::openItem(const QModelIndex &index)
{
    const QString path = m_model->filePath(index);
    if (m_model->isDir(index)) {
        navigate(path);
        return;
    }
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "exe") {
        QProcess::startDetached("wine", {path});
    } else if (ext == "msi") {
        QProcess::startDetached("wine", {"msiexec", "/i", path});
    } else {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }
}

void Explorer::showContextMenu(const QPoint &pos)
{
    QMenu menu(this);
    const QModelIndex idx = m_view->indexAt(pos);
    if (idx.isValid()) {
        menu.addAction("Openen", this, [this, idx] { openItem(idx); });
        menu.addAction("Naam wijzigen", this, &Explorer::renameSelected);
        menu.addAction("Verwijderen", this, &Explorer::deleteSelected);
        menu.addSeparator();
    }
    menu.addAction("Nieuwe map", this, &Explorer::newFolder);
    menu.exec(m_view->viewport()->mapToGlobal(pos));
}

void Explorer::newFolder()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Nieuwe map", "Naam:",
                                               QLineEdit::Normal, "Nieuwe map", &ok);
    if (ok && !name.isEmpty())
        QDir(m_pathEdit->text()).mkdir(name);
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
    if (sel.isEmpty())
        return;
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
