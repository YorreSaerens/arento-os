#include "photogallery.h"
#include "asynctask.h"
#include "icons.h"
#include "theme.h"
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

namespace {
constexpr int kThumb = 156;
constexpr int kPathRole = Qt::UserRole;
constexpr int kLoadedRole = Qt::UserRole + 1;

const QStringList &kinds()
{
    static const QStringList list{"*.png", "*.jpg", "*.jpeg", "*.webp", "*.bmp", "*.gif"};
    return list;
}
} // namespace

PhotoGallery::Library PhotoGallery::scan(const QString &root, int most)
{
    Library lib;
    QDirIterator it(root, kinds(), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext() && lib.photos.size() < most) {
        it.next();
        lib.photos << Photo{it.filePath(), it.fileInfo().lastModified()};
    }
    std::sort(lib.photos.begin(), lib.photos.end(), [](const Photo &a, const Photo &b) {
        return a.taken != b.taken ? a.taken > b.taken : a.path < b.path;
    });
    lib.albums = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    return lib;
}

PhotoGallery::PhotoGallery(QWidget *parent)
    : QWidget(parent)
    , m_root(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation))
{
    setObjectName("photoGallery");
    setAttribute(Qt::WA_StyledBackground, true);
    auto *hl = new QHBoxLayout(this);
    hl->setContentsMargins(0, 0, 0, 0);
    hl->setSpacing(0);

    auto *side = new QWidget(this);
    side->setFixedWidth(210);
    auto *sl = new QVBoxLayout(side);
    sl->setContentsMargins(6, 8, 6, 10);
    m_nav = new QListWidget(side);
    m_nav->setObjectName("galleryNav");
    m_nav->setAccessibleName("Galerij en albums");
    m_nav->setIconSize(QSize(18, 18));
    auto *newAlbum = new QPushButton("Nieuw album", side);
    newAlbum->setObjectName("galleryNew");
    sl->addWidget(m_nav, 1);
    sl->addWidget(newAlbum);
    auto *open = new QPushButton("Bestand openen", side);
    open->setObjectName("galleryNew");
    sl->addWidget(open);
    connect(open, &QPushButton::clicked, this, &PhotoGallery::openRequested);

    auto *main = new QWidget(this);
    auto *ml = new QVBoxLayout(main);
    ml->setContentsMargins(20, 14, 12, 8);
    ml->setSpacing(8);
    auto *head = new QHBoxLayout;
    m_title = new QLabel(main);
    m_title->setObjectName("galleryTitle");
    m_count = new QLabel(main);
    m_count->setObjectName("galleryCount");
    head->addWidget(m_title);
    head->addWidget(m_count, 1, Qt::AlignBottom);
    ml->addLayout(head);
    m_grid = new QListWidget(main);
    m_grid->setObjectName("galleryGrid");
    m_grid->setAccessibleName("Foto's");
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setUniformItemSizes(true);
    m_grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_grid->setIconSize(QSize(kThumb, kThumb));
    m_grid->setGridSize(QSize(kThumb + 12, kThumb + 12));
    m_grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_grid->setContextMenuPolicy(Qt::CustomContextMenu);
    ml->addWidget(m_grid, 1);
    hl->addWidget(side);
    hl->addWidget(main, 1);

    connect(newAlbum, &QPushButton::clicked, this, &PhotoGallery::createAlbum);
    connect(m_nav, &QListWidget::currentRowChanged, this, [this] { showSelection(); });
    connect(m_grid, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) { emit photoChosen(item->data(kPathRole).toString()); });
    connect(m_grid->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { loadVisible(); });
    connect(m_grid->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this] { loadVisible(); });
    connect(m_grid, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QListWidgetItem *item = m_grid->itemAt(pos);
        if (!item)
            return;
        QStringList paths;
        for (const QListWidgetItem *one : m_grid->selectedItems())
            paths << one->data(kPathRole).toString();
        QMenu menu(this);
        connect(menu.addAction("Openen"), &QAction::triggered, this, [this, item] { emit photoChosen(item->data(kPathRole).toString()); });
        QMenu *albums = menu.addMenu("Kopiëren naar album");
        for (const QString &album : std::as_const(m_library.albums))
            connect(albums->addAction(QString(album).replace('&', "&&")), &QAction::triggered, this, [this, paths, album] { copyToAlbum(paths, album); });
        albums->setEnabled(!m_library.albums.isEmpty());
        menu.exec(m_grid->viewport()->mapToGlobal(pos));
    });
}

void PhotoGallery::refresh()
{
    const int scan = ++m_scan;
    if (m_library.photos.isEmpty()) {
        m_title->setText("Alle foto's");
        m_count->setText("Zoeken naar foto's...");
    }
    AsyncTask::run(this, [root = m_root] { return PhotoGallery::scan(root); }, [this, scan](const Library &lib) {
        if (scan != m_scan)
            return;
        m_library = lib;
        const QString before = m_nav->currentItem() ? m_nav->currentItem()->data(kPathRole).toString() : QString();
        {
            const QSignalBlocker block(m_nav);
            m_nav->clear();
            const QColor ink = m_nav->palette().color(QPalette::Text);
            const auto add = [this, ink](const QString &text, const QString &key, const char *icon) {
                auto *item = new QListWidgetItem(WinIcons::fluentGlyph(QString::fromLatin1(icon), 18, ink), text, m_nav);
                item->setData(kPathRole, key);
                item->setSizeHint(QSize(100, 36));
            };
            add("Alle foto's", "", "gallery");
            add("Favorieten", "*", "star");
            for (const QString &album : lib.albums)
                add(album, album, "folder");
            int row = 0;
            for (int i = 0; i < m_nav->count(); ++i)
                if (m_nav->item(i)->data(kPathRole).toString() == before)
                    row = i;
            m_nav->setCurrentRow(row);
        }
        showSelection();
    });
}

void PhotoGallery::showSelection()
{
    const QListWidgetItem *nav = m_nav->currentItem();
    if (!nav)
        return;
    const QString key = nav->data(kPathRole).toString();
    const QString folder = QDir(m_root).filePath(key) + '/';
    const QStringList favs = QSettings("Arento", "ArentoOS").value("photos/favorites").toStringList();
    m_grid->clear();
    QStringList paths;
    for (const Photo &p : std::as_const(m_library.photos))
        if (key.isEmpty() || (key == "*" ? favs.contains(p.path) : p.path.startsWith(folder)))
            paths << p.path;
    if (key == "*") // favourites outside Afbeeldingen count as well
        for (const QString &f : favs)
            if (!paths.contains(f) && QFileInfo::exists(f))
                paths << f;
    QPixmap empty(kThumb, kThumb);
    empty.fill(QColor(128, 128, 128, 40));
    const QIcon waiting(empty);
    for (const QString &path : std::as_const(paths)) {
        auto *item = new QListWidgetItem(waiting, QString(), m_grid);
        item->setData(kPathRole, path);
        item->setToolTip(QFileInfo(path).fileName());
        item->setData(Qt::AccessibleTextRole, item->toolTip());
    }
    m_title->setText(nav->text());
    m_count->setText(paths.size() == 1 ? QString("1 foto") : !paths.isEmpty() ? QString("%1 foto's").arg(paths.size())
                     : key == "*" ? QString("Klik bij een foto op het hart om die hier te bewaren")
                                  : QString("Nog geen foto's in de map Afbeeldingen"));
    QTimer::singleShot(0, this, [this] { loadVisible(); });
}

void PhotoGallery::loadVisible()
{
    if (!isVisible() || m_grid->count() == 0)
        return;
    // Only what is on screen and one page further: a library can hold thousands of pictures
    const QRect area = m_grid->viewport()->rect().adjusted(0, -kThumb, 0, m_grid->viewport()->height());
    const int perRow = qMax(1, m_grid->viewport()->width() / m_grid->gridSize().width());
    const int first = qMax(0, m_grid->verticalScrollBar()->value() / m_grid->gridSize().height() - 1) * perRow;
    for (int i = first; i < m_grid->count(); ++i) {
        QListWidgetItem *item = m_grid->item(i);
        if (m_grid->visualItemRect(item).top() > area.bottom())
            break;
        if (item->data(kLoadedRole).toBool())
            continue;
        item->setData(kLoadedRole, true);
        const QString path = item->data(kPathRole).toString();
        AsyncTask::run(m_grid, [path] {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            const QSize size = reader.size();
            if (size.isValid())
                reader.setScaledSize(size.scaled(kThumb * 2, kThumb * 2, Qt::KeepAspectRatioByExpanding));
            const QImage image = reader.read().scaled(kThumb, kThumb, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            if (image.isNull())
                return QImage();
            QImage tile(kThumb, kThumb, QImage::Format_ARGB32_Premultiplied);
            tile.fill(Qt::transparent);
            QPainter p(&tile);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            QBrush brush(image);
            brush.setTransform(QTransform::fromTranslate((kThumb - image.width()) / 2.0, (kThumb - image.height()) / 2.0));
            p.setBrush(brush);
            p.drawRoundedRect(QRectF(0, 0, kThumb, kThumb), 6, 6);
            return tile;
        }, [this, i, path](const QImage &tile) {
            QListWidgetItem *target = m_grid->item(i); // the list may show another album by now
            if (target && !tile.isNull() && target->data(kPathRole).toString() == path)
                target->setIcon(QIcon(QPixmap::fromImage(tile)));
        });
    }
}

void PhotoGallery::createAlbum()
{
    const QString name = QInputDialog::getText(this, "Nieuw album", "Naam van het album:").trimmed();
    if (name.isEmpty())
        return;
    if (name.contains('/') || name.startsWith('.') || !QDir(m_root).mkpath(name)) {
        m_count->setText("Deze naam kan niet worden gebruikt");
        return;
    }
    refresh();
}

void PhotoGallery::copyToAlbum(const QStringList &paths, const QString &album)
{
    const QString folder = QDir(m_root).filePath(album);
    AsyncTask::run(this, [paths, folder] {
        int failed = 0;
        for (const QString &path : paths) {
            const QFileInfo info(path);
            if (info.absolutePath() == folder)
                continue;
            QString target = folder + '/' + info.fileName();
            for (int n = 2; QFileInfo::exists(target); ++n)
                target = QString("%1/%2 (%3).%4").arg(folder, info.completeBaseName()).arg(n).arg(info.suffix());
            if (!QFile::copy(path, target))
                ++failed;
        }
        return failed;
    }, [this](int failed) {
        refresh();
        if (failed > 0)
            m_count->setText(QString("%1 foto's konden niet worden gekopieerd").arg(failed));
    });
}

void PhotoGallery::setDarkTheme(bool dark)
{
    const auto t = ArentoTheme::tokens(dark);
    const QString hover = dark ? "rgba(255,255,255,20)" : "rgba(0,0,0,12)";
    setStyleSheet(QString(
        "QWidget#photoGallery { background: %1; } QLabel { background: transparent; }"
        "QLabel#galleryTitle { color: %2; font-size: 24px; font-weight: 600; }"
        "QLabel#galleryCount { color: %3; font-size: 13px; padding: 0 0 4px 10px; }"
        "QListWidget { background: transparent; color: %2; border: none; outline: none; font-size: 14px; }"
        "QListWidget#galleryNav::item { border-radius: 4px; padding: 0 8px; }"
        "QListWidget::item:hover { background: %4; } QListWidget::item:selected { background: %4; color: %2; }"
        "QListWidget#galleryGrid::item { border-radius: 8px; border: 2px solid transparent; }"
        "QListWidget#galleryGrid::item:selected { border: 2px solid %5; }"
        "QPushButton#galleryNew { background: %6; color: %2; border: 1px solid %7; border-radius: 4px; padding: 6px 12px; font-size: 14px; }"
        "QPushButton#galleryNew:hover { background: %4; }")
        .arg(dark ? "#202020" : "#f3f3f3", t.textPrimary.name(), dark ? "#cfcfcf" : "#5f5f5f", hover, t.accent.name(),
             dark ? "#2d2d2d" : "#fbfbfb", dark ? "#3a3a3a" : "#dcdcdc"));
    const QColor ink = t.textPrimary;
    for (int i = 0; i < m_nav->count(); ++i)
        m_nav->item(i)->setIcon(WinIcons::fluentGlyph(i == 0 ? "gallery" : i == 1 ? "star" : "folder", 18, ink));
}
