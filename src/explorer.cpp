#include "explorer.h"
#include "uitranslate.h"
#include "appprocess.h"
#include "contextmenu.h"
#include "explorerextras.h"
#include "appextras.h"
#include "systemtools.h"
#include "shellipc.h"
#include "proapps3.h"
#include "settingspro.h"
#include "hardwarepro.h"
#include "sysbackends.h"
#include "pluginapi.h"
#include <QListWidget>
#include "icons.h"
#include "appindex.h"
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
#include <utility>
#include <QFileIconProvider>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QThread>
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
#include <QFrame>
#include <QToolButton>
#include <QStyledItemDelegate>
#include <QShowEvent>
#include <QShortcut>
#include <QFocusEvent>
#include "winwindow.h"
#include <QMenu>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QProgressBar>
#include <QInputDialog>
#include <QMessageBox>
#include <QDesktopServices>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QUrl>
#include <QDir>
#include <QStandardPaths>
#include <QCursor>
#include <QGuiApplication>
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
#include "asynctask.h"
#include "winparity.h"
#include "folderlook.h"
#include "newfile.h"
#include <QColorDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCompleter>
#include <QStringListModel>
#include <QImageIOHandler>
#include <QSet>
#include <QEventLoopLocker>
#include <QCache>
#include <QMutex>
#include <QMutexLocker>
#include <QMimeData>
#include <QMimeDatabase>
#include <QDrag>
#include <QDropEvent>
#include <QTimer>
#include <QFileDialog>
#include <QHash>
#include <functional>
#include <algorithm>
#include "fluentfont.h"

namespace {
const QString kThisPcUri = QStringLiteral("thispc://");
const QString kGalleryUri = QStringLiteral("gallery://");
const QString kNetworkUri = QStringLiteral("network://");
const QString kTagUriPrefix = QStringLiteral("tag://");
const QString kGvfsConnectUri = QStringLiteral("gvfs-connect://");
const QString kLockedUriPrefix = QStringLiteral("vergrendeld://"); // encrypted volume, the device follows
const QString kLibraryUriPrefix = QStringLiteral("bibliotheek://"); // the name follows
const QString kSavedSearchUriPrefix = QStringLiteral("zoekopdracht://"); // the number follows

QJsonDocument jsonSetting(const QString &key)
{
    return QJsonDocument::fromJson(QSettings("Arento", "ArentoOS").value(key).toString().toUtf8());
}

void setJsonSetting(const QString &key, const QJsonDocument &value)
{
    QSettings("Arento", "ArentoOS").setValue(key, QString::fromUtf8(value.toJson(QJsonDocument::Compact)));
}

// Name and folders of every library; the four of Windows until the user changes one
QList<QPair<QString, QStringList>> libraries()
{
    const QJsonObject changed = jsonSetting(QStringLiteral("explorer/libraries")).object();
    const QList<QPair<QString, QStandardPaths::StandardLocation>> known = {
        {QStringLiteral("Afbeeldingen"), QStandardPaths::PicturesLocation}, {QStringLiteral("Documenten"), QStandardPaths::DocumentsLocation},
        {QStringLiteral("Muziek"), QStandardPaths::MusicLocation}, {QStringLiteral("Video's"), QStandardPaths::MoviesLocation}};
    QList<QPair<QString, QStringList>> out;
    for (const auto &k : known) {
        QStringList folders{QStandardPaths::writableLocation(k.second)};
        if (changed.contains(k.first)) {
            folders.clear();
            for (const QJsonValue &v : changed.value(k.first).toArray())
                folders << v.toString();
        }
        out.append({k.first, folders});
    }
    return out;
}

QStringList libraryFolders(const QString &library)
{
    for (const auto &l : libraries()) {
        if (l.first == library)
            return l.second;
    }
    return {};
}

void setLibraryFolders(const QString &library, const QStringList &folders)
{
    QJsonObject changed = jsonSetting(QStringLiteral("explorer/libraries")).object();
    changed.insert(library, QJsonArray::fromStringList(folders));
    setJsonSetting(QStringLiteral("explorer/libraries"), QJsonDocument(changed));
}

QIcon folderIconOf(const QString &path, int size)
{
    const QIcon own = FolderLook::icon(path, size);
    return own.isNull() ? WinIcons::folder(size) : own;
}

bool isVirtualUri(const QString &p)
{
    return p == kThisPcUri || p == kGalleryUri || p == kNetworkUri
        || p.startsWith(kTagUriPrefix) || p == kGvfsConnectUri || p.startsWith(kLockedUriPrefix)
        || p.startsWith(kLibraryUriPrefix) || p.startsWith(kSavedSearchUriPrefix);
}

// Archives being written right now (archiveTargetKey paths): two tools must never write the same file
QSet<QString> &busyArchiveTargets()
{
    static QSet<QString> targets;
    return targets;
}

// AsyncProc on the application: the follow-up still runs when the last window is closed
// meanwhile (the locker keeps the event loop alive until the program has finished).
void runKeepAlive(const QString &program, const QStringList &args,
                  std::function<void(int, const QString &, const QString &)> onDone, int timeoutMs)
{
    auto lock = std::make_shared<QEventLoopLocker>();
    AsyncProc::run(program, args, qApp, [lock, onDone](int code, const QString &out, const QString &err) {
        if (onDone) onDone(code, out, err);
    }, timeoutMs);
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

    // Qt's own search walks through the whole model, also through folders that are not shown:
    // Delete or Ctrl+C would then act on an item nobody sees. Only look in the folder on screen.
    void keyboardSearch(const QString &text) override
    {
        if (text.isEmpty() || !this->model())
            return;
        if (!m_since.isValid() || m_since.hasExpired(QApplication::keyboardInputInterval()))
            m_typedText.clear();
        m_since.start();
        const bool repeat = m_typedText.size() == 1 && m_typedText.compare(text, Qt::CaseInsensitive) == 0;
        if (!repeat) // the same letter again: the next item with that letter
            m_typedText += text;
        const QModelIndex root = this->rootIndex();
        const int rows = this->model()->rowCount(root);
        const QModelIndex current = this->currentIndex();
        int start = current.isValid() && current.parent() == root ? current.row() : -1;
        if (start < 0)
            start = 0;
        else if (m_typedText.size() == 1)
            ++start; // a new letter starts after the current item
        for (int i = 0; i < rows; ++i) {
            const QModelIndex idx = this->model()->index((start + i) % rows, 0, root);
            if (idx.data().toString().startsWith(m_typedText, Qt::CaseInsensitive)) {
                this->selectionModel()->setCurrentIndex(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                this->scrollTo(idx);
                return;
            }
        }
    }

    bool edit(const QModelIndex &index, QAbstractItemView::EditTrigger trigger, QEvent *event) override
    {
        if (!Base::edit(index, trigger, event))
            return false;
        // F2 selects the name without the extension, so typing keeps the kind of file
        const QString name = index.data(Qt::EditRole).toString();
        const auto *files = qobject_cast<const QFileSystemModel *>(this->model());
        const int dot = int(name.lastIndexOf('.'));
        if (dot > 0 && files && !files->isDir(index)) {
            if (auto *editor = qobject_cast<QLineEdit *>(QApplication::focusWidget()))
                editor->setSelection(0, dot);
        }
        return true;
    }

private:
    QString m_typedText;
    QElapsedTimer m_since;
};

// Icon views: every name may use the full width of its cell. The view would otherwise give all
// items the size of the first one, and cut off "foto.png" next to a folder called "map".
class IconCellDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const auto *list = qobject_cast<const QListView *>(option.widget);
        if (list && list->viewMode() == QListView::IconMode && list->gridSize().width() > 40)
            return list->gridSize() - QSize(8, 4);
        return QStyledItemDelegate::sizeHint(option, index);
    }
};

// "Afbeeldingen" for ~/Pictures: the folder keeps its own name on disk, as in Windows
QString shownFolderName(const QString &path)
{
    const QString known = ExplorerExtras::knownFolderName(path);
    return known.isEmpty() ? QFileInfo(path).fileName() : known;
}

QString itemsPhrase(const QStringList &paths)
{
    return paths.size() == 1 ? QString("'%1'").arg(QFileInfo(paths.first()).fileName())
                             : QString("deze %1 items").arg(paths.size());
}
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
        if (!qApp || QThread::currentThread() != qApp->thread())
            return {};
        return type == Folder || type == Drive || type == Desktop ? folderIcon() : documentIcon();
    }

    QIcon icon(const QFileInfo &info) const override
    {
        const bool onGui = qApp && (QThread::currentThread() == qApp->thread());
        if (info.isDir())
        {
            const QIcon own = onGui ? FolderLook::icon(info.absoluteFilePath(), 128) : QIcon();
            return !onGui ? QIcon() : own.isNull() ? folderIcon() : own;
        }

        const QString ext = info.suffix().toLower();
        static const QStringList imgExts = {"png", "jpg", "jpeg", "webp", "bmp", "gif"};
        if (imgExts.contains(ext) && info.size() > 0 && info.size() < 8 * 1024 * 1024) {
            const QString key = info.absoluteFilePath() + QLatin1Char('|')
                              + QString::number(info.lastModified().toSecsSinceEpoch());
            QImage cachedImg;
            {
                QMutexLocker lock(&m_mutex);
                if (auto *cached = m_imgCache.object(key))
                    cachedImg = *cached;
            }
            if (cachedImg.isNull()) {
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
                    const QSize origSize = reader.size();
                    if (origSize.isValid()) {
                        const QSize scaled = origSize.scaled(128, 128, Qt::KeepAspectRatio);
                        reader.setScaledSize(QSize(qMax(1, scaled.width()), qMax(1, scaled.height())));
                    }
                    img = reader.read();
                    if (!img.isNull()) {
                        if (img.width() > 128 || img.height() > 128)
                            img = img.scaled(128, 128, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                        QDir().mkpath(thumbDir);
                        QSaveFile sf(thumbPath);
                        if (sf.open(QIODevice::WriteOnly)) {
                            if (img.save(&sf, "PNG"))
                                sf.commit();
                        }
                    }
                }
                if (!img.isNull()) {
                    cachedImg = img.scaled(56, 56, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QMutexLocker lock(&m_mutex);
                    m_imgCache.insert(key, new QImage(cachedImg));
                }
            }
            if (!cachedImg.isNull() && onGui)
                return QIcon(QPixmap::fromImage(cachedImg));
            if (!onGui)
                return {};
        }
        return onGui ? documentIcon() : QIcon();
    }

private:
    // Also in the size of "Extra grote pictogrammen". Never freed: pixmaps must not outlive the app object.
    static QIcon withLargeSize(const QIcon &small, const QIcon &large)
    {
        QIcon icon = small;
        icon.addPixmap(large.pixmap(128, 128));
        return icon;
    }
    static QIcon folderIcon()
    {
        static const QIcon *icon = new QIcon(withLargeSize(WinIcons::folder(52), WinIcons::folder(128)));
        return *icon;
    }
    static QIcon documentIcon()
    {
        static const QIcon *icon = new QIcon(withLargeSize(WinIcons::fileDoc(52), WinIcons::fileDoc(128)));
        return *icon;
    }

    mutable QMutex m_mutex;
    mutable QCache<QString, QImage> m_imgCache{160};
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

// File views of both panes: each pane has its own QFileSystemModel
QString filePathOf(const QModelIndex &index)
{
    const auto *model = qobject_cast<const QFileSystemModel *>(index.model());
    return model ? model->filePath(index) : QString();
}

bool isDirAt(const QModelIndex &index)
{
    const auto *model = qobject_cast<const QFileSystemModel *>(index.model());
    return model && model->isDir(index);
}

QString trashFilesDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash/files";
}

// The "files" directory of the trash that `dir` is: the home Prullenbak (also before Trash/files
// exists on a fresh profile) or a per-volume trash ($topdir/.Trash-$uid, $topdir/.Trash/$uid).
// Empty when `dir` is no trash folder.
QString trashFilesDirFor(const QString &dir)
{
    if (dir.isEmpty())
        return {};
    if (QDir::cleanPath(dir) == QDir::cleanPath(trashFilesDir()))
        return trashFilesDir();
    const QString canon = QFileInfo(trashFilesDir()).canonicalFilePath();
    const QString dirCanon = QFileInfo(dir).canonicalFilePath();
    if (!canon.isEmpty() && dirCanon == canon)
        return trashFilesDir();
    const unsigned uid = unsigned(::getuid());
    if (!dirCanon.isEmpty() && FileOps::isVolumeTrashFilesDir(dirCanon, uid)
        && FileOps::isOwnTrashFilesDir(dirCanon, uid)) {
        // Only at the top of a volume: a backup copy of a .Trash-$uid folder is an ordinary folder
        const QString topDir = QFileInfo(FileOps::trashRootForFiles(dirCanon)).path();
        if (QStorageInfo(topDir).rootPath() == topDir)
            return dirCanon;
    }
    return {};
}

bool isTrashFolder(const QString &dir)
{
    return !trashFilesDirFor(dir).isEmpty();
}

// The trash "files" directory that holds `path` (at any depth); empty when it is not trashed
QString trashFilesDirContaining(const QString &path)
{
    QString dir = QFileInfo(path).absolutePath();
    for (;;) {
        const QString trash = trashFilesDirFor(dir);
        if (!trash.isEmpty())
            return FileOps::isInsideDir(path, trash) ? trash : QString();
        const QString up = QFileInfo(dir).absolutePath();
        if (up == dir)
            return QString();
        dir = up;
    }
}

// Put files on the system clipboard so other apps / file managers / Explorer windows can paste
void publishClipboard(const QStringList &paths, bool cut)
{
    QList<QUrl> urls;
    QByteArray gnome = cut ? "cut" : "copy";
    for (const QString &p : paths) {
        const QUrl u = QUrl::fromLocalFile(p);
        urls << u;
        gnome += '\n' + u.toEncoded();
    }
    auto *mime = new QMimeData;
    mime->setUrls(urls);
    mime->setText(paths.join('\n'));
    mime->setData("x-special/gnome-copied-files", gnome);
    mime->setData("application/x-kde-cutselection", cut ? "1" : "0");
    QApplication::clipboard()->setMimeData(mime);
}
} // namespace


namespace {
// Navigation pane item roles (QListWidgetItem data)
constexpr int kNavDepthRole = Qt::UserRole + 40;     // int: indentation level
constexpr int kNavSeparatorRole = Qt::UserRole + 41; // bool: thin separator line
constexpr int kNavExpandRole = Qt::UserRole + 42;    // bool: expanded state (unset = no chevron)
constexpr int kNavPinnedRole = Qt::UserRole + 43;    // bool: pinned to Snelle toegang
constexpr int kNavIndentPx = 16;
constexpr int kNavChevronPx = 16;

// Windows 11 navigation pane look: chevron column, indented children, pin glyph at the
// right of Snelle toegang folders and thin separators between the groups.
class NavPaneDelegate : public QStyledItemDelegate
{
public:
    QString displayText(const QVariant &value, const QLocale &locale) const override
    {
        return UiTranslate::text(QStyledItemDelegate::displayText(value, locale));
    }
    explicit NavPaneDelegate(QObject *parent) : QStyledItemDelegate(parent) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        // option.widget is the navigation pane itself (setDarkTheme sets "navDark")
        const bool dark = option.widget && option.widget->property("navDark").toBool();
        if (index.data(kNavSeparatorRole).toBool()) {
            painter->save();
            painter->setPen(QPen(dark ? QColor(255, 255, 255, 34) : QColor(0, 0, 0, 26), 1));
            const int y = option.rect.center().y();
            painter->drawLine(option.rect.left() + 8, y, option.rect.right() - 8, y);
            painter->restore();
            return;
        }
        const int indent = index.data(kNavDepthRole).toInt() * kNavIndentPx + kNavChevronPx;
        QStyleOptionViewItem opt(option);
        // Long names are elided; the room of the pin stays free so it never leaves the pane
        opt.rect.adjust(indent, 0, index.data(kNavPinnedRole).toBool() ? -26 : 0, 0);
        opt.textElideMode = Qt::ElideRight;
        QStyledItemDelegate::paint(painter, opt, index);

        const QColor ink = dark ? QColor("#c8c8c8") : QColor("#5f5f5f");
        const QVariant expand = index.data(kNavExpandRole);
        if (expand.isValid()) {
            const bool open = expand.toBool();
            const QRect chevron(option.rect.left() + indent - kNavChevronPx, option.rect.top(),
                                kNavChevronPx, option.rect.height());
            drawGlyph(painter, chevron, open ? QStringLiteral("chevron_down") : QStringLiteral("chevron_right"),
                      open ? QStringLiteral("⌄") : QStringLiteral("›"), ink);
        }
        if (index.data(kNavPinnedRole).toBool()) {
            const QRect pin(option.rect.right() - 24, option.rect.top(), 18, option.rect.height());
            drawGlyph(painter, pin, QStringLiteral("pin"), QString(), ink);
        }
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        if (index.data(kNavSeparatorRole).toBool())
            return QSize(10, 9);
        QSize s = QStyledItemDelegate::sizeHint(option, index);
        // The row is as wide as the pane (the view stretches it), however long the name is
        s.setWidth(1);
        return s;
    }

private:
    static void drawGlyph(QPainter *painter, const QRect &r, const QString &name, const QString &fallback,
                          const QColor &ink)
    {
        const bool fluent = FluentFont::hasGlyph(name);
        const QString text = fluent ? FluentFont::glyph(name) : fallback;
        if (text.isEmpty())
            return;
        painter->save();
        if (fluent)
            painter->setFont(FluentFont::iconFont(11));
        painter->setPen(ink);
        painter->drawText(r, Qt::AlignCenter, text);
        painter->restore();
    }
};

// A mounted volume that Windows would show as a drive under "Deze pc"
struct DriveVolume
{
    QString mountPoint;
    QString label;
};

bool isUserVisibleMount(const QStorageInfo &st)
{
    if (!st.isValid() || !st.isReady())
        return false;
    const QString root = st.rootPath();
    if (root == QLatin1String("/"))
        return true;
    if (st.bytesTotal() <= 0)
        return false;
    // udisks mounts removable drives under /media/<user> or /run/media/<user>
    if (root.startsWith(QLatin1String("/run/media/")))
        return true;
    static const QStringList systemPrefixes = {"/snap", "/boot", "/run", "/proc", "/sys", "/dev", "/tmp",
                                               "/var", "/usr", "/etc", "/opt", "/srv", "/nix", "/efi"};
    for (const QString &prefix : systemPrefixes) {
        if (root == prefix || root.startsWith(prefix + QLatin1Char('/')))
            return false;
    }
    static const QList<QByteArray> virtualFs = {"tmpfs", "devtmpfs", "overlay", "squashfs", "proc", "sysfs",
                                                "cgroup2", "efivarfs", "autofs", "fuse.portal", "fuse.gvfsd-fuse"};
    return !virtualFs.contains(st.fileSystemType());
}

// Drives in a stable order: the root filesystem first, then the other mount points sorted
QList<DriveVolume> driveVolumes()
{
    QList<DriveVolume> out;
    QStringList seen;
    for (const QStorageInfo &st : QStorageInfo::mountedVolumes()) {
        if (!isUserVisibleMount(st))
            continue;
        const QString root = st.rootPath();
        if (seen.contains(root))
            continue;
        seen << root;
        out.append(DriveVolume{root, st.name()});
    }
    if (!seen.contains(QStringLiteral("/")))
        out.append(DriveVolume{QStringLiteral("/"), QString()});
    std::sort(out.begin(), out.end(), [](const DriveVolume &a, const DriveVolume &b) {
        if (a.mountPoint == QLatin1String("/") || b.mountPoint == QLatin1String("/"))
            return a.mountPoint == QLatin1String("/") && b.mountPoint != QLatin1String("/");
        return a.mountPoint < b.mountPoint;
    });
    return out;
}

QStringList mountPointsOf(const QList<DriveVolume> &volumes)
{
    QStringList out;
    for (const DriveVolume &v : volumes)
        out << v.mountPoint;
    return out;
}

// The drive a path lives on (longest matching mount point)
DriveVolume driveContaining(const QString &path, const QList<DriveVolume> &volumes)
{
    DriveVolume best{QStringLiteral("/"), QString()};
    int bestLen = -1;
    for (const DriveVolume &v : volumes) {
        const QString &mp = v.mountPoint;
        const bool inside = mp == QLatin1String("/") || path == mp || path.startsWith(mp + QLatin1Char('/'));
        if (inside && mp.size() > bestLen) {
            best = v;
            bestLen = int(mp.size());
        }
    }
    return best;
}

// Windows name of a drive root ("Lokale schijf (C:)"), or empty if path is no mount point
QString driveNameForMountPoint(const QString &path)
{
    const QList<DriveVolume> volumes = driveVolumes();
    const QStringList mounts = mountPointsOf(volumes);
    for (const DriveVolume &v : volumes) {
        if (v.mountPoint == path)
            return Explorer::driveDisplayName(v.mountPoint, v.label, mounts);
    }
    return QString();
}

// "smb-share:server=nas,share=data" -> "data (\\nas)", like a Windows network location
QString prettyGvfsName(const QString &raw)
{
    QString server;
    QString share;
    const QString params = raw.section(QLatin1Char(':'), 1);
    for (const QString &kv : params.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString key = kv.section(QLatin1Char('='), 0, 0);
        const QString value = kv.section(QLatin1Char('='), 1);
        if (key == QLatin1String("server") || key == QLatin1String("host"))
            server = value;
        else if (key == QLatin1String("share"))
            share = value;
    }
    if (!share.isEmpty() && !server.isEmpty())
        return QStringLiteral("%1 (\\\\%2)").arg(share, server);
    if (!server.isEmpty())
        return server;
    return raw;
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
    , m_model(new ExplorerFsModel(this))
    , m_splitModel(new ExplorerFsModel(this))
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

    // 1. Windows 11 tab strip ([folder Start ×] [+] ... drag area). It moves into the
    //    WinWindow title bar on first show (embedTabStripInTitleBar), like File Explorer.
    auto *tabStrip = new QWidget(this);
    m_tabStrip = tabStrip;
    tabStrip->setObjectName("tabStrip");
    tabStrip->setAttribute(Qt::WA_StyledBackground, true);
    tabStrip->setFixedHeight(40);
    auto *tsl = new QHBoxLayout(tabStrip);
    tsl->setContentsMargins(6, 0, 8, 0);
    tsl->setSpacing(2);
    m_tabs->setObjectName("explorerTabs");
    m_tabs->setTabsClosable(false);
    m_tabs->setExpanding(false);
    m_tabs->setDrawBase(false);
    m_tabs->setElideMode(Qt::ElideRight);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setIconSize(QSize(16, 16));
    m_tabs->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    auto *addTabBtn = new QPushButton("+", tabStrip);
    addTabBtn->setObjectName("newTabBtn");
    addTabBtn->setFixedSize(32, 30);
    addTabBtn->setToolTip("Nieuw tabblad (Ctrl+T)");
    addTabBtn->setFocusPolicy(Qt::NoFocus);
    connect(addTabBtn, &QPushButton::clicked, this, [this] { addTab(QDir::homePath()); });
    connect(m_tabs, &QTabBar::currentChanged, this, &Explorer::switchTab);
    connect(m_tabs, &QTabBar::tabCloseRequested, this, &Explorer::closeTab);
    // Tabs sit on the bottom edge so the selected one merges with the address row below;
    // the stretch after "+" stays empty so the title bar can be dragged there.
    tsl->addWidget(m_tabs, 0, Qt::AlignBottom);
    tsl->addWidget(addTabBtn, 0, Qt::AlignVCenter);
    tsl->addStretch(1);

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
    m_back->setToolTip("Terug (Alt+pijl-links)");
    m_forward->setToolTip("Vooruit (Alt+pijl-rechts)");
    m_up->setToolTip("Omhoog (Alt+pijl-omhoog)");
    m_refresh->setToolTip("Vernieuwen (F5)");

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

    m_searchEdit->setObjectName("explorerSearch");
    m_searchEdit->setFixedWidth(240);
    m_searchEdit->setPlaceholderText(QStringLiteral("Zoeken in %1").arg(homePageTitle()));
    // Search options (magnifier at the right, like Windows): content search lives here
    // instead of a separate "Inhoud" button.
    QAction *searchOptions = m_searchEdit->addAction(WinIcons::search(14, QColor("#5f5f5f")),
                                                     QLineEdit::TrailingPosition);
    searchOptions->setToolTip("Zoekopties");
    connect(searchOptions, &QAction::triggered, this, [this] {
        QMenu m(this);
        auto *contentAct = m.addAction("Bestandsinhoud doorzoeken (Enter)");
        contentAct->setCheckable(true);
        contentAct->setChecked(m_contentSearchMode);
        connect(contentAct, &QAction::triggered, this, [this](bool on) {
            m_contentSearchMode = on;
            ++*m_searchGeneration; // a running content search no longer applies
            m_contentSearch = false;
            if (!on) applyNameFilters(); // drop a content result filter
            m_status->setText(on ? "Zoeken in bestandsinhoud: typ een term en druk op Enter"
                                 : "Zoeken op bestandsnaam");
        });
        auto *subAct = m.addAction("Submappen doorzoeken");
        subAct->setCheckable(true);
        subAct->setChecked(m_searchSubfolders);
        connect(subAct, &QAction::triggered, this, &Explorer::setSearchIncludeSubfolders);
        m.exec(m_searchEdit->mapToGlobal(QPoint(m_searchEdit->width() - 24, m_searchEdit->height())));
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

    // 3. Windows 11 (24H2) command bar:
    //    Nieuw | Knippen Kopiëren Plakken Naam wijzigen Delen Verwijderen | Sorteren Weergeven Filteren | ... ...... Details
    auto *cmdBar = new QWidget(this);
    cmdBar->setObjectName("cmdBar");
    cmdBar->setFixedHeight(44);
    auto *cl = new QHBoxLayout(cmdBar);
    cl->setContentsMargins(10, 4, 10, 4);
    cl->setSpacing(2);

    auto makeCmd = [&](const QString &txt, const QString &tip) {
        auto *b = new QPushButton(txt, cmdBar);
        b->setObjectName("cmdBtn");
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };
    auto addCmdSeparator = [&] {
        auto *sep = new QFrame(cmdBar);
        sep->setObjectName("cmdSep");
        sep->setFixedSize(1, 24);
        cl->addSpacing(4);
        cl->addWidget(sep, 0, Qt::AlignVCenter);
        cl->addSpacing(4);
    };
    auto *btnNew = makeCmd("+ Nieuw ⌄", "Nieuw item maken in de huidige locatie");
    auto *btnCut = makeCmd("✂", "Knippen (Ctrl+X)");
    auto *btnCopy = makeCmd("❐", "Kopiëren (Ctrl+C)");
    auto *btnPaste = makeCmd("⎘", "Plakken (Ctrl+V)");
    auto *btnRen = makeCmd("A|", "Naam wijzigen (F2)");
    auto *btnShare = makeCmd("↪", "Delen");
    auto *btnDel = makeCmd("✕", "Verwijderen (Del)");
    auto *btnSort = makeCmd("⇅ Sorteren ⌄", "De items sorteren");
    auto *btnView = makeCmd("≡ Weergeven ⌄", "Indeling en weergaveopties");
    auto *btnFilter = makeCmd("▽ Filteren ⌄", "De items filteren");
    auto *btnMore = makeCmd("•••", "Meer weergeven");
    auto *btnDetails = makeCmd("▭ Details", "Het detailvenster tonen of verbergen (Alt+Shift+P)");

    setFluentButton(addTabBtn, "add", "", "Nieuw tabblad");
    setFluentButton(m_back, "back", "", "Terug");
    setFluentButton(m_forward, "forward", "", "Vooruit");
    setFluentButton(m_up, "up", "", "Omhoog");
    setFluentButton(m_refresh, "refresh", "", "Vernieuwen");
    setFluentButton(btnNew, "new", "Nieuw ⌄");
    setFluentButton(btnCut, "cut", "", "Knippen");
    setFluentButton(btnCopy, "copy", "", "Kopiëren");
    setFluentButton(btnPaste, "paste", "", "Plakken");
    setFluentButton(btnRen, "rename", "", "Naam wijzigen");
    setFluentButton(btnShare, "share", "", "Delen");
    setFluentButton(btnDel, "delete", "", "Verwijderen");
    setFluentButton(btnSort, "sort", "Sorteren ⌄");
    setFluentButton(btnView, "view", "Weergeven ⌄");
    setFluentButton(btnFilter, "filter", "Filteren ⌄");
    setFluentButton(btnMore, "more", "", "Meer weergeven");
    setFluentButton(btnDetails, "details", "Details");
    FluentFont::retint(this, m_dark);

    cl->addWidget(btnNew);
    addCmdSeparator();
    cl->addWidget(btnCut);
    cl->addWidget(btnCopy);
    cl->addWidget(btnPaste);
    cl->addWidget(btnRen);
    cl->addWidget(btnShare);
    cl->addWidget(btnDel);
    addCmdSeparator();
    cl->addWidget(btnSort);
    cl->addWidget(btnView);
    cl->addWidget(btnFilter);
    addCmdSeparator();
    cl->addWidget(btnMore);
    cl->addStretch();
    cl->addWidget(btnDetails);

    connect(btnNew, &QPushButton::clicked, this, [this, btnNew] {
        QMenu m(this);
        fillNewMenu(&m);
        m.exec(btnNew->mapToGlobal(QPoint(0, btnNew->height())));
    });
    connect(btnCut, &QPushButton::clicked, this, [this] { copySelected(true); });
    connect(btnCopy, &QPushButton::clicked, this, [this] { copySelected(false); });
    connect(btnPaste, &QPushButton::clicked, this, &Explorer::pasteClipboard);
    connect(btnRen, &QPushButton::clicked, this, &Explorer::renameSelected);
    connect(btnShare, &QPushButton::clicked, this, &Explorer::shareSelected);
    connect(btnDel, &QPushButton::clicked, this, &Explorer::deleteSelected);
    // Filteren (24H2): file type, size and date filters (formerly the chip row on Start)
    connect(btnFilter, &QPushButton::clicked, this, [this, btnFilter] {
        QMenu m(this);
        struct TypeGroup { QString label; QStringList patterns; };
        const QList<TypeGroup> groups = {
            {QStringLiteral("Afbeeldingen"), {"*.png", "*.jpg", "*.jpeg", "*.webp", "*.gif", "*.bmp"}},
            {QStringLiteral("Documenten"), {"*.txt", "*.md", "*.pdf", "*.doc", "*.docx", "*.odt"}},
            {QStringLiteral("Video's"), {"*.mp4", "*.mkv", "*.webm", "*.mov", "*.avi"}},
            {QStringLiteral("Archieven"), {"*.zip", "*.tar", "*.gz", "*.xz", "*.7z"}},
        };
        for (const TypeGroup &g : groups) {
            QAction *a = m.addAction(g.label);
            a->setCheckable(true);
            a->setChecked(m_typeFilters.contains(g.patterns.first()));
            connect(a, &QAction::triggered, this, [this, patterns = g.patterns](bool on) {
                for (const QString &pat : patterns) {
                    m_typeFilters.removeAll(pat);
                    if (on)
                        m_typeFilters << pat;
                }
                applyNameFilters();
            });
        }
        m.addSeparator();
        QAction *bigAct = m.addAction("Groter dan 100 MB");
        bigAct->setCheckable(true);
        bigAct->setChecked(m_searchMinMb >= 100);
        connect(bigAct, &QAction::triggered, this, [this](bool on) { setSearchSizeFilterMb(on ? 100 : 0); });
        QMenu *dateMenu = m.addMenu("Gewijzigd op");
        const QList<QPair<QString, int>> dates = {{QStringLiteral("Vandaag"), 1},
                                                  {QStringLiteral("Deze week"), 7},
                                                  {QStringLiteral("Dit jaar"), 365}};
        for (const auto &d : dates) {
            QAction *a = dateMenu->addAction(d.first);
            a->setCheckable(true);
            a->setChecked(m_searchMaxDays == d.second);
            connect(a, &QAction::triggered, this, [this, days = d.second](bool on) {
                setSearchModifiedDays(on ? days : 0);
            });
        }
        QAction *subAct = m.addAction("Submappen doorzoeken");
        subAct->setCheckable(true);
        subAct->setChecked(m_searchSubfolders);
        connect(subAct, &QAction::triggered, this, &Explorer::setSearchIncludeSubfolders);
        m.addSeparator();
        m.addAction("Filters wissen", this, [this] {
            m_typeFilters.clear();
            m_searchMinMb = 0;
            m_searchMaxDays = 0;
            applyNameFilters();
            updateStatus();
        });
        m.exec(btnFilter->mapToGlobal(QPoint(0, btnFilter->height())));
    });
    connect(btnMore, &QPushButton::clicked, this, [this, btnMore] {
        QMenu m(this);
        populateMoreMenu(&m);
        m.exec(btnMore->mapToGlobal(QPoint(0, btnMore->height())));
    });
    connect(btnSort, &QPushButton::clicked, this, [this, btnSort] {
        QMenu m(this);
        const QList<QPair<QString, int>> columns = {{QStringLiteral("Naam"), 0},
                                                    {QStringLiteral("Gewijzigd op"), 3},
                                                    {QStringLiteral("Type"), 2},
                                                    {QStringLiteral("Grootte"), 1}};
        for (const auto &c : columns) {
            QAction *a = m.addAction(c.first);
            a->setCheckable(true);
            a->setChecked(m_sortColumn == c.second);
            connect(a, &QAction::triggered, this, [this, column = c.second] { sortBy(column, m_sortOrder); });
        }
        m.addSeparator();
        QAction *asc = m.addAction("Oplopend", this, [this] { sortBy(m_sortColumn, Qt::AscendingOrder); });
        asc->setCheckable(true);
        asc->setChecked(m_sortOrder == Qt::AscendingOrder);
        QAction *desc = m.addAction("Aflopend", this, [this] { sortBy(m_sortColumn, Qt::DescendingOrder); });
        desc->setCheckable(true);
        desc->setChecked(m_sortOrder == Qt::DescendingOrder);
        m.addSeparator();
        addGroupBySubmenu(&m);
        m.exec(btnSort->mapToGlobal(QPoint(0, btnSort->height())));
    });
    connect(btnView, &QPushButton::clicked, this, [this, btnView] {
        QMenu m(this);
        const auto modes = viewModes();
        for (const auto &md : modes) {
            QAction *a = m.addAction(md.first, this, [this, mode = md.second] { setViewMode(mode); });
            a->setCheckable(true);
            a->setChecked(m_viewMode == md.second);
        }
        m.addSeparator();
        QMenu *showMenu = m.addMenu("Weergeven");
        auto *detailsAct = showMenu->addAction("Detailvenster", this, &Explorer::toggleDetailsPane);
        detailsAct->setCheckable(true);
        detailsAct->setChecked(m_detailsPane->isVisible());
        auto *chkAct = showMenu->addAction("Selectievakjes voor items");
        chkAct->setCheckable(true);
        chkAct->setChecked(m_itemCheckboxes);
        connect(chkAct, &QAction::triggered, this, &Explorer::setItemCheckboxesEnabled);
        auto *splAct = showMenu->addAction("Gesplitste weergave\tCtrl+Shift+D");
        splAct->setCheckable(true);
        splAct->setChecked(m_splitViewVisible);
        connect(splAct, &QAction::triggered, this, &Explorer::toggleSplitView);
        auto *hidAct = showMenu->addAction("Verborgen items");
        hidAct->setCheckable(true);
        hidAct->setChecked(m_model->filter().testFlag(QDir::Hidden));
        connect(hidAct, &QAction::triggered, this, [this](bool on) {
            auto f = m_model->filter() | QDir::AllDirs | QDir::Files | QDir::Drives | QDir::NoDotAndDotDot;
            if (on) f |= QDir::Hidden;
            else f &= ~QDir::Hidden;
            QSettings("Arento", "ArentoOS").setValue("explorer/showHidden", on);
            m_model->setFilter(f);
            m_splitModel->setFilter(f);
            if (searchActive() || m_groupByMode != GroupByMode::None)
                applyNameFilters();
        });
        m.addAction("Kolommen aanpassen...", this, [this, btnView] {
            showDetailsColumnMenu(m_treeView->header()->mapFromGlobal(btnView->mapToGlobal(QPoint(0, btnView->height()))));
        });
        m.exec(btnView->mapToGlobal(QPoint(0, btnView->height())));
    });
    connect(btnDetails, &QPushButton::clicked, this, &Explorer::toggleDetailsPane);

    // 4. File model + Icon/List View + Details TreeView + Deze pc Drive View
    for (ExplorerFsModel *model : {m_model, m_splitModel}) {
        model->setIconProvider(sharedIconProvider());
        model->setFilter(QDir::AllDirs | QDir::Files | QDir::Drives | QDir::NoDotAndDotDot);
        model->setRootPath(QDir::rootPath());
        model->setReadOnly(false);
        model->setNameFilterDisables(false);
    }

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

    m_view->setItemDelegate(new IconCellDelegate(this));
    m_plainDelegate = m_view->itemDelegate();
    m_tileDelegate = new FileTileDelegate(this);
    m_tileDelegate->details = [this](const QModelIndex &index) -> QStringList {
        const QFileInfo info = m_model->fileInfo(index);
        const QString type = index.siblingAtColumn(2).data().toString();
        const QString date = QLocale().toString(info.lastModified(), QLocale::ShortFormat);
        if (m_viewMode == 7)
            return {info.isDir() ? type : type + "  -  " + formatSize(info.size()), "Gewijzigd op: " + date};
        QStringList lines;
        lines << type;
        if (!info.isDir())
            lines << formatSize(info.size());
        return lines;
    };

    // Real Windows 11 Details view (QTreeView with sortable columns)
    m_treeView->setModel(m_model);
    m_treeView->setItemsExpandable(false);
    m_treeView->setRootIsDecorated(false);
    m_treeView->sortByColumn(0, Qt::AscendingOrder); // the view would start with Z to A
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
    for (int i = 0; i < ExplorerFsModel::extraColumnKeys().size(); ++i) {
        const int column = ExplorerFsModel::kFirstExtraColumn + i;
        m_treeView->setColumnWidth(column, 110);
        m_treeView->setColumnHidden(column, !isExtraColumnVisible(ExplorerFsModel::extraColumnKeys().at(i)));
    }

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
    connect(m_groupedTree, &QTreeWidget::itemDoubleClicked, this,
            [this](QTreeWidgetItem *item, int) { openGroupedItem(item); });
    m_groupedTree->installEventFilter(this);
    connect(m_groupedTree, &QTreeWidget::itemSelectionChanged, this, [this] { updateDetailsPane(); });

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
    // Shift+F10 / Menu key reach the views themselves (not their viewports)
    m_view->installEventFilter(this);
    m_treeView->installEventFilter(this);
    static_cast<FileDragListView *>(m_view)->dragStarter = [this](QAbstractItemView *v) { startFileDrag(v); };
    static_cast<FileDragTreeView *>(m_treeView)->dragStarter = [this](QAbstractItemView *v) { startFileDrag(v); };
    m_places->setAcceptDrops(true);
    m_places->viewport()->setAcceptDrops(true);
    m_places->viewport()->installEventFilter(this);

    // 5. Left navigation pane (Windows 11 layout; right-click Unpin / Safe Eject / Netwerk)
    m_places->setObjectName("navPane");
    // Like Windows 11 the navigation pane never scrolls sideways: long names are elided
    m_places->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_places->setMinimumWidth(185);
    m_places->setMaximumWidth(260);
    m_places->setIconSize(QSize(16, 16));
    m_places->setItemDelegate(new NavPaneDelegate(m_places));
    m_places->setContextMenuPolicy(Qt::CustomContextMenu);
    m_thisPcExpanded = QSettings("Arento", "ArentoOS").value("explorer/navThisPcExpanded", true).toBool();
    connect(m_places, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        auto *it = m_places->itemAt(pos);
        if (!it) return;
        const QString p = it->data(Qt::UserRole).toString();
        if (p.isEmpty() || p.startsWith(kLockedUriPrefix)) return;
        QMenu m(this);
        if (p.startsWith(kSavedSearchUriPrefix)) {
            const int index = p.mid(kSavedSearchUriPrefix.size()).toInt();
            m.addAction("Zoeken", this, [this, index] { openSavedSearch(index); });
            m.addAction("Zoekopdracht verwijderen", this, [this, index] {
                QJsonArray saved = jsonSetting("explorer/savedSearches").array();
                if (index < 0 || index >= saved.size())
                    return;
                saved.removeAt(index);
                setJsonSetting("explorer/savedSearches", QJsonDocument(saved));
                rebuildPlaces();
            });
            m.exec(m_places->viewport()->mapToGlobal(pos));
            return;
        }
        m.addAction("Openen in nieuw tabblad", this, [this, p] { addTab(p); });
        if (p == kThisPcUri) {
            m.addAction(m_thisPcExpanded ? "Samenvouwen" : "Uitvouwen", this, [this] {
                m_thisPcExpanded = !m_thisPcExpanded;
                QSettings("Arento", "ArentoOS").setValue("explorer/navThisPcExpanded", m_thisPcExpanded);
                rebuildPlaces();
    refreshLockedVolumes();
            });
        }
        if (p.startsWith(kLibraryUriPrefix) && p != kLibraryUriPrefix)
            addLibraryMenu(&m, p.mid(kLibraryUriPrefix.size()));
        if (p == kNetworkUri) {
            // GVFS/GIO network & cloud mounts (formerly a separate nav pane entry)
            m.addSeparator();
            m.addAction("Netwerkverbinding toevoegen...", this, &Explorer::showGvfsConnectDialog);
        }
        const QStringList pinned = QSettings("Arento", "ArentoOS").value("explorer/pinnedFolders").toStringList();
        if (pinned.contains(p))
            m.addAction("Losmaken van Snelle toegang", this, [this, p] { togglePinFolder(p); });
        if (p.startsWith("/media/") || p.startsWith("/mnt/") || p.startsWith("/run/media/")) {
            m.addSeparator();
            m.addAction("Veilig verwijderen (uitwerpen)", this, [this, p] { ejectExternalDrive(p); });
            m.addAction("Formatteren...", this, [this, p] { formatDrive(p); });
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

    // Start page header (Windows 11): "Snelle toegang" folder tiles, then the
    // "Recent | Favorieten | Gedeeld" text tabs above the file list.
    m_homePills = new QWidget(centerWrap);
    m_homePills->setObjectName("homePills");
    auto *hpv = new QVBoxLayout(m_homePills);
    hpv->setContentsMargins(16, 10, 16, 0);
    hpv->setSpacing(6);
    auto *quickTitle = new QLabel("Snelle toegang", m_homePills);
    quickTitle->setObjectName("homeSectionTitle");
    hpv->addWidget(quickTitle);
    auto *quickRow = new QHBoxLayout();
    quickRow->setContentsMargins(0, 0, 0, 4);
    quickRow->setSpacing(6);
    const QList<QPair<QString, QStandardPaths::StandardLocation>> quickFolders = {
        {QStringLiteral("Bureaublad"), QStandardPaths::DesktopLocation},
        {QStringLiteral("Downloads"), QStandardPaths::DownloadLocation},
        {QStringLiteral("Documenten"), QStandardPaths::DocumentsLocation},
        {QStringLiteral("Afbeeldingen"), QStandardPaths::PicturesLocation},
        {QStringLiteral("Muziek"), QStandardPaths::MusicLocation},
        {QStringLiteral("Video's"), QStandardPaths::MoviesLocation},
    };
    for (const auto &qf : quickFolders) {
        const QString folderPath = QStandardPaths::writableLocation(qf.second);
        auto *tile = new QToolButton(m_homePills);
        tile->setObjectName("quickTile");
        tile->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        tile->setIcon(WinIcons::folder(32));
        tile->setIconSize(QSize(32, 32));
        tile->setText(qf.first);
        tile->setToolTip(qf.first + "\nOpgeslagen op deze pc");
        tile->setFixedSize(104, 72);
        tile->setFocusPolicy(Qt::NoFocus);
        tile->setAutoRaise(true);
        connect(tile, &QToolButton::clicked, this, [this, folderPath, title = qf.first] {
            // Open an existing folder directly; create a missing one first and stop on failure
            if (!QFileInfo(folderPath).isDir() && (folderPath.isEmpty() || !QDir().mkpath(folderPath))) {
                QMessageBox::warning(this, title,
                                     QStringLiteral("De map '%1' bestaat niet en kan niet worden gemaakt.")
                                         .arg(QDir::toNativeSeparators(folderPath)));
                return;
            }
            navigate(folderPath);
        });
        quickRow->addWidget(tile);
    }
    quickRow->addStretch();
    hpv->addLayout(quickRow);

    auto *recentTabs = new QHBoxLayout();
    recentTabs->setContentsMargins(0, 0, 0, 0);
    recentTabs->setSpacing(18);
    auto makeHomeTab = [&](const QString &txt, bool active) {
        auto *b = new QPushButton(txt, m_homePills);
        b->setFocusPolicy(Qt::NoFocus);
        b->setProperty("pillActive", active);
        b->setObjectName("homeTab");
        return b;
    };
    auto *pRec = makeHomeTab("Recent", true);
    auto *pFav = makeHomeTab("Favorieten", false);
    auto *pShr = makeHomeTab("Gedeeld", false);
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
    recentTabs->addWidget(pRec);
    recentTabs->addWidget(pFav);
    recentTabs->addWidget(pShr);
    recentTabs->addStretch();
    hpv->addLayout(recentTabs);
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

    m_paneSplitter = new QSplitter(Qt::Horizontal, centerWrap);
    m_paneSplitter->setHandleWidth(2);
    m_paneSplitter->addWidget(m_viewStack);
    auto *splitDragView = new FileDragTreeView(m_paneSplitter);
    splitDragView->dragStarter = [this](QAbstractItemView *v) { startFileDrag(v); };
    m_splitView = splitDragView;
    m_splitView->setModel(m_splitModel);
    for (int column = ExplorerFsModel::kFirstExtraColumn; column < m_splitModel->columnCount(); ++column)
        m_splitView->setColumnHidden(column, true);
    m_splitView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_splitView->setDragEnabled(true);
    m_splitView->setAcceptDrops(true);
    m_splitView->setDragDropMode(QAbstractItemView::DragDrop);
    m_splitView->viewport()->installEventFilter(this);
    m_splitView->installEventFilter(this);
    m_splitView->setItemsExpandable(false);
    m_splitView->setRootIsDecorated(false);
    m_splitView->sortByColumn(0, Qt::AscendingOrder);
    m_splitView->setSortingEnabled(true);
    m_splitView->setUniformRowHeights(true);
    m_splitView->setIconSize(QSize(20, 20));
    m_splitView->header()->setSectionsMovable(true);
    m_splitView->header()->setStretchLastSection(true);
    connect(m_splitView, &QTreeView::doubleClicked, this,
            [this](const QModelIndex &idx) { openInView(m_splitView, idx); });
    m_splitView->hide();
    m_paneSplitter->addWidget(m_splitView);
    // Remember which pane the user worked in last: Ctrl+C, Ctrl+Shift+C, Delete, F2 ... act there
    m_focusConn = connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        if (!now || !m_splitView) return;
        if (now == m_splitView || m_splitView->isAncestorOf(now))
            setSplitPaneActive(true);
        else if (now == m_view || now == m_treeView || m_view->isAncestorOf(now) || m_treeView->isAncestorOf(now)
                 || (m_groupedTree && (now == m_groupedTree || m_groupedTree->isAncestorOf(now))))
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

    // Status bar: "28 items" at the left, the Details / Grote pictogrammen toggles at the right
    auto *statusRow = new QWidget(this);
    statusRow->setObjectName("statusRow");
    statusRow->setAttribute(Qt::WA_StyledBackground, true);
    auto *srl = new QHBoxLayout(statusRow);
    srl->setContentsMargins(0, 0, 8, 0);
    srl->setSpacing(2);
    m_status->setObjectName("statusBar");
    m_viewDetailsBtn = new QPushButton("☰", statusRow);
    m_viewDetailsBtn->setToolTip("Informatie over elk item in het venster weergeven");
    m_viewTilesBtn = new QPushButton("▦", statusRow);
    m_viewTilesBtn->setToolTip("Items weergeven met grote miniaturen");
    for (auto *b : {m_viewDetailsBtn, m_viewTilesBtn}) {
        b->setObjectName("statusViewBtn");
        b->setCheckable(true);
        b->setFixedSize(26, 22);
        b->setFocusPolicy(Qt::NoFocus);
    }
    setFluentButton(m_viewDetailsBtn, "multitask", "", "Details");
    setFluentButton(m_viewTilesBtn, "view", "", "Grote pictogrammen");
    connect(m_viewDetailsBtn, &QPushButton::clicked, this, [this] { setViewMode(3); });
    connect(m_viewTilesBtn, &QPushButton::clicked, this, [this] { setViewMode(0); });
    srl->addWidget(m_status, 1);
    srl->addWidget(m_viewDetailsBtn);
    srl->addWidget(m_viewTilesBtn);
    syncViewToggles();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(tabStrip);
    layout->addWidget(navBar);
    layout->addWidget(cmdBar);
    layout->addWidget(split, 1);
    layout->addWidget(statusRow);

    connect(m_back, &QPushButton::clicked, this, &Explorer::goBack);
    connect(m_forward, &QPushButton::clicked, this, &Explorer::goForward);
    connect(m_up, &QPushButton::clicked, this, &Explorer::goUp);
    connect(m_refresh, &QPushButton::clicked, this, &Explorer::refreshView);
    // Keyboard navigation advertised in the tooltips (F5 is handled in keyPressEvent)
    const QList<QPair<QKeySequence, void (Explorer::*)()>> navShortcuts = {
        {QKeySequence(Qt::ALT | Qt::Key_Left), &Explorer::goBack},
        {QKeySequence(Qt::ALT | Qt::Key_Right), &Explorer::goForward},
        {QKeySequence(Qt::ALT | Qt::Key_Up), &Explorer::goUp},
    };
    for (const auto &ns : navShortcuts) {
        auto *sc = new QShortcut(ns.first, this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, ns.second);
    }
    // Real shortcuts, not keyPressEvent(): the file view would use some of these keys itself.
    // A text field keeps Backspace, Shift+Delete and its other editing keys.
    auto addShortcut = [this](const QKeySequence &keys, std::function<void()> run) {
        auto *sc = new QShortcut(keys, this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, [run] { run(); });
    };
    // Ctrl+Shift+1..8 in the order of Windows: from extra large icons to content
    static constexpr int kViewKeys[] = {5, 0, 1, 4, 2, 3, 6, 7};
    for (int n = 0; n < 8; ++n)
        addShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | static_cast<Qt::Key>(Qt::Key_1 + n)), [this, n] { setViewMode(kViewKeys[n]); });
    addShortcut(QKeySequence(Qt::Key_Backspace), [this] { goBack(); });
    addShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Delete), [this] { deletePermanently(); });
    addShortcut(QKeySequence(Qt::ALT | Qt::Key_D), [this] { focusAddressBar(); });
    addShortcut(QKeySequence(Qt::Key_F4), [this] { focusAddressBar(); });
    addShortcut(QKeySequence(Qt::Key_F6), [this] { focusNextPane(); });
    addShortcut(QKeySequence(Qt::Key_F11), [this] { toggleFullScreen(); });
    addShortcut(QKeySequence(Qt::CTRL | Qt::Key_Tab), [this] { stepTab(+1); });
    addShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab), [this] { stepTab(-1); });
    for (int n = 1; n <= 9; ++n) {
        // Ctrl+9 is the last tab, like in Windows and in browsers
        addShortcut(QKeySequence(Qt::CTRL | static_cast<Qt::Key>(Qt::Key_0 + n)), [this, n] {
            const int index = n == 9 ? m_tabs->count() - 1 : n - 1;
            if (index < m_tabs->count())
                m_tabs->setCurrentIndex(index);
        });
    }
    // Ctrl+W while the tab bar has focus: the strip lives in the WinWindow title bar, so the
    // key would never reach Explorer::keyPressEvent(). The shortcut belongs to the strip and
    // travels with it between the title bar and Explorer's own layout.
    // Let WinWindow::focusContent() hand the opening focus to Explorer (-> file view), not the search box
    setFocusPolicy(Qt::ClickFocus);
    setProperty("arentoFocusSelf", true);
    // QLineEdit consumes Ctrl+E itself (end of line on X11): catch it in an event filter
    m_searchEdit->installEventFilter(this);
    m_pathEdit->installEventFilter(this);
    // Same for Ctrl+E / Ctrl+F (search box)
    for (const QKeySequence &seq : {QKeySequence(Qt::CTRL | Qt::Key_E), QKeySequence(Qt::CTRL | Qt::Key_F)}) {
        auto *searchSc = new QShortcut(seq, m_tabStrip.data());
        searchSc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(searchSc, &QShortcut::activated, this, [this] {
            m_searchEdit->setFocus(Qt::ShortcutFocusReason);
            m_searchEdit->selectAll();
        });
    }
    auto *closeTabShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_W), m_tabStrip.data());
    closeTabShortcut->setObjectName(QStringLiteral("closeTabShortcut"));
    closeTabShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(closeTabShortcut, &QShortcut::activated, this, [this] {
        if (m_tabs)
            closeTab(m_tabs->currentIndex());
    });
    auto *typedPaths = new QStringListModel(QSettings("Arento", "ArentoOS").value("explorer/typedPaths").toStringList(), this);
    auto *completer = new QCompleter(typedPaths, m_pathEdit);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    m_pathEdit->setCompleter(completer);
    connect(m_pathEdit, &QLineEdit::returnPressed, this, [this, typedPaths] {
        const QString typed = m_pathEdit->text().trimmed();
        m_pathStack->setCurrentIndex(0);
        if (WinParity::isTerminalCommand(typed)) {
            const QString dir = currentDirPath();
            m_pathEdit->setText(m_currentPath);
            if (!AppProcess::launch("terminal", {}, dir))
                QProcess::startDetached("x-terminal-emulator", {"--working-directory=" + dir});
            return;
        }
        const QString target = pathForDriveInput(WinParity::expandVariables(typed, QDir::homePath()), mountPointsOf(driveVolumes()));
        navigate(target);
        if (isVirtualUri(target) || QFileInfo(target).isDir()) {
            QSettings cfg("Arento", "ArentoOS");
            typedPaths->setStringList(WinParity::withRecent(cfg.value("explorer/typedPaths").toStringList(), target, 25));
            cfg.setValue("explorer/typedPaths", typedPaths->stringList());
        }
    });
    connect(m_pathEdit, &QLineEdit::editingFinished, this, [this] {
        m_pathStack->setCurrentIndex(0);
    });
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
        m_typed = WinParity::parseSearch(t);
        m_searchQuery = m_typed.text;
        m_contentSearch = false;
        applyNameFilters();
    });
    connect(m_places, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) {
        const QString p = it->data(Qt::UserRole).toString();
        if (p.isEmpty()) return;
        if (p == kGvfsConnectUri) {
            showGvfsConnectDialog();
            return;
        }
        if (p.startsWith(kLockedUriPrefix)) {
            unlockVolume(p.mid(kLockedUriPrefix.size()));
            return;
        }
        if (p.startsWith(kSavedSearchUriPrefix)) {
            openSavedSearch(p.mid(kSavedSearchUriPrefix.size()).toInt());
            return;
        }
        if (!isVirtualUri(p))
            QDir().mkpath(p);
        navigate(p);
    });
    for (ExplorerFsModel *model : {m_model, m_splitModel}) {
        connect(model, &QFileSystemModel::fileRenamed, this, [this](const QString &dir, const QString &oldName, const QString &newName) {
            UndoEntry u;
            u.kind = UndoEntry::Rename;
            u.pairs.append({QDir(dir).filePath(oldName), QDir(dir).filePath(newName)});
            m_undoStack.append(u);
            m_redoStack.clear();
            const QString problem = WinParity::windowsNameProblem(newName);
            if (!problem.isEmpty())
                m_status->setText(QString("Let op: Windows kan deze naam niet gebruiken (%1).").arg(problem));
        });
        connect(model, &QFileSystemModel::directoryLoaded, this, &Explorer::updateStatus);
    }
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

    setDarkTheme(false);
    applyFolderOptions();
    const QSettings startCfg("Arento", "ArentoOS");
    if (startPath.isEmpty() && startCfg.value("explorer/restoreTabs", false).toBool()) {
        for (const QString &path : startCfg.value("explorer/lastTabs").toStringList()) {
            if (isVirtualUri(path) || QFileInfo(path).isDir())
                addTab(path);
        }
        if (m_tabs->count() > 0)
            return;
    }
    const QString startPage = startCfg.value("explorer/startPage").toString();
    addTab(!startPath.isEmpty() ? startPath : startPage == QLatin1String("pc") ? kThisPcUri
           : startPage == QLatin1String("downloads") ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : QDir::homePath());
}

Explorer::~Explorer()
{
    // Children are deleted after this body; focus moves then must not reach the lambda
    QObject::disconnect(m_focusConn);
    QSettings cfg("Arento", "ArentoOS");
    if (cfg.value("explorer/restoreTabs", false).toBool()) {
        QStringList open;
        for (const TabState &st : std::as_const(m_tabStates)) {
            if (st.pos >= 0 && st.pos < st.history.size())
                open << st.history.at(st.pos);
        }
        cfg.setValue("explorer/lastTabs", open.mid(0, 20));
    }
    // The tab strip may live in the WinWindow title bar (not our child): take it along
    if (m_tabStrip && !isAncestorOf(m_tabStrip))
        delete m_tabStrip.data();
}

void Explorer::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_tabStripInTitleBar)
        embedTabStripInTitleBar();
    // Windows 11 opens with focus in the file list, not in the search box (which would
    // otherwise be the first focusable widget). Only the first show: later shows keep focus.
    if (!m_initialFocusDone) {
        m_initialFocusDone = true;
        focusFileView();
    }
}

void Explorer::focusFileView()
{
    QWidget *v = m_viewStack->currentIndex() == 5 ? static_cast<QWidget *>(m_groupedTree)
                                                  : static_cast<QWidget *>(activeView());
    if (v)
        v->setFocus(Qt::OtherFocusReason);
}

void Explorer::focusInEvent(QFocusEvent *event)
{
    // WinWindow::focusContent() hands the focus to Explorer itself (arentoFocusSelf); pass it
    // on to the file view so that no search box shows a cursor, like Windows 11.
    QWidget::focusInEvent(event);
    // Also for clicks on NoFocus buttons: the file view keeps the keyboard. An active split
    // pane stays active, so Kopiëren etc. still act on its selection.
    if (m_splitView && m_splitViewVisible && m_splitPaneFocused)
        m_splitView->setFocus(Qt::OtherFocusReason);
    else
        focusFileView();
}

bool Explorer::event(QEvent *event)
{
    // Before (and after) Explorer moves to another parent, e.g. when its window is merged as a
    // tab into another window ("Samenvoegen als tabblad") or gets tabbed content itself, the tab
    // strip must leave the old title bar: that title bar may be deleted with its window, or
    // would keep showing Explorer's tabs while another tab is active.
    if (event->type() == QEvent::ParentAboutToChange || event->type() == QEvent::ParentChange)
        reclaimTabStrip();
    return QWidget::event(event);
}

void Explorer::reclaimTabStrip()
{
    if (!m_tabStripInTitleBar)
        return;
    m_tabStripInTitleBar = false;
    if (!m_tabStrip)
        return;
    if (QWidget *oldHost = m_tabStrip->parentWidget()) {
        if (QLayout *hostLayout = oldHost->layout())
            hostLayout->removeWidget(m_tabStrip);
        // setTitleBarContent() hid the title label and enlarged the bar: restore WinWindow's
        // own title bar (as recorded before embedding) so it does not stay empty above the tabs
        auto *oldFrame = qobject_cast<WinWindow *>(oldHost->parentWidget());
        if (oldFrame && oldHost->objectName() == QLatin1String("titleBar")) {
            if (m_savedTitleBar.valid && m_savedTitleBar.bar == oldHost) {
                // Toggling PiP since embedding already gave the bar and its buttons the sizes of
                // the current mode (26 px compact or 36 px normal): only restore the recorded
                // sizes when they belong to that same mode
                if (m_savedTitleBar.pip == oldFrame->isPictureInPicture()) {
                    oldHost->setMaximumHeight(QWIDGETSIZE_MAX);
                    oldHost->setMinimumHeight(m_savedTitleBar.minHeight);
                    oldHost->setMaximumHeight(m_savedTitleBar.maxHeight);
                    for (const auto &saved : std::as_const(m_savedTitleBar.buttons)) {
                        if (QWidget *btn = saved.first.data()) {
                            btn->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
                            btn->setMinimumSize(saved.second.first);
                            btn->setMaximumSize(saved.second.second);
                        }
                    }
                }
                if (m_savedTitleBar.hasMargins && oldHost->layout())
                    oldHost->layout()->setContentsMargins(m_savedTitleBar.margins);
            }
            if (auto *label = oldHost->findChild<QLabel *>(QStringLiteral("titleLabel"),
                                                           Qt::FindDirectChildrenOnly))
                label->show();
        }
    }
    m_savedTitleBar = SavedTitleBar();
    m_tabStrip->setParent(this);
    m_tabStrip->setFixedHeight(40);
    if (auto *vl = qobject_cast<QVBoxLayout *>(layout()))
        vl->insertWidget(0, m_tabStrip);
    applyTabStripStyle();
    m_tabStrip->show();
}

bool Explorer::embedTabStripInTitleBar()
{
    if (m_tabStripInTitleBar)
        return true;
    if (!m_tabStrip)
        return false;
    // Only when Explorer is the sole, direct content of its window: not a tab merged into
    // another window and not the first tab of a window that received tabbed content
    auto *frame = qobject_cast<WinWindow *>(parentWidget());
    if (!frame || frame->contentWidget() != this || frame->tabCount() > 1)
        return false;
    if (layout())
        layout()->removeWidget(m_tabStrip);
    m_tabStrip->setMinimumHeight(0);
    m_tabStrip->setMaximumHeight(QWIDGETSIZE_MAX);
    // Record the title bar's own geometry so reclaimTabStrip() can restore it exactly
    m_savedTitleBar = SavedTitleBar();
    if (auto *bar = frame->findChild<QWidget *>(QStringLiteral("titleBar"), Qt::FindDirectChildrenOnly)) {
        m_savedTitleBar.bar = bar;
        m_savedTitleBar.valid = true;
        m_savedTitleBar.pip = frame->isPictureInPicture();
        m_savedTitleBar.minHeight = bar->minimumHeight();
        m_savedTitleBar.maxHeight = bar->maximumHeight();
        if (QLayout *barLayout = bar->layout()) {
            m_savedTitleBar.hasMargins = true;
            m_savedTitleBar.margins = barLayout->contentsMargins();
        }
        const auto buttons = bar->findChildren<QPushButton *>(QString(), Qt::FindDirectChildrenOnly);
        for (QPushButton *btn : buttons)
            m_savedTitleBar.buttons.append(
                qMakePair(QPointer<QWidget>(btn), qMakePair(btn->minimumSize(), btn->maximumSize())));
    }
    m_tabStripInTitleBar = true;
    frame->setTitleBarContent(m_tabStrip);
    applyTabStripStyle();
    FluentFont::retint(m_tabStrip, m_dark);
    m_tabStrip->show();
    return true;
}

QString Explorer::currentTabTitle() const
{
    return m_tabs ? m_tabs->tabText(m_tabs->currentIndex()) : QString();
}

QStringList Explorer::navigationItemTexts() const
{
    QStringList out;
    for (int i = 0; i < m_places->count(); ++i) {
        const QListWidgetItem *it = m_places->item(i);
        if (!it->data(kNavSeparatorRole).toBool())
            out << it->text();
    }
    return out;
}

QList<QPair<QString, QString>> Explorer::navigationItems() const
{
    QList<QPair<QString, QString>> out;
    for (int i = 0; i < m_places->count(); ++i) {
        const QListWidgetItem *it = m_places->item(i);
        if (!it->data(kNavSeparatorRole).toBool())
            out.append({it->text(), it->data(Qt::UserRole).toString()});
    }
    return out;
}

QChar Explorer::driveLetterFor(const QString &mountPoint, const QStringList &mountPoints)
{
    if (mountPoint == QLatin1String("/"))
        return QLatin1Char('C');
    QStringList others = mountPoints;
    others.removeAll(QStringLiteral("/"));
    others.removeDuplicates();
    others.sort();
    const int idx = others.indexOf(mountPoint);
    if (idx < 0 || idx > 'Z' - 'D')
        return QChar();
    return QChar(static_cast<char16_t>(u'D' + idx));
}

QString Explorer::driveDisplayName(const QString &mountPoint, const QString &label,
                                   const QStringList &mountPoints)
{
    QString name;
    if (mountPoint == QLatin1String("/"))
        name = QStringLiteral("Lokale schijf");
    else
        name = label.trimmed().isEmpty() ? QStringLiteral("Gegevens") : label.trimmed();
    const QChar letter = driveLetterFor(mountPoint, mountPoints);
    if (letter.isNull())
        return name;
    return QStringLiteral("%1 (%2:)").arg(name, QString(letter));
}

QString Explorer::pathForDriveInput(const QString &typed, const QStringList &mountPoints)
{
    if (typed.size() < 2 || typed.at(1) != QLatin1Char(':') || !typed.at(0).isLetter()
        || (typed.size() > 2 && typed.at(2) != QLatin1Char('\\') && typed.at(2) != QLatin1Char('/')))
        return typed;
    const QChar letter = typed.at(0).toUpper();
    // Resolve "." and ".." against the drive's own root so "D:\\.." never escapes D:
    QString raw = typed.mid(2);
    raw.replace(QLatin1Char('\\'), QLatin1Char('/'));
    QStringList parts;
    for (const QString &seg : raw.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (seg == QLatin1String("."))
            continue;
        if (seg == QLatin1String("..")) {
            if (!parts.isEmpty())
                parts.removeLast();
        } else {
            parts.append(seg);
        }
    }
    const QString rest = parts.isEmpty() ? QStringLiteral("/") : (QLatin1Char('/') + parts.join(QLatin1Char('/')));
    if (letter == QLatin1Char('C'))
        return rest;
    for (const QString &mount : mountPoints) {
        if (driveLetterFor(mount, mountPoints) == letter)
            return QDir::cleanPath(parts.isEmpty() ? mount : (mount + rest));
    }
    return typed;
}

void Explorer::applyTabStripStyle()
{
    if (!m_tabStrip)
        return;
    const bool dark = m_dark;
    // The selected tab uses the address row's colour so both read as one surface
    const QString navBg = dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#f8f9fb");
    const QString stripBg = m_tabStripInTitleBar ? QStringLiteral("transparent")
                                                 : (dark ? QStringLiteral("#202020") : QStringLiteral("#e8edf2"));
    const QString text = dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a");
    const QString muted = dark ? QStringLiteral("#c5c5c5") : QStringLiteral("#3f3f46");
    const QString sep = dark ? QStringLiteral("rgba(255,255,255,40)") : QStringLiteral("rgba(0,0,0,38)");
    const QString hover = dark ? QStringLiteral("rgba(255,255,255,18)") : QStringLiteral("rgba(0,0,0,14)");
    m_tabStrip->setStyleSheet(QStringLiteral(
        "QWidget#tabStrip { background: %1; border: none; }"
        "QTabBar { background: transparent; border: none; }"
        "QTabBar::tab { background: transparent; color: %2; border: none; height: 40px;"
        " padding: 0px 4px 0px 10px; min-width: 150px; max-width: 240px; font-size: 12px; }"
        "QTabBar::tab:selected { background: %3; color: %4; border-top-left-radius: 8px;"
        " border-top-right-radius: 8px; }"
        "QTabBar::tab:!selected { margin-top: 6px; margin-bottom: 6px; border-right: 1px solid %5; }"
        "QTabBar::tab:!selected:hover { background: %6; border-radius: 6px; border-right-color: transparent; }"
        "QTabBar QToolButton { background: %3; border: none; border-radius: 4px; }"
        "QPushButton#newTabBtn { background: transparent; border: none; border-radius: 6px; padding: 0px; }"
        "QPushButton#newTabBtn:hover { background: %6; }"
        "QPushButton#tabCloseBtn { background: transparent; border: none; border-radius: 4px; padding: 0px; }"
        "QPushButton#tabCloseBtn:hover { background: %6; }")
        .arg(stripBg, muted, navBg, text, sep, hover));
    FluentFont::retint(m_tabStrip, dark);
}

void Explorer::syncViewToggles()
{
    // Deze pc, Galerij, Netwerk and tag pages have no file view: nothing to toggle there
    const bool fileView = !isVirtualUri(m_currentPath);
    if (m_viewDetailsBtn) {
        m_viewDetailsBtn->setEnabled(fileView);
        m_viewDetailsBtn->setChecked(fileView && m_viewMode == 3);
    }
    if (m_viewTilesBtn) {
        m_viewTilesBtn->setEnabled(fileView);
        m_viewTilesBtn->setChecked(fileView && m_viewMode == 0);
    }
}

void Explorer::addGroupBySubmenu(QMenu *menu)
{
    QMenu *group = menu->addMenu("Groeperen op");
    auto addMode = [this, group](const QString &label, GroupByMode mode) {
        QAction *a = group->addAction(label);
        a->setCheckable(true);
        a->setChecked(m_groupByMode == mode);
        connect(a, &QAction::triggered, this, [this, mode] { setGroupByMode(mode); });
    };
    addMode(QStringLiteral("Naam"), GroupByMode::Name);
    addMode(QStringLiteral("Gewijzigd op"), GroupByMode::Date);
    addMode(QStringLiteral("Type"), GroupByMode::Type);
    addMode(QStringLiteral("Grootte"), GroupByMode::Size);
    group->addSeparator();
    addMode(QStringLiteral("(Geen)"), GroupByMode::None);
}

void Explorer::populateMoreMenu(QMenu *m)
{
    // Windows 11 "Meer weergeven" menu, plus what used to be extra command bar buttons
    // (Groeperen, Selectie, Split) and the "Inhoud" search toggle.
    const QColor ink = m_dark ? QColor("#f3f3f3") : QColor("#1a1a1a");
    auto withIcon = [&ink](QAction *a, const QString &glyph) {
        a->setIcon(WinIcons::fluentGlyph(glyph, 16, ink));
        return a;
    };
    withIcon(m->addAction("Ongedaan maken\tCtrl+Z", this, &Explorer::undoLastAction), QStringLiteral("undo"));
    withIcon(m->addAction("Opnieuw\tCtrl+Y", this, &Explorer::redoLastAction), QStringLiteral("redo"));
    m->addSeparator();
    withIcon(m->addAction("Vastmaken aan Snelle toegang", this, [this] {
        if (!isVirtualUri(m_currentPath))
            togglePinFolder(m_currentPath);
    }), QStringLiteral("pin"));
    m->addSeparator();
    withIcon(m->addAction("Alles selecteren\tCtrl+A", this, [this] {
        if (auto *v = focusedFileView()) v->selectAll();
    }), QStringLiteral("select_all"));
    m->addAction("Niets selecteren", this, [this] {
        if (auto *v = focusedFileView()) v->clearSelection();
    });
    m->addAction("Selectie omkeren", this, [this] {
        auto *v = focusedFileView();
        if (!v || !v->selectionModel() || !v->model())
            return;
        const QModelIndex root = v->rootIndex();
        const int rows = v->model()->rowCount(root);
        if (rows <= 0)
            return;
        const QItemSelection all(v->model()->index(0, 0, root),
                                 v->model()->index(rows - 1, v->model()->columnCount(root) - 1, root));
        v->selectionModel()->select(all, QItemSelectionModel::Toggle);
    });
    m->addSeparator();
    addGroupBySubmenu(m);
    QAction *chkAct = withIcon(m->addAction("Selectievakjes voor items"), QStringLiteral("checkbox"));
    chkAct->setCheckable(true);
    chkAct->setChecked(m_itemCheckboxes);
    connect(chkAct, &QAction::triggered, this, &Explorer::setItemCheckboxesEnabled);
    QAction *splitAct = withIcon(m->addAction("Gesplitste weergave\tCtrl+Shift+D"), QStringLiteral("details"));
    splitAct->setCheckable(true);
    splitAct->setChecked(m_splitViewVisible);
    connect(splitAct, &QAction::triggered, this, [this] { toggleSplitView(); });
    withIcon(m->addAction("Opties", this, &Explorer::showFolderOptions), QStringLiteral("settings"));
    QAction *contentAct = withIcon(m->addAction("Zoeken in bestandsinhoud"), QStringLiteral("search"));
    contentAct->setCheckable(true);
    contentAct->setChecked(m_contentSearchMode);
    connect(contentAct, &QAction::triggered, this, [this](bool on) {
        m_contentSearchMode = on;
        ++*m_searchGeneration;
        m_contentSearch = false;
        if (!on) applyNameFilters();
        m_status->setText(on ? "Zoeken in bestandsinhoud: typ een term en druk op Enter"
                             : "Zoeken op bestandsnaam");
    });
    if (!m_searchEdit->text().trimmed().isEmpty() && !isVirtualUri(m_currentPath))
        withIcon(m->addAction("Zoekopdracht opslaan", this, &Explorer::saveSearch), QStringLiteral("pin"));
    m->addSeparator();
    withIcon(m->addAction("Comprimeren naar ZIP-bestand", this, &Explorer::compressSelected), QStringLiteral("zip"));
    withIcon(m->addAction("Schijfruimte analyseren...", this, [this] { openDiskTreemap(currentDirPath()); }),
             QStringLiteral("storage"));
    withIcon(m->addAction("Netwerkverbinding toevoegen...", this, &Explorer::showGvfsConnectDialog),
             QStringLiteral("network"));
    m->addAction("Contextmenu aanpassen...", this, &Explorer::showCustomizeContextMenuDialog);
    m->addSeparator();
    withIcon(m->addAction("Eigenschappen\tAlt+Enter", this, &Explorer::showProperties), QStringLiteral("properties"));
}

QStringList Explorer::moreMenuActionTexts()
{
    QMenu m(this);
    populateMoreMenu(&m);
    QStringList out;
    for (QAction *a : m.actions()) {
        if (!a->isSeparator())
            out << a->text().section(QLatin1Char('\t'), 0, 0);
    }
    return out;
}

void Explorer::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(
            "Explorer { background: #191919; }"
            "QWidget { color: #f3f3f3; }"
            "QWidget#navBar, QWidget#cmdBar { background: #2c2c2c; border-bottom: 1px solid #383838; }"
            "QFrame#cmdSep { background: #484848; border: none; }"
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
            "QLabel#homeSectionTitle { font-size: 13px; font-weight: 600; color: #ffffff; }"
            "QToolButton#quickTile { background: transparent; border: 1px solid transparent; border-radius: 6px; padding: 4px; font-size: 12px; color: #f3f3f3; }"
            "QToolButton#quickTile:hover { background: rgba(255,255,255,14); border-color: rgba(255,255,255,20); }"
            "QPushButton#homeTab { background: transparent; border: none; border-bottom: 2px solid transparent; border-radius: 0px; padding: 6px 2px; font-size: 12px; color: #b4b4b4; }"
            "QPushButton#homeTab:hover { color: #ffffff; background: transparent; }"
            "QPushButton#homeTab[pillActive=\"true\"] { color: #ffffff; border-bottom: 2px solid #60cdff; }"
            "QPushButton#actionBtn { background: #0067c0; color: #ffffff; border-radius: 6px; padding: 5px 12px; font-size: 12px; font-weight: bold; }"
            "QPushButton#dangerBtn { background: #c42b1c; color: #ffffff; border-radius: 6px; padding: 5px 12px; font-size: 12px; font-weight: bold; }"
            "QWidget#homePills { background: #191919; border-bottom: 1px solid #2d2d2d; }"
            "QWidget#trashBar { background: #1e293b; border-bottom: 1px solid #334155; }"
            "QSplitter::handle { background: #2d2d2d; width: 1px; }"
            "QListWidget { background: #202020; border: none; outline: none; padding: 6px; }"
            "QListWidget::item { padding: 6px 8px; border-radius: 6px; font-size: 12px; color: #f3f3f3; }"
            "QListWidget::item:selected { background: #333333; }"
            "QListWidget::item:hover:!selected { background: rgba(255,255,255,12); }"
            "QListView, QTreeView, QScrollArea { background: #191919; border: none; outline: none; color: #f3f3f3; }"
            "QListView::item:selected, QTreeView::item:selected { background: #2d4a66; color: #ffffff; border-radius: 5px; }"
            "QListView::item:hover:!selected, QTreeView::item:hover:!selected { background: rgba(255,255,255,12); border-radius: 5px; }"
            "QHeaderView::section { background: #202020; color: #cccccc; border: none; border-bottom: 1px solid #333333; padding: 6px 8px; font-size: 12px; }"
            "QWidget#detailsPane { background: #202020; border-left: 1px solid #333333; }"
            "QLabel#detTitle { font-size: 13px; font-weight: bold; color: #ffffff; }"
            "QLabel#detMeta { font-size: 11px; color: #b4b4b4; }"
            "QWidget#statusRow { background: #202020; border-top: 1px solid #333333; }"
            "QLabel#statusBar { color: #b4b4b4; padding: 5px 14px; font-size: 11px; background: transparent; }"
            "QPushButton#statusViewBtn { padding: 0px; border-radius: 4px; }"
            "QPushButton#statusViewBtn:checked { background: rgba(255,255,255,24); }");
    } else {
        setStyleSheet(
            "Explorer { background: #ffffff; }"
            "QWidget { color: #1a1a1a; }"
            "QWidget#navBar, QWidget#cmdBar { background: #f8f9fb; border-bottom: 1px solid #e5e7eb; }"
            "QFrame#cmdSep { background: #d8dbe0; border: none; }"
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
            "QLabel#homeSectionTitle { font-size: 13px; font-weight: 600; color: #1a1a1a; }"
            "QToolButton#quickTile { background: transparent; border: 1px solid transparent; border-radius: 6px; padding: 4px; font-size: 12px; color: #1a1a1a; }"
            "QToolButton#quickTile:hover { background: rgba(0,0,0,8); border-color: rgba(0,0,0,12); }"
            "QPushButton#homeTab { background: transparent; border: none; border-bottom: 2px solid transparent; border-radius: 0px; padding: 6px 2px; font-size: 12px; color: #5f5f5f; }"
            "QPushButton#homeTab:hover { color: #1a1a1a; background: transparent; }"
            "QPushButton#homeTab[pillActive=\"true\"] { color: #1a1a1a; border-bottom: 2px solid #0067c0; }"
            "QPushButton#actionBtn { background: #0067c0; color: #ffffff; border-radius: 6px; padding: 5px 12px; font-size: 12px; font-weight: bold; }"
            "QPushButton#dangerBtn { background: #c42b1c; color: #ffffff; border-radius: 6px; padding: 5px 12px; font-size: 12px; font-weight: bold; }"
            "QWidget#homePills { background: #ffffff; border-bottom: 1px solid #f0f0f4; }"
            "QWidget#trashBar { background: #eff6ff; border-bottom: 1px solid #bfdbfe; }"
            "QSplitter::handle { background: #e5e7eb; width: 1px; }"
            "QListWidget { background: #f5f6f8; border: none; outline: none; padding: 6px; }"
            "QListWidget::item { padding: 6px 8px; border-radius: 6px; font-size: 12px; color: #1a1a1a; }"
            "QListWidget::item:selected { background: #e1e8f0; }"
            "QListWidget::item:hover:!selected { background: rgba(0,0,0,8); }"
            "QListView, QTreeView, QScrollArea { background: #ffffff; border: none; outline: none; color: #1a1a1a; }"
            "QListView { padding: 8px; }"
            "QListView::item:selected, QTreeView::item:selected { background: #e5f1fb; color: #1a1a1a; border-radius: 6px; }"
            "QListView::item:hover:!selected, QTreeView::item:hover:!selected { background: rgba(0,0,0,7); border-radius: 6px; }"
            "QHeaderView::section { background: #f8f9fb; color: #52525b; border: none; border-bottom: 1px solid #e5e7eb; padding: 6px 8px; font-size: 12px; }"
            "QWidget#detailsPane { background: #f8f9fb; border-left: 1px solid #e5e7eb; }"
            "QLabel#detTitle { font-size: 13px; font-weight: bold; color: #1a1a1a; }"
            "QLabel#detMeta { font-size: 11px; color: #52525b; }"
            "QWidget#statusRow { background: #f5f6f8; border-top: 1px solid #e5e7eb; }"
            "QLabel#statusBar { color: #52525b; padding: 5px 14px; font-size: 11px; background: transparent; }"
            "QPushButton#statusViewBtn { padding: 0px; border-radius: 4px; }"
            "QPushButton#statusViewBtn:checked { background: rgba(0,0,0,12); }");
    }
    m_places->setProperty("navDark", dark);
    m_places->viewport()->update();
    applyTabStripStyle();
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
    if (qobject_cast<QLineEdit *>(watched) && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->modifiers() == Qt::ControlModifier && (ke->key() == Qt::Key_E || ke->key() == Qt::Key_F)) {
            m_searchEdit->setFocus(Qt::ShortcutFocusReason);
            m_searchEdit->selectAll();
            return true;
        }
    }
    if (event->type() == QEvent::KeyPress
        && (watched == m_view || watched == m_treeView || (m_splitView && watched == m_splitView))) {
        auto *ke = static_cast<QKeyEvent *>(event);
        const Qt::KeyboardModifiers mods = ke->modifiers() & ~Qt::KeypadModifier;
        const bool menuKey = (ke->key() == Qt::Key_Menu && mods == Qt::NoModifier)
                             || (ke->key() == Qt::Key_F10 && mods == Qt::ShiftModifier);
        if (menuKey) {
            openClassicContextMenuFromKeyboard(qobject_cast<QAbstractItemView *>(watched));
            return true;
        }
    }
    if (event->type() == QEvent::KeyPress
        && (watched == m_view || watched == m_treeView || watched == m_groupedTree
            || (m_splitView && watched == m_splitView))) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
            && (ke->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier) {
            if (watched == m_groupedTree) {
                openGroupedItem(m_groupedTree->currentItem());
                return true;
            }
            auto *view = static_cast<QAbstractItemView *>(watched);
            // This Enter ends a rename: the editor passes it on to the view
            if (auto *editor = qobject_cast<QLineEdit *>(QApplication::focusWidget())) {
                if (view->isAncestorOf(editor))
                    return true;
            }
            QList<QPersistentModelIndex> selected;
            for (const QModelIndex &i : view->selectionModel()->selectedIndexes()) {
                if (i.column() == 0) selected << i;
            }
            if (selected.isEmpty() && view->currentIndex().isValid())
                selected << view->currentIndex().siblingAtColumn(0);
            // Several items: folders open in their own tabs, so none of them replaces the others
            const bool several = selected.size() > 1;
            QStringList folders;
            for (const QPersistentModelIndex &i : selected) {
                if (several && isDirAt(i)) folders << filePathOf(i);
                else openInView(view, i);
            }
            for (const QString &folder : folders)
                addTab(folder);
            return true;
        }
    }
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop) {
        const bool fileViewport = watched == m_view->viewport() || watched == m_treeView->viewport()
            || (m_splitView && watched == m_splitView->viewport()) || watched == m_places->viewport();
        if (fileViewport)
            return handleFileDropEvent(watched, event);
    }
    // Navigation pane: the chevron in front of "Deze pc" folds the drive list in/out
    if (event->type() == QEvent::MouseButtonPress && watched == m_places->viewport()) {
        auto *me = static_cast<QMouseEvent *>(event);
        const QPoint pt = me->position().toPoint();
        QListWidgetItem *it = m_places->itemAt(pt);
        if (me->button() == Qt::LeftButton && it && it->data(kNavExpandRole).isValid()) {
            const QRect r = m_places->visualItemRect(it);
            const int chevronRight = r.left() + it->data(kNavDepthRole).toInt() * kNavIndentPx + kNavChevronPx;
            if (pt.x() <= chevronRight + 2 && it->data(Qt::UserRole).toString() == kThisPcUri) {
                m_thisPcExpanded = !m_thisPcExpanded;
                QSettings("Arento", "ArentoOS").setValue("explorer/navThisPcExpanded", m_thisPcExpanded);
                QTimer::singleShot(0, this, &Explorer::rebuildPlaces);
                return true;
            }
        }
    }
    if (event->type() == QEvent::Wheel && (watched == m_view->viewport() || watched == m_treeView->viewport())) {
        auto *we = static_cast<QWheelEvent *>(event);
        if ((we->modifiers() & Qt::ControlModifier) && we->angleDelta().y() != 0) {
            stepViewMode(we->angleDelta().y() > 0 ? 1 : -1);
            return true;
        }
    }
    if (event->type() == QEvent::MouseButtonRelease) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::MiddleButton) {
            QAbstractItemView *view = nullptr;
            if (watched == m_view->viewport()) view = m_view;
            else if (watched == m_treeView->viewport()) view = m_treeView;
            if (view) {
                const QModelIndex idx = view->indexAt(me->position().toPoint());
                if (idx.isValid() && isDirAt(idx)) {
                    addTab(filePathOf(idx));
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void Explorer::openInView(QAbstractItemView *view, const QModelIndex &index)
{
    if (!index.isValid()) return;
    if (m_splitView && view == m_splitView && isDirAt(index)) {
        const QString path = filePathOf(index);
        // The opened folder must not stay selected out of sight: Delete would still act on it
        m_splitView->clearSelection();
        m_splitView->selectionModel()->clearCurrentIndex();
        m_splitView->setRootIndex(m_splitModel->index(path));
        // The selection change fired while the old folder was still the root
        updateDetailsPane();
        updateStatus();
    } else {
        openItem(index);
    }
}

void Explorer::openGroupedItem(QTreeWidgetItem *item)
{
    if (!item) return;
    const QString p = item->data(0, Qt::UserRole).toString();
    if (p.isEmpty()) return;
    if (isVirtualUri(p) || QFileInfo(p).isDir()) {
        navigate(p);
        return;
    }
    const QModelIndex idx = m_model->index(p);
    if (idx.isValid()) openItem(idx);
    else QDesktopServices::openUrl(QUrl::fromLocalFile(p));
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
    if (event->key() == Qt::Key_F3) { // as in Windows
        m_searchEdit->setFocus(Qt::ShortcutFocusReason);
        m_searchEdit->selectAll();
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
        if (event->key() == Qt::Key_D) { toggleSplitView(); return; }
        if (event->key() == Qt::Key_K) { duplicateTab(); return; }
        if (event->key() == Qt::Key_Z) { redoLastAction(); return; }
        if (event->key() == Qt::Key_C) { shareSelected(); return; } // Als pad kopiëren
        if (event->key() == Qt::Key_N) { newFolder(); return; }
    }
    if (event->modifiers() == Qt::ControlModifier) {
        if (event->key() == Qt::Key_T) { addTab(currentDirPath()); return; }
        if (event->key() == Qt::Key_D) { deleteSelected(); return; }
        if (event->key() == Qt::Key_W) { closeTab(m_tabs->currentIndex()); return; }
        if (event->key() == Qt::Key_Z) { undoLastAction(); return; }
        if (event->key() == Qt::Key_Y) { redoLastAction(); return; }
        if (event->key() == Qt::Key_C) { copySelected(false); return; }
        if (event->key() == Qt::Key_X) { copySelected(true); return; }
        if (event->key() == Qt::Key_V) { pasteClipboard(); return; }
        if (event->key() == Qt::Key_E || event->key() == Qt::Key_F) {
            m_searchEdit->setFocus(Qt::ShortcutFocusReason);
            m_searchEdit->selectAll();
            return;
        }
        if (event->key() == Qt::Key_L) { focusAddressBar(); return; }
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
        return filePathOf(m_splitView->rootIndex());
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
    if (!v && m_viewStack->currentIndex() == 5 && m_groupedTree) {
        for (const QTreeWidgetItem *item : m_groupedTree->selectedItems()) {
            const QString p = item->data(0, Qt::UserRole).toString();
            const QModelIndex idx = p.isEmpty() ? QModelIndex() : m_model->index(p);
            if (idx.isValid())
                out << idx;
        }
        return out;
    }
    if (!v || !v->selectionModel())
        return out;
    for (const QModelIndex &i : v->selectionModel()->selectedIndexes()) {
        // Only what is in the folder on screen: these items get deleted, moved and copied
        if (i.column() == 0 && i.parent() == v->rootIndex())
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
    // Windows 11 navigation pane: Start, Galerij | Snelle toegang folders (pinned) |
    // Deze pc (drives as C:, D:, ...), Netwerk | Tags, Prullenbak. No raw mount paths.
    m_places->clear();
    const QColor accent = m_dark ? QColor("#60cdff") : QColor("#0067c0");
    auto addPlace = [&](const QString &name, const QIcon &ic, const QString &path, int depth) {
        auto *it = new QListWidgetItem(ic, name, m_places);
        it->setData(Qt::UserRole, path);
        it->setData(kNavDepthRole, depth);
        it->setToolTip(name);
        return it;
    };
    auto addSeparator = [&] {
        auto *it = new QListWidgetItem(m_places);
        it->setFlags(Qt::NoItemFlags);
        it->setData(kNavSeparatorRole, true);
    };

    addPlace(homePageTitle(), WinIcons::fluentGlyph("home", 16, accent), QDir::homePath(), 0);
    addPlace("Galerij", WinIcons::fluentGlyph("gallery", 16, accent), kGalleryUri, 0);

    // Cloud sync folders (Windows shows OneDrive here)
    for (const QString &cname : QStringList{"OneDrive", "Nextcloud", "Google Drive", "Dropbox"}) {
        const QString cp = QDir::home().filePath(cname);
        if (QDir(cp).exists())
            addPlace(cname, WinIcons::network(16, accent), cp, 0);
    }
    addSeparator();

    // Snelle toegang: the known folders plus user-pinned folders, all with a pin glyph
    const QList<QPair<QString, QStandardPaths::StandardLocation>> known = {
        {QStringLiteral("Bureaublad"), QStandardPaths::DesktopLocation},
        {QStringLiteral("Downloads"), QStandardPaths::DownloadLocation},
        {QStringLiteral("Documenten"), QStandardPaths::DocumentsLocation},
        {QStringLiteral("Afbeeldingen"), QStandardPaths::PicturesLocation},
        {QStringLiteral("Muziek"), QStandardPaths::MusicLocation},
        {QStringLiteral("Video's"), QStandardPaths::MoviesLocation},
    };
    QStringList shownPaths;
    for (const auto &k : known) {
        const QString path = QStandardPaths::writableLocation(k.second);
        shownPaths << path;
        addPlace(k.first, folderIconOf(path, 16), path, 0)->setData(kNavPinnedRole, true);
    }
    const QStringList pinned = QSettings("Arento", "ArentoOS").value("explorer/pinnedFolders").toStringList();
    for (const QString &pf : pinned) {
        if (!QDir(pf).exists() || shownPaths.contains(pf))
            continue;
        const QString name = QFileInfo(pf).fileName().isEmpty() ? driveNameForMountPoint(pf) : QFileInfo(pf).fileName();
        addPlace(name.isEmpty() ? homePageTitle() : name, folderIconOf(pf, 16), pf, 0)->setData(kNavPinnedRole, true);
    }
    addSeparator();

    if (QSettings("Arento", "ArentoOS").value("explorer/showLibraries", false).toBool()) {
        addPlace("Bibliotheken", WinIcons::fluentGlyph("folder", 16, accent), kLibraryUriPrefix, 0);
        for (const auto &library : libraries())
            addPlace(library.first, WinIcons::fluentGlyph("folder", 16, accent), kLibraryUriPrefix + library.first, 1)->setToolTip("Bibliotheek " + library.first);
        addSeparator();
    }
    const QJsonArray saved = jsonSetting("explorer/savedSearches").array();
    for (int i = 0; i < saved.size(); ++i) {
        const QJsonObject search = saved.at(i).toObject();
        addPlace(search.value("query").toString(), WinIcons::search(16, accent), kSavedSearchUriPrefix + QString::number(i), 0)
            ->setToolTip(QString("Zoeken naar %1 in %2").arg(search.value("query").toString(), search.value("folder").toString()));
    }
    if (!saved.isEmpty())
        addSeparator();

    // Deze pc with its drives as children (chevron folds them in/out)
    addPlace("Deze pc", WinIcons::thisPc(16), kThisPcUri, 0)->setData(kNavExpandRole, m_thisPcExpanded);
    if (m_thisPcExpanded) {
        const QList<DriveVolume> volumes = driveVolumes();
        const QStringList mounts = mountPointsOf(volumes);
        for (const DriveVolume &v : volumes)
            addPlace(driveDisplayName(v.mountPoint, v.label, mounts), WinIcons::diskDrive(16), v.mountPoint, 1);
        for (const QString &device : std::as_const(m_lockedVolumes))
            addPlace("Vergrendeld station (" + QFileInfo(device).fileName() + ")", WinIcons::fluentGlyph("lock", 16, accent), kLockedUriPrefix + device, 1);
    }

    // Netwerk; mounted GVFS/GIO shares are listed on the Netwerk page itself, adding one goes
    // via this row's context menu
    addPlace("Netwerk", WinIcons::network(16, accent), kNetworkUri, 0);
    addSeparator();

    // Favorieten ("Toevoegen aan favorieten" in the context menu sets this tag), then the
    // file tags & colour labels
    addPlace(QStringLiteral("Favorieten"), WinIcons::fluentGlyph("star", 16, accent),
             kTagUriPrefix + QStringLiteral("Favorieten"), 0);
    for (const QString &lbl : ExplorerExtras::FileTagStore::presetColorLabels())
        addPlace("Tag: " + lbl, colorDotIcon(tagColorForName(lbl)), kTagUriPrefix + lbl, 0);

    addPlace("Prullenbak", WinIcons::trash(16), trashFilesDir(), 0);
    // Trash folders of other volumes (freedesktop: $topdir/.Trash-$uid and $topdir/.Trash/$uid)
    for (const DriveVolume &v : driveVolumes()) {
        for (const QString &tdir : FileOps::volumeTrashFilesDirs(v.mountPoint, unsigned(::getuid()))) {
            const QString vname = v.label.isEmpty() ? QFileInfo(v.mountPoint).fileName() : v.label;
            addPlace("Prullenbak (" + (vname.isEmpty() ? v.mountPoint : vname) + ")", WinIcons::trash(16), tdir, 0);
        }
    }
}

void Explorer::refreshLockedVolumes()
{
    AsyncProc::run("lsblk", {"-J", "-o", "NAME,PATH,FSTYPE"}, this, [this](int code, const QString &out, const QString &) {
        const QStringList locked = code == 0 ? ExplorerExtras::lockedVolumes(out.toUtf8()) : QStringList();
        if (locked == m_lockedVolumes)
            return;
        m_lockedVolumes = locked;
        rebuildPlaces();
    }, 5000);
}

void Explorer::unlockVolume(const QString &device)
{
    bool ok = false;
    const QString secret = QInputDialog::getText(this, "Station ontgrendelen", "Wachtwoord van " + QFileInfo(device).fileName() + ":",
                                                 QLineEdit::Password, QString(), &ok);
    if (!ok || secret.isEmpty())
        return;
    m_status->setText("Ontgrendelen...");
    // Through D-Bus: the password never appears in the command line of a program
    QDBusMessage call = QDBusMessage::createMethodCall("org.freedesktop.UDisks2",
                                                       "/org/freedesktop/UDisks2/block_devices/" + QFileInfo(device).fileName(),
                                                       "org.freedesktop.UDisks2.Encrypted", "Unlock");
    call << secret << QVariantMap();
    call.setInteractiveAuthorizationAllowed(true);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call, 120000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        const QDBusPendingReply<QDBusObjectPath> reply = *w;
        w->deleteLater();
        if (reply.isError()) {
            m_status->setText("Ontgrendelen is niet gelukt. Controleer het wachtwoord.");
            return;
        }
        AsyncProc::run("udisksctl", {"mount", "-p", reply.value().path().section('/', -2)}, this, [this](int code, const QString &, const QString &) {
            m_status->setText(code == 0 ? "Het station is geopend" : "Ontgrendeld, maar koppelen is niet gelukt");
            rebuildPlaces();
            refreshLockedVolumes();
        }, 60000);
    });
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
    } else if (path.startsWith(kLibraryUriPrefix)) {
        addSeg("Bibliotheken", kLibraryUriPrefix);
        if (path != kLibraryUriPrefix) {
            addSep();
            addSeg(path.mid(kLibraryUriPrefix.size()), path);
        }
    } else {
        const QString homeCanon = QFileInfo(QDir::homePath()).canonicalFilePath();
        if (!homeCanon.isEmpty() && path == homeCanon) {
            addSeg(homePageTitle(), homeCanon);
        } else if (!homeCanon.isEmpty() && path.startsWith(homeCanon + '/')) {
            // User folders: "Deze pc > Documenten > ..." (no /home/<user> like Windows hides C:\Users)
            addSeg("Deze pc", kThisPcUri);
            QString acc = homeCanon;
            for (const QString &part : path.mid(homeCanon.size()).split('/', Qt::SkipEmptyParts)) {
                acc += '/' + part;
                addSep();
                const QString known = ExplorerExtras::knownFolderName(acc);
                addSeg(known.isEmpty() ? part : known, acc);
            }
        } else {
            // "Deze pc > Lokale schijf (C:) > usr > share" (the drive instead of a raw mount path)
            const QList<DriveVolume> volumes = driveVolumes();
            const DriveVolume drive = driveContaining(path, volumes);
            addSeg("Deze pc", kThisPcUri);
            addSep();
            addSeg(driveDisplayName(drive.mountPoint, drive.label, mountPointsOf(volumes)), drive.mountPoint);
            QString acc = drive.mountPoint == QLatin1String("/") ? QString() : drive.mountPoint;
            const QString rest = path.mid(drive.mountPoint == QLatin1String("/") ? 0 : drive.mountPoint.size());
            for (const QString &part : rest.split('/', Qt::SkipEmptyParts)) {
                acc += '/' + part;
                addSep();
                addSeg(part, acc);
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
    auto *treemapBtn = new QPushButton("Grootste mappen", container);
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
    const QList<DriveVolume> volumes = driveVolumes();
    const QStringList mounts = mountPointsOf(volumes);
    for (const DriveVolume &vol : volumes) {
        const QStorageInfo st(vol.mountPoint);
        if (!st.isValid() || !st.isReady() || st.bytesTotal() <= 0)
            continue;
        const QString root = vol.mountPoint;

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
        icLbl->setPixmap(WinIcons::diskDrive(40).pixmap(40, 40));
        icLbl->setAttribute(Qt::WA_TransparentForMouseEvents);

        auto *infoCol = new QVBoxLayout();
        infoCol->setSpacing(4);
        const QString title = driveDisplayName(root, vol.label, mounts);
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
        card->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(card, &QWidget::customContextMenuRequested, this, [this, card, root](const QPoint &pos) {
            showDriveMenu(root, card->mapToGlobal(pos));
        });
        dGrid->addWidget(card, dIdx / 2, dIdx % 2);
        ++dIdx;
    }
    vl->addLayout(dGrid);
    vl->addStretch();
    m_thisPcPage->setWidget(container);
}

bool Explorer::searchActive() const
{
    return !m_searchQuery.isEmpty() || !typeFilters().isEmpty() || searchMinMb() > 0 || searchMaxDays() > 0;
}

// Size, date, subfolder and name-plus-type searches cannot be expressed as name filters
bool Explorer::searchNeedsScan() const
{
    const bool deep = m_searchSubfolders && (!m_searchQuery.isEmpty() || !m_typed.types.isEmpty() || searchMinMb() > 0 || searchMaxDays() > 0);
    return searchActive() && (deep || searchMinMb() > 0 || searchMaxDays() > 0
                              || (!m_searchQuery.isEmpty() && !typeFilters().isEmpty()));
}

void Explorer::applyNameFilters()
{
    ++*m_searchGeneration; // a running content search must not overwrite the new filter
    if (isVirtualUri(m_currentPath) || !QDir(m_currentPath).exists()) {
        m_model->setNameFilters({});
        return;
    }
    // A content search stays one: a name filter would drop its matches
    if (m_contentSearch && !m_searchQuery.isEmpty()) {
        runContentSearch();
        return;
    }
    const bool deep = m_searchSubfolders && (!m_searchQuery.isEmpty() || !m_typed.types.isEmpty() || searchMinMb() > 0 || searchMaxDays() > 0);
    const bool needScan = searchNeedsScan();
    if (m_groupByMode != GroupByMode::None && !needScan) {
        m_model->setNameFilters({});
        rebuildGroupedView();
        return;
    }
    if (m_showingResults && !needScan) {
        m_showingResults = false;
        m_viewStack->setCurrentIndex(m_viewMode == 3 ? 1 : 0);
        updateStatus();
    }
    if (!searchActive()) {
        m_model->setNameFilters({});
        return;
    }

    if (needScan) {
        ExplorerExtras::SearchOptions options;
        options.text = m_searchQuery;
        options.types = typeFilters();
        options.minBytes = static_cast<qint64>(searchMinMb()) * 1024LL * 1024LL;
        if (searchMaxDays() > 0)
            options.modifiedSince = QDateTime::currentDateTime().addDays(-searchMaxDays());
        options.subfolders = deep;
        options.hidden = m_model->filter().testFlag(QDir::Hidden);
        const QStringList found = ExplorerExtras::findFiles(m_currentPath, options);
        QStringList names;
        bool below = false;
        for (const QString &p : found) {
            const QFileInfo fi(p);
            below = below || fi.absolutePath() != m_currentPath;
            names << ExplorerExtras::escapeNameFilter(fi.fileName());
        }
        // Nothing found is shown as an empty result list: any placeholder name filter could match a file
        if (below || found.isEmpty() || m_groupByMode != GroupByMode::None) {
            showSearchResults(found);
            return;
        }
        if (m_showingResults) {
            m_showingResults = false;
            m_viewStack->setCurrentIndex(m_viewMode == 3 ? 1 : 0);
        }
        m_model->setNameFilters(names);
        m_status->setText(QString("Filter actief: %1 item(s) gevonden").arg(names.size()));
        return;
    }

    const QString query = ExplorerExtras::escapeNameFilter(m_searchQuery);
    QStringList combined;
    if (typeFilters().isEmpty()) {
        combined << QString("*%1*").arg(query);
    } else if (m_searchQuery.isEmpty()) {
        combined = typeFilters();
    } else {
        for (const QString &extPat : typeFilters()) {
            const QString suffix = extPat.startsWith('*') ? extPat.mid(1) : extPat;
            combined << QString("*%1*%2").arg(query, suffix);
        }
    }
    m_model->setNameFilters(combined);
}

void Explorer::showSearchResults(const QStringList &paths)
{
    // The folder views only show direct children: list deeper results on the grouped page
    m_model->setNameFilters({});
    m_groupedTree->clear();
    // Same column visibility as the grouped folder view: hidden columns must not start media probes
    static const QStringList extraKeys = {"rechten", "auteur", "afmetingen", "duur", "bitrate"};
    for (int i = 0; i < extraKeys.size(); ++i)
        m_groupedTree->setColumnHidden(4 + i, !isExtraColumnVisible(extraKeys[i]));
    const QDir base(m_currentPath);
    // Honour the chosen sort column and direction (0 name, 1 size, 2 type, 3 modified)
    QStringList sorted = paths;
    std::stable_sort(sorted.begin(), sorted.end(), [this](const QString &a, const QString &b) {
        const QFileInfo fa(a), fb(b);
        int cmp = 0;
        if (m_sortColumn == 1 && fa.size() != fb.size())
            cmp = fa.size() < fb.size() ? -1 : 1;
        else if (m_sortColumn == 2)
            cmp = fa.suffix().compare(fb.suffix(), Qt::CaseInsensitive);
        else if (m_sortColumn == 3 && fa.lastModified() != fb.lastModified())
            cmp = fa.lastModified() < fb.lastModified() ? -1 : 1;
        if (cmp == 0)
            cmp = fa.fileName().compare(fb.fileName(), Qt::CaseInsensitive);
        return m_sortOrder == Qt::AscendingOrder ? cmp < 0 : cmp > 0;
    });
    if (m_groupByMode != GroupByMode::None && !sorted.isEmpty()) {
        addGroups(sorted, &base);
    } else {
        auto *hdr = new QTreeWidgetItem(m_groupedTree);
        hdr->setText(0, QString("Zoekresultaten (%1)").arg(paths.size()));
        QFont bf = hdr->font(0);
        bf.setBold(true);
        hdr->setFont(0, bf);
        hdr->setFirstColumnSpanned(true);
        for (const QString &p : sorted)
            addGroupedItem(hdr, p, base.relativeFilePath(p));
        hdr->setExpanded(true);
    }
    m_showingResults = true;
    m_viewStack->setCurrentIndex(5);
    m_status->setText(QString("%1 item(s) gevonden").arg(paths.size()));
}

void Explorer::addGroupedItem(QTreeWidgetItem *parent, const QString &path, const QString &label)
{
    const QFileInfo fi(path);
    auto *child = new QTreeWidgetItem(parent);
    child->setIcon(0, fi.isDir() ? WinIcons::folder(16) : WinIcons::fileDoc(16));
    child->setText(0, label);
    child->setText(1, fi.isDir() ? "" : formatSize(fi.size()));
    child->setText(2, fi.isDir() ? "Bestandsmap" : (fi.suffix().isEmpty() ? "Bestand" : fi.suffix().toUpper()));
    child->setText(3, fi.lastModified().toString("dd-MM-yyyy HH:mm"));
    child->setData(0, Qt::UserRole, fi.absoluteFilePath());
    for (int i = 0; i < ExplorerFsModel::extraColumnKeys().size(); ++i) {
        const int column = ExplorerFsModel::kFirstExtraColumn + i;
        if (m_groupedTree->isColumnHidden(column))
            continue;
        // The index dies with the item when the view is rebuilt before ffprobe answers
        const QPersistentModelIndex cell = m_groupedTree->model()->index(
            parent->indexOfChild(child), column,
            m_groupedTree->model()->index(m_groupedTree->indexOfTopLevelItem(parent), 0));
        child->setText(column, m_model->extraText(fi, column, [this, cell, path, column] {
            if (cell.isValid())
                m_groupedTree->model()->setData(cell, m_model->extraText(QFileInfo(path), column));
        }));
    }
}

void Explorer::addTab(const QString &path)
{
    TabState st;
    m_tabStates << st;
    const int idx = m_tabs->addTab(WinIcons::folder(16), homePageTitle());
    auto *closeBtn = new QPushButton("\u2715", m_tabs);
    closeBtn->setObjectName("tabCloseBtn");
    closeBtn->setFixedSize(22, 22);
    closeBtn->setFocusPolicy(Qt::NoFocus);
    closeBtn->setToolTip("Tabblad sluiten (Ctrl+W)");
    closeBtn->setAccessibleName("Tabblad sluiten");
    // Small Fluent "dismiss" glyph; the text glyph stays when the icon font is missing
    if (FluentFont::tag(closeBtn, "close", 10)) {
        FluentFont::retint(closeBtn, m_dark);
        closeBtn->setText(QString()); // otherwise the tab shows two crosses
    }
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
    forgetSearch();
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
    if (m_splitView) {
        m_splitView->setVisible(m_splitViewVisible);
        if (m_splitViewVisible) {
            m_splitView->setRootIndex(m_splitModel->index(currentDirPath()));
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
        if (!isVirtualUri(m_currentPath)) {
            m_showingResults = false;
            m_viewStack->setCurrentIndex(m_viewMode == 3 ? 1 : 0);
        }
        m_status->setText("Groepering uitgeschakeld");
        // Matches in subfolders stay listed
        if (!isVirtualUri(m_currentPath) && searchActive())
            applyNameFilters();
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
    if (searchMinMb() > 0 || searchMaxDays() > 0 || !m_searchQuery.isEmpty())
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
    if (idx < 0) return;
    if (m_treeView)
        m_treeView->setColumnHidden(4 + idx, !visible);
    if (m_groupedTree) {
        m_groupedTree->setColumnHidden(4 + idx, !visible);
        // Hidden columns are not filled: rebuild to fill the one that appears
        if (visible && m_viewStack->currentIndex() == 5) {
            if (m_contentSearch && !m_searchQuery.isEmpty())
                runContentSearch();
            else
                applyNameFilters();
        }
    }
}

bool Explorer::isExtraColumnVisible(const QString &colKey) const
{
    QSettings cfg("Arento", "ArentoOS");
    // Off by default, like Windows 11 Details (Naam, Grootte, Type, Gewijzigd)
    return cfg.value("explorer/extraCol/" + colKey, false).toBool();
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
        {"rechten", "Rechten"},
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
    if (m_splitModel)
        m_splitModel->sort(column, order); // the Sorteren command applies to both panes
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
    // Sorting, regrouping and F5 must keep an active search instead of listing the folder again
    if (!isVirtualUri(m_currentPath) && QDir(m_currentPath).exists()) {
        if (m_contentSearch && !m_searchQuery.isEmpty()) {
            m_groupedTree->clear(); // no stale items while the search runs in the background
            runContentSearch();
            return;
        }
        if (searchNeedsScan()) {
            applyNameFilters();
            return;
        }
    }
    m_groupedTree->clear();
    static const QStringList extraKeys = {"rechten", "auteur", "afmetingen", "duur", "bitrate"};
    for (int i = 0; i < extraKeys.size(); ++i)
        m_groupedTree->setColumnHidden(4 + i, !isExtraColumnVisible(extraKeys[i]));

    const QDir dir(currentDirPath());
    QDir::Filters shown = QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot;
    if (m_model->filter().testFlag(QDir::Hidden))
        shown |= QDir::Hidden;
    const QFileInfoList entries = dir.entryInfoList(shown, dirSortFlags(m_sortColumn, m_sortOrder));
    m_showingResults = false;

    const qint64 minBytes = static_cast<qint64>(searchMinMb()) * 1024LL * 1024LL;
    const QDateTime cutoff = (searchMaxDays() > 0) ? QDateTime::currentDateTime().addDays(-searchMaxDays()) : QDateTime();

    auto passes = [&](const QFileInfo &fi) {
        if (minBytes > 0 && !fi.isDir() && fi.size() < minBytes) return false;
        if (cutoff.isValid() && fi.lastModified() < cutoff) return false;
        if (!m_searchQuery.isEmpty() && !fi.fileName().contains(m_searchQuery, Qt::CaseInsensitive)) return false;
        if (!typeFilters().isEmpty() && !fi.isDir()) {
            bool typeOk = false;
            for (const QString &pattern : typeFilters())
                typeOk = typeOk || fi.fileName().endsWith(pattern.mid(1), Qt::CaseInsensitive);
            if (!typeOk) return false;
        }
        return true;
    };

    QStringList shownPaths;
    for (const QFileInfo &fi : entries) {
        if (passes(fi))
            shownPaths << fi.absoluteFilePath();
    }
    addGroups(shownPaths, nullptr);
}

void Explorer::addGroups(const QStringList &paths, const QDir *labelBase)
{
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
            if (d > today) groupKey = "Later";
            else if (d == today) groupKey = "Vandaag";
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
    QMap<QString, QFileInfoList> buckets;
    for (const QString &p : paths) {
        const QFileInfo fi(p);
        buckets[groupKeyOf(fi)] << fi;
    }

    // Fixed header order; the Type groups follow "Bestandsmappen" alphabetically (QMap order)
    static const QStringList fixedOrder = {
        QString::fromUtf8("A \u2013 G"), QString::fromUtf8("H \u2013 P"), QString::fromUtf8("Q \u2013 Z"),
        "0 \u2013 9 / Overig", "Later", "Vandaag", "Deze week", "Deze maand", "Eerder",
        "Bestandsmappen", "Mappen", "Klein (< 1 MB)", "Middel (1 \u2013 100 MB)", "Groot (> 100 MB)"};
    QStringList order;
    for (const QString &gk : fixedOrder) {
        if (buckets.contains(gk)) order << gk;
    }
    for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
        if (!order.contains(it.key())) order << it.key();
    }

    for (const QString &gk : order) {
        const auto &list = buckets[gk];
        auto *hdr = new QTreeWidgetItem(m_groupedTree);
        hdr->setText(0, QString("%1 (%2)").arg(gk).arg(list.size()));
        QFont bf = hdr->font(0);
        bf.setBold(true);
        hdr->setFont(0, bf);
        hdr->setFirstColumnSpanned(true);
        for (const QFileInfo &fi : list)
            addGroupedItem(hdr, fi.absoluteFilePath(),
                           labelBase ? labelBase->relativeFilePath(fi.absoluteFilePath()) : fi.fileName());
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

void Explorer::rebuildLibraryView(const QString &library)
{
    if (!m_groupedTree) return;
    m_groupedTree->clear();
    const QStringList extraKeys = ExplorerFsModel::extraColumnKeys();
    for (int i = 0; i < extraKeys.size(); ++i)
        m_groupedTree->setColumnHidden(ExplorerFsModel::kFirstExtraColumn + i, !isExtraColumnVisible(extraKeys.at(i)));
    m_groupedTree->setColumnWidth(0, 300);
    m_groupedTree->setColumnWidth(3, 140);
    if (library.isEmpty()) { // all libraries together
        auto *hdr = new QTreeWidgetItem(m_groupedTree, QStringList{"Bibliotheken"});
        for (const auto &l : libraries()) {
            auto *child = new QTreeWidgetItem(hdr, QStringList{l.first, QString(), "Bibliotheek"});
            child->setIcon(0, WinIcons::folder(16));
            child->setData(0, Qt::UserRole, kLibraryUriPrefix + l.first);
        }
        hdr->setExpanded(true);
        return;
    }
    QDir::Filters shown = QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot;
    if (m_model->filter().testFlag(QDir::Hidden))
        shown |= QDir::Hidden;
    for (const QString &folder : libraryFolders(library)) {
        const QFileInfoList entries = QDir(folder).entryInfoList(shown, dirSortFlags(m_sortColumn, m_sortOrder));
        auto *hdr = new QTreeWidgetItem(m_groupedTree);
        hdr->setText(0, QString("%1 (%2 item(s))").arg(QDir::toNativeSeparators(folder)).arg(entries.size()));
        QFont bold = hdr->font(0);
        bold.setBold(true);
        hdr->setFont(0, bold);
        hdr->setFirstColumnSpanned(true);
        for (const QFileInfo &fi : entries.mid(0, 2000))
            addGroupedItem(hdr, fi.absoluteFilePath(), fi.fileName());
        hdr->setExpanded(true);
    }
}

void Explorer::addLibraryMenu(QMenu *menu, const QString &library)
{
    menu->addSeparator();
    const auto show = [this, library] { navigate(kLibraryUriPrefix + library); };
    menu->addAction("Map aan bibliotheek toevoegen...", this, [this, library, show] {
        const QString folder = QFileDialog::getExistingDirectory(this, "Map toevoegen aan " + library, QDir::homePath());
        QStringList folders = libraryFolders(library);
        if (folder.isEmpty() || folders.contains(folder))
            return;
        setLibraryFolders(library, folders << folder);
        show();
    });
    QMenu *remove = menu->addMenu("Map uit bibliotheek halen");
    for (const QString &folder : libraryFolders(library)) {
        // Only the reference goes, the folder itself stays
        remove->addAction(folder, this, [library, folder, show] {
            QStringList folders = libraryFolders(library);
            folders.removeAll(folder);
            setLibraryFolders(library, folders);
            show();
        });
    }
    remove->setEnabled(!remove->isEmpty());
}

void Explorer::saveSearch()
{
    const QString query = m_searchEdit->text().trimmed();
    if (query.isEmpty() || isVirtualUri(m_currentPath))
        return;
    QJsonArray saved = jsonSetting("explorer/savedSearches").array();
    const QJsonObject search{{"query", query}, {"folder", m_currentPath}};
    if (!saved.contains(search))
        saved.append(search);
    setJsonSetting("explorer/savedSearches", QJsonDocument(saved));
    rebuildPlaces();
    m_status->setText("Zoekopdracht opgeslagen in het navigatievenster");
}

void Explorer::openSavedSearch(int index)
{
    const QJsonObject search = jsonSetting("explorer/savedSearches").array().at(index).toObject();
    const QString folder = search.value("folder").toString();
    if (!QFileInfo(folder).isDir()) {
        m_status->setText("De map van deze zoekopdracht bestaat niet meer");
        return;
    }
    m_searchEdit->clear();
    navigate(folder);
    m_searchEdit->setText(search.value("query").toString());
}

void Explorer::folderLookChanged()
{
    FolderLook::reload();
    rebuildPlaces();
    m_view->viewport()->update();
    m_treeView->viewport()->update();
    ShellIpc::sendSetting("desktopIcons", {}); // the folder may be on the desktop
}

void Explorer::addToArchive(const QStringList &paths, const QString &archive)
{
    const QString name = QFileInfo(archive).fileName();
    const QString folder = QFileInfo(paths.first()).absolutePath();
    for (const QString &p : paths) {
        if (QFileInfo(p).absolutePath() != folder) {
            m_status->setText("Sleep bestanden uit \u00e9\u00e9n map tegelijk naar een zip-bestand");
            return;
        }
    }
    if (QMessageBox::question(this, "Toevoegen aan " + name, QString("%1 item(s) toevoegen aan %2?\n\nBestanden met dezelfde naam in het zip-bestand worden vervangen.")
                                  .arg(paths.size()).arg(name)) != QMessageBox::Yes)
        return;
    auto plan = compressPlan(paths);
    const QString target = archiveTargetKey(archive);
    if (plan.first.isEmpty() || busyArchiveTargets().contains(target)) {
        m_status->setText(name + " wordt nog geschreven");
        return;
    }
    plan.second[1] = archive;
    busyArchiveTargets().insert(target);
    const QPointer<Explorer> self(this);
    startArchiveJob("zip", plan.second, plan.first, "Toevoegen aan " + name, [self, name, target](bool ok, bool) {
        busyArchiveTargets().remove(target);
        if (!self)
            return;
        self->refreshView();
        self->m_status->setText(ok ? "Toegevoegd aan " + name : "Toevoegen aan " + name + " is niet gelukt");
    });
}

void Explorer::showGvfsConnectDialog()
{
    QDialog dlg(this);
    dlg.setWindowTitle("Netwerkverbinding toevoegen");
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
    passEdit->setPlaceholderText("Optioneel (wordt niet opgeslagen)");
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
    QPointer<Explorer> self(this);
    const bool ok = ExplorerExtras::mountGvfsUri(uri, userEdit->text().trimmed(), passEdit->text(), [self, uri](bool mounted) {
        if (!self) return;
        self->m_status->setText(mounted ? ("Verbonden met " + uri) : ("Verbinding mislukt: " + uri));
        self->rebuildPlaces();
        if (mounted && self->m_currentPath == kNetworkUri)
            self->rebuildNetworkPage();
    });
    m_status->setText(ok ? ("Verbinding maken met " + uri + "...") : ("Kan niet verbinden met " + uri));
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

// A search belongs to the folder and the tab it was typed in
void Explorer::forgetSearch()
{
    if (m_searchEdit->text().isEmpty())
        return;
    const QSignalBlocker quiet(m_searchEdit);
    m_searchEdit->clear();
    m_typed = {};
    m_searchQuery.clear();
    m_contentSearch = false;
    ++*m_searchGeneration;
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

    if (p != m_currentPath)
        forgetSearch();
    m_currentPath = p;
    m_showingResults = false;
    m_pathEdit->setText(p);
    rebuildBreadcrumbs(p);

    const QString homeCanon = QFileInfo(QDir::homePath()).canonicalFilePath();
    const bool isHome = (p == homeCanon);
    const bool isTrash = !isVirtualUri(p) && isTrashFolder(p);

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
    } else if (p.startsWith(kLibraryUriPrefix)) {
        rebuildLibraryView(p.mid(kLibraryUriPrefix.size()));
        m_viewStack->setCurrentIndex(5);
    } else {
        const QModelIndex rootIdx = m_model->index(p);
        // Nothing of the previous folder stays selected behind the scenes
        if (m_view->rootIndex() != rootIdx) {
            for (QAbstractItemView *view : {static_cast<QAbstractItemView *>(m_view), static_cast<QAbstractItemView *>(m_treeView)})
                view->selectionModel()->clear();
        }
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
    const bool refilter = !isVirtualUri(p) && m_groupByMode == GroupByMode::None;
    if (!refilter || !searchActive())
        m_model->setNameFilters({});

    QString name;
    if (p == kThisPcUri) name = "Deze pc";
    else if (p == kGalleryUri) name = "Galerij";
    else if (p == kNetworkUri) name = "Netwerk";
    else if (p.startsWith(kTagUriPrefix)) name = "Tag: " + p.mid(kTagUriPrefix.size());
    else if (p.startsWith(kLibraryUriPrefix)) name = p == kLibraryUriPrefix ? QStringLiteral("Bibliotheken") : p.mid(kLibraryUriPrefix.size());
    else if (isHome) name = homePageTitle();
    else if (isTrash) name = "Prullenbak";
    else {
        // Drive roots carry their Windows name ("Lokale schijf (C:)", "Gegevens (D:)")
        name = driveNameForMountPoint(p);
        if (name.isEmpty())
            name = shownFolderName(p);
        if (name.isEmpty())
            name = driveDisplayName(QStringLiteral("/"), QString(), {QStringLiteral("/")});
    }

    m_tabs->setTabText(ti, name);
    m_tabs->setTabToolTip(ti, name);
    m_searchEdit->setPlaceholderText(QString("Zoeken in %1").arg(name));
    setWindowTitle(QString("%1 \u2014 Verkenner").arg(name));
    syncViewToggles();
    updateButtons();
    updateStatus();
    updateDetailsPane();
    // Search and filter chips stay on: apply them to the folder now shown
    if (refilter && searchActive())
        applyNameFilters();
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
    // Galerij, Netwerk and tag pages are not folders: "up" leads to Deze pc
    if (isVirtualUri(m_currentPath)) {
        navigate(kThisPcUri);
        return;
    }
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

QList<QPair<QString, int>> Explorer::viewModes()
{
    return {{"Extra grote pictogrammen", 5}, {"Grote pictogrammen", 0}, {"Normale pictogrammen", 1}, {"Lijst", 2},
            {"Compact", 4}, {"Details", 3}, {"Tegels", 6}, {"Inhoud", 7}};
}

void Explorer::stepViewMode(int step)
{
    const auto modes = viewModes();
    for (int i = 0; i < modes.size(); ++i) {
        if (modes.at(i).second == m_viewMode) {
            const int next = qBound(0, i - step, int(modes.size()) - 1);
            if (next != i)
                setViewMode(modes.at(next).second);
            return;
        }
    }
}

void Explorer::applyFolderOptions()
{
    const QSettings cfg("Arento", "ArentoOS");
    auto filter = m_model->filter() | QDir::AllDirs | QDir::Files | QDir::Drives | QDir::NoDotAndDotDot;
    filter.setFlag(QDir::Hidden, cfg.value("explorer/showHidden", false).toBool());
    for (ExplorerFsModel *model : {m_model, m_splitModel}) {
        if (model->filter() != filter)
            model->setFilter(filter);
        model->setExtensionsHidden(cfg.value("explorer/hideExtensions", false).toBool());
    }
    const bool boxes = cfg.value("explorer/itemCheckboxes", m_itemCheckboxes).toBool();
    if (boxes != m_itemCheckboxes)
        setItemCheckboxesEnabled(boxes);
}

void Explorer::showFolderOptions()
{
    QDialog dlg(this);
    dlg.setWindowTitle("Mapopties");
    auto *form = new QFormLayout(&dlg);
    QSettings cfg("Arento", "ArentoOS");
    auto *start = new QComboBox(&dlg);
    start->addItem("Startpagina", QString());
    start->addItem("Deze pc", "pc");
    start->addItem("Downloads", "downloads");
    start->setCurrentIndex(qMax(0, start->findData(cfg.value("explorer/startPage").toString())));
    form->addRow("Verkenner openen in", start);
    auto box = [&](const QString &text, bool on) {
        auto *b = new QCheckBox(text, &dlg);
        b->setChecked(on);
        form->addRow(b);
        return b;
    };
    auto *hidden = box("Verborgen bestanden en mappen weergeven", m_model->filter().testFlag(QDir::Hidden));
    auto *extensions = box("Extensies van bestandsnamen verbergen", cfg.value("explorer/hideExtensions", false).toBool());
    auto *checks = box("Selectievakjes voor items gebruiken", m_itemCheckboxes);
    auto *restore = box("Vorige mapvensters herstellen bij openen", cfg.value("explorer/restoreTabs", false).toBool());
    auto *libs = box("Bibliotheken weergeven", cfg.value("explorer/showLibraries", false).toBool());
    auto *confirm = box("Bevestiging vragen bij verwijderen", cfg.value("explorer/confirmDelete", false).toBool());
    auto *forget = new QPushButton("Kolombreedtes van alle mappen herstellen", &dlg);
    form->addRow(forget);
    connect(forget, &QPushButton::clicked, &dlg, [forget] {
        QSettings("Arento", "ArentoOS").remove("explorer/folderColumnWidths");
        forget->setEnabled(false);
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    buttons->button(QDialogButtonBox::Cancel)->setText("Annuleren");
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted)
        return;
    cfg.setValue("explorer/startPage", start->currentData());
    cfg.setValue("explorer/showHidden", hidden->isChecked());
    cfg.setValue("explorer/hideExtensions", extensions->isChecked());
    cfg.setValue("explorer/itemCheckboxes", checks->isChecked());
    cfg.setValue("explorer/restoreTabs", restore->isChecked());
    cfg.setValue("explorer/confirmDelete", confirm->isChecked());
    cfg.setValue("explorer/showLibraries", libs->isChecked());
    cfg.sync();
    applyFolderOptions();
    rebuildPlaces();
}

void Explorer::showDriveMenu(const QString &mountPoint, const QPoint &globalPos)
{
    QMenu m(this);
    m.addAction("Openen", this, [this, mountPoint] { navigate(mountPoint); });
    m.addAction("Openen in nieuw tabblad", this, [this, mountPoint] { addTab(mountPoint); });
    m.addSeparator();
    m.addAction("Grootste mappen", this, [this, mountPoint] { openDiskTreemap(mountPoint); });
    m.addAction("Schijfopruiming en controle", this, [] { AppProcess::launch("settings", {"storage"}); });
    if (mountPoint.startsWith("/media/") || mountPoint.startsWith("/run/media/") || mountPoint.startsWith("/mnt/")) {
        m.addSeparator();
        m.addAction("Uitwerpen", this, [this, mountPoint] { ejectExternalDrive(mountPoint); });
        m.addAction("Formatteren...", this, [this, mountPoint] { formatDrive(mountPoint); });
    }
    m.exec(globalPos);
}

void Explorer::formatDrive(const QString &mountPoint)
{
    const QPointer<Explorer> self(this);
    // Only a partition of a removable drive: HOTPLUG is 1 for USB sticks, SD cards and USB disks
    AsyncProc::run("findmnt", {"-n", "-r", "-o", "SOURCE,UUID", "--mountpoint", mountPoint}, this, [self, mountPoint](int, const QString &src, const QString &) {
        const QString device = src.section(' ', 0, 0).trimmed();
        if (!self || !device.startsWith("/dev/"))
            return;
        AsyncProc::run("lsblk", {"-dnro", "HOTPLUG,SIZE", device}, self, [self, mountPoint, device, src](int, const QString &out, const QString &) {
            if (out.section(' ', 0, 0).trimmed() != QLatin1String("1")) {
                QMessageBox::information(self, "Formatteren", "Alleen een usb-stick, geheugenkaart of externe schijf kan hier worden geformatteerd.");
                return;
            }
            QDialog dlg(self);
            dlg.setWindowTitle("Formatteren");
            auto *form = new QFormLayout(&dlg);
            auto *what = new QLabel(&dlg);
            what->setTextFormat(Qt::PlainText);
            what->setText(QString("%1 (%2, %3)").arg(QFileInfo(mountPoint).fileName(), device, out.section(' ', 1).trimmed()));
            auto *type = new QComboBox(&dlg);
            type->addItem("exFAT (Windows, Mac en Linux)", "exfat");
            type->addItem("FAT32 (oude apparaten, bestanden tot 4 GB)", "fat32");
            type->addItem("NTFS (Windows)", "ntfs");
            type->addItem("Versleuteld met een wachtwoord (alleen Linux)", "luks");
            auto *label = new QLineEdit(&dlg);
            label->setMaxLength(11);
            label->setText("USB");
            auto *warning = new QLabel("Alles op dit station wordt gewist. Dat kan niet ongedaan worden gemaakt.", &dlg);
            warning->setStyleSheet("color: #c42b1c; font-weight: 600;");
            warning->setWordWrap(true);
            form->addRow("Station", what);
            form->addRow("Bestandssysteem", type);
            form->addRow("Naam", label);
            auto *password = new QLineEdit(&dlg), *repeat = new QLineEdit(&dlg);
            for (QLineEdit *ed : {password, repeat}) {
                ed->setEchoMode(QLineEdit::Password);
                ed->setEnabled(false);
            }
            password->setPlaceholderText("Minstens 8 tekens. Zonder dit wachtwoord is alles kwijt.");
            form->addRow("Wachtwoord", password);
            form->addRow("Herhalen", repeat);
            form->addRow(warning);
            auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dlg);
            buttons->button(QDialogButtonBox::Cancel)->setText("Annuleren");
            QPushButton *go = buttons->addButton("Alles wissen en formatteren", QDialogButtonBox::DestructiveRole);
            go->setAutoDefault(false);
            buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
            connect(go, &QPushButton::clicked, &dlg, &QDialog::accept);
            connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
            const auto check = [=] {
                const bool locked = type->currentData().toString() == QLatin1String("luks");
                password->setEnabled(locked);
                repeat->setEnabled(locked);
                go->setEnabled(!locked || (password->text().size() >= 8 && password->text() == repeat->text()));
            };
            connect(type, &QComboBox::currentIndexChanged, &dlg, check);
            connect(password, &QLineEdit::textChanged, &dlg, check);
            connect(repeat, &QLineEdit::textChanged, &dlg, check);
            form->addRow(buttons);
            if (dlg.exec() != QDialog::Accepted || !self)
                return;
            static const QRegularExpression unsafe("[^A-Za-z0-9 _-]");
            const QString kind = type->currentData().toString(), name = label->text().remove(unsafe), secret = password->text();
            // The stick can be exchanged while the question is open: another one then has the same device name
            AsyncProc::run("findmnt", {"-n", "-r", "-o", "SOURCE,UUID", "--mountpoint", mountPoint}, self, [=](int, const QString &again, const QString &) {
            if (!self)
                return;
            if (again.trimmed() != src.trimmed()) {
                self->m_status->setText("Er is niets gewist: het station is intussen veranderd.");
                return;
            }
            if (kind == QLatin1String("luks")) {
                if (self->m_currentPath == mountPoint || self->m_currentPath.startsWith(mountPoint + '/'))
                    self->navigate(kThisPcUri);
                self->m_status->setText("Versleutelen van " + device + "...");
                runKeepAlive("udisksctl", {"unmount", "-b", device}, [self, device, name, secret](int code, const QString &, const QString &) {
                    if (code != 0) {
                        if (self) self->m_status->setText("Het station is nog in gebruik. Sluit de bestanden en probeer opnieuw.");
                        return;
                    }
                    // Through D-Bus: the password never appears in the command line of a program
                    QDBusMessage call = QDBusMessage::createMethodCall("org.freedesktop.UDisks2",
                                                                       "/org/freedesktop/UDisks2/block_devices/" + QFileInfo(device).fileName(),
                                                                       "org.freedesktop.UDisks2.Block", "Format");
                    call << QStringLiteral("ext4")
                         << QVariantMap{{"label", name}, {"take-ownership", true}, {"update-partition-type", true},
                                        {"encrypt.passphrase", secret}, {"encrypt.type", "luks2"}};
                    call.setInteractiveAuthorizationAllowed(true);
                    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call, 600000), qApp);
                    QObject::connect(w, &QDBusPendingCallWatcher::finished, w, [self, w, device] {
                        const bool ok = !w->isError();
                        w->deleteLater();
                        // Still open after it was made: close it, so it shows up as a locked drive
                        runKeepAlive("udisksctl", {"lock", "-b", device}, [self, ok](int, const QString &, const QString &) {
                            if (!self) return;
                            self->rebuildPlaces();
                            self->refreshLockedVolumes();
                            self->m_status->setText(ok ? "Klaar. Open de stick met je wachtwoord." : "Versleutelen is niet gelukt of geannuleerd");
                        }, 30000);
                    });
                }, 60000);
                return;
            }
            QStringList make = ProApps3::buildFormatFilesystemCommand(device, kind, name);
            if (make.isEmpty())
                return;
            make[0] = "/usr/sbin/" + make.at(0);
            if (self->m_currentPath == mountPoint || self->m_currentPath.startsWith(mountPoint + '/'))
                self->navigate(kThisPcUri);
            self->m_status->setText("Formatteren van " + device + "...");
            runKeepAlive("udisksctl", {"unmount", "-b", device}, [self, device, make](int code, const QString &, const QString &) {
                if (code != 0) {
                    if (self) self->m_status->setText("Het station is nog in gebruik. Sluit de bestanden en probeer opnieuw.");
                    return;
                }
                runKeepAlive("pkexec", make, [self, device](int made, const QString &, const QString &) {
                    // Also after a failure: the drive comes back when nothing was changed
                    runKeepAlive("udisksctl", {"mount", "-b", device}, [self, made](int, const QString &, const QString &) {
                        if (!self) return;
                        self->rebuildPlaces();
                        self->m_status->setText(made == 0 ? "Formatteren voltooid" : "Formatteren is niet gelukt of geannuleerd");
                    }, 60000);
                }, 600000);
            }, 60000);
            }, 5000);
        }, 5000);
    }, 5000);
}

void Explorer::setViewMode(int mode)
{
    // The grouped tree has no view modes of its own: picking one ends the grouping
    if (m_groupByMode != GroupByMode::None && !isVirtualUri(m_currentPath))
        m_groupByMode = GroupByMode::None;
    m_viewMode = mode;
    syncViewToggles();
    if (mode == 3) {
        if (!isVirtualUri(m_currentPath))
            m_viewStack->setCurrentIndex(1);
        if (searchActive())
            applyNameFilters();
        return;
    }
    if (!isVirtualUri(m_currentPath))
        m_viewStack->setCurrentIndex(0);
    const bool tiles = mode == 6 || mode == 7;
    m_tileDelegate->tileSize = mode == 7 ? QSize(320, 68) : QSize(244, 68);
    m_view->setItemDelegate(tiles ? m_tileDelegate : m_plainDelegate);
    if (mode == 5) {
        m_view->setViewMode(QListView::IconMode);
        m_view->setGridSize(QSize(190, 176));
        m_view->setIconSize(QSize(128, 128));
        m_view->setSpacing(6);
    } else if (tiles) {
        m_view->setViewMode(mode == 6 ? QListView::IconMode : QListView::ListMode);
        m_view->setGridSize(mode == 6 ? QSize(252, 74) : QSize());
        m_view->setIconSize(QSize(48, 48));
        m_view->setSpacing(mode == 6 ? 2 : 0);
    } else if (mode == 0) {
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
    if (searchActive())
        applyNameFilters();
}

void Explorer::toggleDetailsPane()
{
    m_detailsPane->setVisible(!m_detailsPane->isVisible());
    updateDetailsPane();
}

namespace {
// Slow parts of the details pane, collected on a worker thread
struct DetailsProbe {
    QImage preview;
    QString extraMeta;
};

DetailsProbe probeDetails(const QString &path)
{
    DetailsProbe out;
    const QFileInfo fi(path);
    const QString ext = fi.suffix().toLower();
    static const QStringList imgExts = {"png", "jpg", "jpeg", "webp", "bmp", "gif"};

    if (!fi.isDir() && imgExts.contains(ext)) {
        QImageReader r(path);
        r.setAutoTransform(true);
        const QSize origSz = r.size();
        if (origSz.isValid()) {
            // Decode at preview size only; the scaled size applies before the EXIF rotation
            QSize box(236, 176);
            if (r.transformation() & QImageIOHandler::TransformationRotate90)
                box.transpose();
            if (origSz.width() > box.width() || origSz.height() > box.height())
                r.setScaledSize(origSz.scaled(box, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
        }
        out.preview = r.read();
        if (!out.preview.isNull() && origSz.isValid())
            out.extraMeta = QString("\nAfmetingen: %1 × %2 px").arg(origSz.width()).arg(origSz.height());
    } else if (!fi.isDir() && ext == "pdf" && !QStandardPaths::findExecutable("pdftoppm").isEmpty()) {
        QTemporaryDir tmpDir;
        if (tmpDir.isValid()) {
            const QString tmpBase = tmpDir.filePath("pdf_prev");
            QProcess proc;
            proc.start("pdftoppm", {"-png", "-f", "1", "-l", "1", "-singlefile", "-scale-to", "236", path, tmpBase});
            if (proc.waitForFinished(2500))
                out.preview.load(tmpBase + ".png");
        }
    } else if (fi.isDir()) {
        const int cnt = QDir(path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size();
        out.extraMeta = QString("\nInhoud: %1 item(s)").arg(cnt);
    }

    const auto rich = ExplorerExtras::probeRichMetadata(path);
    if (!rich.exifSummary.isEmpty()) out.extraMeta += "\nEXIF: " + rich.exifSummary;
    if (!rich.audioSummary.isEmpty()) out.extraMeta += "\nAudio: " + rich.audioSummary;
    if (!rich.videoSummary.isEmpty()) out.extraMeta += "\nVideo: " + rich.videoSummary;
    if (!rich.shareStatus.isEmpty()) out.extraMeta += "\nDeelstatus: " + rich.shareStatus;
    return out;
}
} // namespace

void Explorer::updateDetailsPane()
{
    if (!m_detailsPane->isVisible())
        return;
    const int generation = ++*m_detailsGeneration;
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
    const QFileInfo fi(filePathOf(sel.first()));
    const QString ext = fi.suffix().toLower();
    m_detTitle->setText(fi.fileName());

    QString extraMeta;
    static const QStringList txtExts = {"txt", "md", "json", "xml", "yml", "yaml", "ini", "conf", "sh", "py", "cpp", "h", "c", "js", "ts", "css", "html", "log", "csv"};

    // Generic icon first; images and PDFs get their preview when the worker is done. Not the
    // icon provider for images: it would decode the whole file right here.
    static const QStringList imgExts = {"png", "jpg", "jpeg", "webp", "bmp", "gif"};
    if (!fi.isDir() && imgExts.contains(ext))
        m_detIcon->setPixmap(WinIcons::fileDoc(64).pixmap(64, 64));
    else
        m_detIcon->setPixmap(sharedIconProvider()->icon(fi).pixmap(64, 64));

    if (!fi.isDir() && txtExts.contains(ext) && fi.size() < 2 * 1024 * 1024) {
        m_detIcon->setPixmap(sharedIconProvider()->icon(fi).pixmap(48, 48));
        QFile f(fi.absoluteFilePath());
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QByteArray raw = f.read(4096);
            m_detTextPreview->setPlainText(QString::fromUtf8(raw));
            m_detTextPreview->show();
            extraMeta = QString("\nRegels (voorbeeld): %1").arg(raw.count('\n') + 1);
        }
    }

    const QString path = fi.absoluteFilePath();
    setDetailsText(path, extraMeta);

    // exiftool, ffprobe, pdftoppm, image decoding and directory listings run off the GUI thread
    AsyncTask::run(this,
        [path, generation, latest = m_detailsGeneration] {
            return latest->load() == generation ? probeDetails(path) : DetailsProbe();
        },
        [this, path, extraMeta, generation](const DetailsProbe &probe) {
            if (generation != m_detailsGeneration->load())
                return; // another item was selected meanwhile
            if (!probe.preview.isNull())
                m_detIcon->setPixmap(QPixmap::fromImage(probe.preview)
                                         .scaled(236, 176, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            setDetailsText(path, extraMeta + probe.extraMeta);
        });
}

void Explorer::setDetailsText(const QString &path, const QString &extraMeta)
{
    const QFileInfo fi(path);
    QString meta = extraMeta;
    const QStringList tags = ExplorerExtras::FileTagStore::tagsForFile(path);
    if (!tags.isEmpty()) meta += "\nTags: " + tags.join(", ");

    QString kind = "Bestandsmap";
    if (!fi.isDir()) {
        kind = fi.suffix().isEmpty() ? QStringLiteral("Bestand") : fi.suffix().toUpper() + "-bestand";
        kind += "\nGrootte: " + formatSize(fi.size());
    }
    m_detMeta->setText(QString("Type: %1%2\nGewijzigd: %3\nPad: %4")
        .arg(kind, meta, fi.lastModified().toString("dd-MM-yyyy HH:mm"), fi.absolutePath()));
}

void Explorer::updateStatus()
{
    const bool splitActive = m_splitView && m_splitViewVisible && m_splitPaneFocused;
    if (splitActive && m_splitView && m_splitView->rootIndex().isValid()) {
        // Split pane: always a real folder; count and selection both come from that pane
        updateStatusFor(m_splitModel->rowCount(m_splitView->rootIndex()));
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
    if (m_viewStack->currentIndex() == 5 && m_groupedTree) {
        int items = 0;
        for (int g = 0; g < m_groupedTree->topLevelItemCount(); ++g)
            items += m_groupedTree->topLevelItem(g)->childCount();
        m_status->setText(QString(items == 1 ? "%1 item" : "%1 items").arg(items));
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
            const QFileInfo fi(filePathOf(idx));
            if (fi.isFile()) totalBytes += fi.size();
        }
        m_status->setText(QString("%1 items   |   %2 geselecteerd (%3)")
            .arg(total).arg(sel.size()).arg(formatSize(totalBytes)));
    } else {
        m_status->setText(QString(total == 1 ? "%1 item" : "%1 items").arg(total));
    }
}

void Explorer::openItem(const QModelIndex &index)
{
    const QString path = filePathOf(index);
    if (isDirAt(index)) {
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
        // Context qApp: the document still opens when this window is closed meanwhile
        runKeepAlive("flatpak", {"info", "org.onlyoffice.desktopeditors"},
                       [path](int code, const QString &, const QString &) {
            if (code == 0)
                QProcess::startDetached("flatpak", {"run", "org.onlyoffice.desktopeditors", path});
            else
                QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        }, 3000);
    } else
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void Explorer::showContextMenu(const QPoint &pos)
{
    auto *v = focusedFileView();
    if (!v) return;
    const QModelIndex hit = v->indexAt(pos);
    // Match Windows Explorer: right-clicking an unselected item selects it first so
    // Delete/Cut/Copy/Rename always operate on the clicked item instead of another selection.
    if (hit.isValid() && v->selectionModel() && !v->selectionModel()->isSelected(hit))
        v->selectionModel()->setCurrentIndex(hit, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    popupContextMenu(QPersistentModelIndex(hit), v->viewport()->mapToGlobal(pos));
}

void Explorer::popupContextMenu(const QPersistentModelIndex &idx, const QPoint &gpos)
{
    if (ContextMenu::classicRequested()) {
        ContextMenu::showClassic(this, gpos, [this, idx](QMenu *m) { fillClassicContextMenu(m, idx); });
        return;
    }
    createContextMenu(idx)->exec(gpos);
}

QMenu *Explorer::createContextMenu(const QPersistentModelIndex &idx)
{
    QMenu *menu = ContextMenu::create(this);
    if (idx.isValid())
        buildItemContextMenu(menu, idx);
    else
        buildBackgroundContextMenu(menu);
    menu->addSeparator();
    ContextMenu::addShowMoreOptions(menu, [this, idx](QMenu *m) { fillClassicContextMenu(m, idx); });
    return menu;
}

QMenu *Explorer::contextMenuForPath(const QString &path)
{
    return createContextMenu(path.isEmpty() ? QPersistentModelIndex() : QPersistentModelIndex(m_model->index(path)));
}

QMenu *Explorer::openClassicContextMenuFromKeyboard(QAbstractItemView *view)
{
    // Shift+F10 / Menu key: straight to the classic menu (as in Windows 11), for the
    // focused item when it is selected, else for the folder itself
    if (!view)
        return nullptr;
    QModelIndex idx = view->currentIndex();
    if (idx.isValid())
        idx = idx.siblingAtColumn(0);
    if (!idx.isValid() || !view->selectionModel() || !view->selectionModel()->isSelected(idx)) {
        idx = QModelIndex();
        if (view->selectionModel()) {
            for (const QModelIndex &i : view->selectionModel()->selectedIndexes()) {
                if (i.column() == 0) {
                    idx = i;
                    break;
                }
            }
        }
    }
    const QRect itemRect = idx.isValid() ? view->visualRect(idx) : QRect();
    const QPoint local = (itemRect.isValid() && view->viewport()->rect().intersects(itemRect))
                             ? itemRect.center()
                             : view->viewport()->rect().center();
    const QPersistentModelIndex pidx(idx);
    // Folder actions (Plakken, Nieuwe map, ...) target the folder shown in the pane the
    // key was pressed in: the split pane can show another folder than the main pane
    const QString targetDir = (m_splitView && view == m_splitView && m_splitView->rootIndex().isValid())
                                  ? filePathOf(m_splitView->rootIndex())
                                  : QString();
    return ContextMenu::showClassic(this, view->viewport()->mapToGlobal(local),
                                    [this, pidx, targetDir](QMenu *m) { fillClassicContextMenu(m, pidx, targetDir); });
}

void Explorer::buildItemContextMenu(QMenu *menu, const QPersistentModelIndex &idx)
{
    const QString path = filePathOf(idx);
    const QFileInfo fi(path);
    const QString lower = path.toLower();
    const bool inTrash = !isVirtualUri(m_currentPath) && isTrashFolder(m_currentPath);

    if (inTrash) {
        ContextMenu::addItem(menu, "undo", "Terugzetten", [this] { restoreFromTrash(); });
        ContextMenu::addItem(menu, "delete", "Verwijderen", [this] { deleteSelected(); }, "Delete");
        ContextMenu::addItem(menu, "properties", "Eigenschappen", [this] { showProperties(); }, "Alt+Enter");
        return;
    }

    // Windows 11 order: Openen, Openen met >, (Vastmaken aan Start), Toevoegen aan favorieten,
    // Comprimeren naar ZIP-bestand, Als pad kopiëren, Eigenschappen. "Vastmaken aan Start" is
    // left out: Start pins apps only, not files or folders.
    ContextMenu::addItem(menu, "open", "Openen", [this, idx] { if (idx.isValid()) openItem(idx); }, "Enter");
    if (fi.isDir()) {
        ContextMenu::addItem(menu, "new_tab", "Openen in nieuw tabblad", [this, path] { addTab(path); });
        const QStringList pinned = QSettings("Arento", "ArentoOS").value("explorer/pinnedFolders").toStringList();
        ContextMenu::addItem(menu, "pin", pinned.contains(path) ? "Losmaken van Snelle toegang" : "Aan Snelle toegang vastmaken",
                             [this, path] { togglePinFolder(path); });
    } else {
        QMenu *openWith = ContextMenu::addSubmenu(menu, "apps", "Openen met");
        openWith->setObjectName(QStringLiteral("openWithSubmenu"));
        static const QStringList photoExts = {"png", "jpg", "jpeg", "webp", "bmp", "gif"};
        if (photoExts.contains(fi.suffix().toLower()))
            ContextMenu::addItem(openWith, "image", QString::fromUtf8("Foto's"), [this, path] { emit openImageRequested(path); });
        ContextMenu::addItem(openWith, "apps", "Een andere app kiezen", [this, path] { showOpenWithDialog(path); });
        // Favorites are the "Favorieten" file tag (own row above the tags in the navigation pane)
        const bool favorite = ExplorerExtras::FileTagStore::tagsForFile(path).contains(QStringLiteral("Favorieten"));
        ContextMenu::addItem(menu, "star", favorite ? "Verwijderen uit favorieten" : "Toevoegen aan favorieten",
                             [this, path, favorite] {
            if (favorite)
                ExplorerExtras::FileTagStore::removeTag(path, QStringLiteral("Favorieten"));
            else
                ExplorerExtras::FileTagStore::addTag(path, QStringLiteral("Favorieten"));
            m_status->setText(favorite ? "Verwijderd uit favorieten" : "Toegevoegd aan favorieten");
            rebuildPlaces();
            updateDetailsPane();
        });
    }
    const bool isArchive = lower.endsWith(".zip") || lower.endsWith(".tar") || lower.endsWith(".tar.gz")
                           || lower.endsWith(".tar.xz") || lower.endsWith(".tgz") || lower.endsWith(".7z")
                           || lower.endsWith(".rar");
    if (isArchive)
        ContextMenu::addItem(menu, "zip", "Alles uitpakken...", [this, path] { extractArchive(path); });
    else if (lower.endsWith(".iso"))
        ContextMenu::addItem(menu, "storage", "Koppelen", [this, path] { mountIsoFile(path); });
    if (ExplorerExtras::isContextExtensionEnabled(QStringLiteral("compress")))
        ContextMenu::addItem(menu, "zip", "Comprimeren naar ZIP-bestand", [this] { compressSelected(); });
    ContextMenu::addItem(menu, "pin", "Aan Start vastmaken", [path] { ShellIpc::sendSetting("pinStart", {path}); });
    ContextMenu::addItem(menu, "link", "Als pad kopiëren", [this] { shareSelected(); }, "Ctrl+Shift+C");
    ContextMenu::addItem(menu, "properties", "Eigenschappen", [this] { showProperties(); }, "Alt+Enter");
    if (fi.isDir() && ExplorerExtras::isContextExtensionEnabled(QStringLiteral("terminal"))) {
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
        {"share", "Delen", [this, path] { showShareMenu(path); }},
        {"delete", "Verwijderen (Delete)", [this] { deleteSelected(); }},
    });
}

void Explorer::showShareMenu(const QString &path)
{
    QMenu menu(this);
    QAction *mail = menu.addAction("E-mail (als bijlage)", this, [path] {
        QProcess::startDetached("xdg-email", {"--attach", path});
    });
    mail->setEnabled(QFileInfo(path).isFile() && !QStandardPaths::findExecutable("xdg-email").isEmpty());
    // LocalSend shares with devices nearby; the file is picked in LocalSend itself
    const QString flatpakApp = QStringLiteral("org.localsend.localsend_app");
    const bool viaFlatpak = QFileInfo::exists("/var/lib/flatpak/app/" + flatpakApp)
                            || QFileInfo::exists(QDir::homePath() + "/.local/share/flatpak/app/" + flatpakApp);
    const QString native = QStandardPaths::findExecutable("localsend_app");
    if (viaFlatpak || !native.isEmpty()) {
        menu.addAction("LocalSend openen (apparaten in de buurt)", this, [path, native, flatpakApp] {
            QGuiApplication::clipboard()->setText(path);
            if (!native.isEmpty())
                QProcess::startDetached(native, {});
            else
                QProcess::startDetached("flatpak", {"run", flatpakApp});
        });
    }
    menu.addAction("Pad kopiëren", this, [path] { QGuiApplication::clipboard()->setText(path); });
    menu.exec(QCursor::pos());
}

void Explorer::buildBackgroundContextMenu(QMenu *menu)
{
    // Windows 11: Weergave >, Sorteren op >, Groeperen op > | Ongedaan maken | Nieuw > |
    // Eigenschappen | Openen in Terminal | Meer opties weergeven; Plakken in the icon row
    QMenu *view = ContextMenu::addSubmenu(menu, "view", "Weergave");
    const auto modes = viewModes();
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
        QMenu *nw = ContextMenu::addSubmenu(menu, "add", "Nieuw");
        fillNewMenu(nw);
        menu->addSeparator();
        // Properties of the folder itself: a right-click on empty space drops the selection
        ContextMenu::addItem(menu, "properties", "Eigenschappen", [this] {
            if (QAbstractItemView *v = focusedFileView())
                v->clearSelection();
            showProperties();
        }, "Alt+Enter");
        menu->addSeparator();
        if (!clipboardFilePaths().isEmpty())
            ContextMenu::addCommandBar(menu, {{"paste", "Plakken (Ctrl+V)", [this] { pasteClipboard(); }}});
        const QString dir = currentDirPath();
        if (ExplorerExtras::isContextExtensionEnabled(QStringLiteral("terminal"))) {
            ContextMenu::addItem(menu, "terminal", "Openen in Terminal", [dir] {
                if (!AppProcess::launch("terminal", {}, dir))
                    QProcess::startDetached("x-terminal-emulator", {"--working-directory=" + dir});
            });
        }
    }
}

void Explorer::fillClassicContextMenu(QMenu *menuPtr, const QPersistentModelIndex &pidx, const QString &targetDir)
{
    // The full ("Meer opties weergeven") menu with every Arento extra
    QMenu &menu = *menuPtr;
    const QModelIndex idx = pidx;
    if (idx.isValid()) {
        const QString path = filePathOf(idx);
        const QFileInfo fi(path);
        const QString lower = path.toLower();
        if (!isVirtualUri(m_currentPath) && isTrashFolder(m_currentPath)) {
            menu.addAction("Terugzetten", this, &Explorer::restoreFromTrash);
            menu.addSeparator();
        }
        menu.addAction("Openen", this, [this, pidx] { if (pidx.isValid()) openItem(pidx); });
        if (fi.isDir()) {
            menu.addAction("Openen in nieuw tabblad", this, [this, path] { addTab(path); });
            const QStringList pinned = QSettings("Arento", "ArentoOS").value("explorer/pinnedFolders").toStringList();
            menu.addAction(pinned.contains(path) ? "Losmaken van Snelle toegang" : "Aan Snelle toegang vastmaken",
                           this, [this, path] { togglePinFolder(path); });
            if (ExplorerExtras::isContextExtensionEnabled(QStringLiteral("smbshare"))) {
                menu.addAction("Toegang verlenen tot (Netwerk delen via Samba)", this, [this, path, name = fi.fileName()] {
                    QString err;
                    if (SysBackends::shareFolderSamba(path, name, &err))
                        m_status->setText("Map gedeeld op lokaal netwerk (Samba): " + name);
                    else
                        QMessageBox::warning(this, "Netwerk delen (Samba)", "Delen mislukt: " + err);
                });
            }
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
        QMenu *sendTo = menu.addMenu("Verzenden naar");
        const auto sendTarget = [this, sendTo](const QString &name, const QString &dir) {
            sendTo->addAction(name, this, [this, dir] {
                QStringList paths;
                for (const QModelIndex &i : selectedFileIndexes())
                    paths << filePathOf(i);
                if (!paths.isEmpty())
                    runFileOperation(paths, dir, false);
            });
        };
        sendTo->addAction("Bureaublad (snelkoppeling maken)", this, [this] {
            const QString desk = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
            int failed = 0;
            for (const QModelIndex &i : selectedFileIndexes())
                failed += NewFile::createShortcut(filePathOf(i), desk).isEmpty() ? 1 : 0;
            m_status->setText(failed > 0 ? QString("%1 snelkoppeling(en) niet gelukt").arg(failed) : QString("Snelkoppeling op het bureaublad gemaakt"));
        });
        sendTarget("Documenten", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
        for (const DriveVolume &drive : driveVolumes()) {
            if (drive.mountPoint != QLatin1String("/"))
                sendTarget(driveNameForMountPoint(drive.mountPoint), drive.mountPoint);
        }
        menu.addAction("Pad kopiëren", this, &Explorer::shareSelected);
        menu.addAction("Delen...", this, [this, path] { showShareMenu(path); });
        menu.addAction("Naam wijzigen", this, &Explorer::renameSelected);
        menu.addAction("Snelkoppeling maken", this, &Explorer::createShortcuts);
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
                const auto listing = ExplorerExtras::archiveListCommand(
                    path, !QStandardPaths::findExecutable("lsar").isEmpty(),
                    !QStandardPaths::findExecutable("unrar").isEmpty());
                const QString prog = listing.first;
                QPointer<QListWidget> safeLst(lst);
                AsyncProc::run(prog, listing.second, &dlg, [safeLst, prog](int code, const QString &out, const QString &) {
                    if (!safeLst) return;
                    safeLst->clear();
                    if (code != 0 || out.isEmpty()) { safeLst->addItem("Kon archiefinhoud niet lezen."); return; }
                    safeLst->addItems(ExplorerExtras::parseArchiveListing(prog, out));
                });
                dlg.exec();
            });
            menu.addAction("Alles uitpakken...", this, [this, path] { extractArchive(path); });
        } else if (lower.endsWith(".iso")) {
            menu.addSeparator();
            menu.addAction("Koppelen (ISO als virtuele schijf)", this, [this, path] { mountIsoFile(path); });
        }
        if (ExplorerExtras::isContextExtensionEnabled(QStringLiteral("compress"))) {
            menu.addAction("Comprimeren naar ZIP", this, &Explorer::compressSelected);
            menu.addAction("Comprimeren naar archief (7z / ZIP / TAR)...", this, [this, path] {
                const QFileInfo fi(path);
                ArchiveCompressDialog dlg({path}, fi.absolutePath(), m_dark, this);
                if (dlg.exec() != QDialog::Accepted) return;
                auto opts = dlg.options();
                const QFileInfo wanted(opts.outputPath);
                // The extension comes from the file name only: a folder like "werk.tar.v1" must not count
                const QString wantedName = wanted.fileName();
                const int tarAt = wantedName.lastIndexOf(".tar.");
                const int dotAt = tarAt > 0 ? tarAt : wantedName.lastIndexOf('.');
                const QString ext = dotAt > 0 ? wantedName.mid(dotAt) : QString();
                opts.outputPath = ExplorerExtras::unusedPath(wanted.absolutePath(), wanted.fileName().chopped(ext.size()), ext);
                const auto cmd = FileOps::buildArchiveCommand(opts);
                const QString outName = QFileInfo(opts.outputPath).fileName();
                const QString target = archiveTargetKey(opts.outputPath);
                if (busyArchiveTargets().contains(target)) {
                    m_status->setText("Comprimeren naar " + outName + " is al bezig");
                    return;
                }
                busyArchiveTargets().insert(target);
                m_status->setText("Archief maken: " + outName + "...");
                const QPointer<Explorer> self(this);
                // Progress window with cancel; the target lock is released on every outcome
                startArchiveJob(cmd.first, cmd.second, QString(), "Comprimeren naar " + outName,
                                [self, outName, target](bool ok, bool cancelled) {
                    busyArchiveTargets().remove(target);
                    if (!self) return;
                    self->refreshView();
                    self->m_status->setText(ok ? ("Gecomprimeerd naar " + outName)
                                               : cancelled ? "Comprimeren naar " + outName + " is geannuleerd"
                                                           : "Comprimeren mislukt");
            });
        });
        }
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
        if (ExplorerExtras::isContextExtensionEnabled(QStringLiteral("clamav")))
            menu.addAction("Scannen met Arento Beveiliging", this, [this, path] { Security::scanPathWithClamAV(path, this); });
        if (ExplorerExtras::isContextExtensionEnabled(QStringLiteral("tags"))) {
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
    // Empty targetDir: the folder of the main pane (no folder actions on virtual pages)
    const bool realTarget = !targetDir.isEmpty() || !isVirtualUri(m_currentPath);
    const QString folderTarget = targetDir.isEmpty() ? currentDirPath() : targetDir;
    menu.setProperty("targetDir", realTarget ? folderTarget : QString());
    if (!clipboardFilePaths().isEmpty() && realTarget)
        menu.addAction("Plakken", this, [this, folderTarget] { pasteClipboardInto(folderTarget); });
    if (!m_undoStack.isEmpty())
        menu.addAction("Ongedaan maken (Ctrl+Z)", this, &Explorer::undoLastAction);
    if (!m_redoStack.isEmpty())
        menu.addAction("Opnieuw (Ctrl+Y)", this, &Explorer::redoLastAction);
    const QString newDir = realTarget ? folderTarget : targetDir;
    menu.addAction("Nieuwe map", this, [this, newDir] { newFolderIn(newDir); });
    fillNewMenu(menu.addMenu("Nieuw"), newDir);
    menu.addSeparator();
    menu.addAction("Contextmenu aanpassen (24H2)...", this, &Explorer::showCustomizeContextMenuDialog);
}


bool Explorer::createFolder(const QString &name)
{
    if (isVirtualUri(m_currentPath))
        return false;
    return createFolderIn(currentDirPath(), name);
}

bool Explorer::createFolderIn(const QString &dir, const QString &name)
{
    if (dir.isEmpty() || name.trimmed().isEmpty())
        return false;
    const QString fullPath = QDir(dir).filePath(name.trimmed());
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
    newFolderIn(QString());
}

void Explorer::newFolderIn(const QString &dir)
{
    // Empty dir: the folder of the main pane
    // Empty dir: the folder of the pane the user works in
    const QString target = dir.isEmpty() ? activePanePath() : dir;
    if (isVirtualUri(target)) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Nieuwe map", "Naam:", QLineEdit::Normal, "Nieuwe map", &ok);
    if (ok && !name.isEmpty())
        createFolderIn(target, name);
}

void Explorer::fillNewMenu(QMenu *menu, const QString &dir)
{
    ContextMenu::addItem(menu, "folder", "Map", [this, dir] { newFolderIn(dir); }, "Ctrl+Shift+N");
    ContextMenu::addItem(menu, "link", "Snelkoppeling", [this, dir] { newShortcutIn(dir); });
    menu->addSeparator();
    for (const NewFile::Kind &kind : NewFile::kinds())
        ContextMenu::addItem(menu, kind.icon, kind.label, [this, kind, dir] { newFileIn(kind, dir); });
}

void Explorer::newFileIn(const NewFile::Kind &kind, const QString &dir)
{
    const QString folder = dir.isEmpty() ? activePanePath() : dir;
    if (isVirtualUri(folder)) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, kind.label, "Naam:", QLineEdit::Normal, kind.defaultName, &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    // Never replaces an existing file
    if (name.contains('/') || !NewFile::create(kind, QDir(folder).filePath(name)))
        m_status->setText("Bestand bestaat al of kon niet worden aangemaakt: " + name);
}

void Explorer::newShortcutIn(const QString &dir)
{
    const QString folder = dir.isEmpty() ? activePanePath() : dir;
    if (isVirtualUri(folder)) return;
    bool ok = false;
    const QString typed = QInputDialog::getText(this, "Snelkoppeling maken", "Locatie van het bestand of de map:",
                                                QLineEdit::Normal, QDir::homePath() + '/', &ok).trimmed();
    if (!ok || typed.isEmpty())
        return;
    const QString target = typed.startsWith("~/") ? QDir::homePath() + typed.mid(1)
                                                  : pathForDriveInput(typed, mountPointsOf(driveVolumes()));
    if (NewFile::createShortcut(target, folder).isEmpty())
        m_status->setText("Snelkoppeling maken is niet gelukt: " + typed);
}

void Explorer::createShortcuts()
{
    int made = 0;
    int failed = 0;
    for (const QModelIndex &i : selectedFileIndexes()) {
        const QString path = filePathOf(i);
        if (NewFile::createShortcut(path, QFileInfo(path).absolutePath()).isEmpty())
            ++failed;
        else
            ++made;
    }
    if (failed > 0)
        m_status->setText(QString("%1 snelkoppeling(en) gemaakt, %2 niet gelukt").arg(made).arg(failed));
    else if (made > 0)
        m_status->setText(QString("%1 snelkoppeling(en) gemaakt").arg(made));
}

void Explorer::focusAddressBar()
{
    m_pathStack->setCurrentIndex(1);
    m_pathEdit->selectAll();
    m_pathEdit->setFocus();
}

void Explorer::stepTab(int step)
{
    const int count = m_tabs->count();
    if (count > 1)
        m_tabs->setCurrentIndex((m_tabs->currentIndex() + step + count) % count);
}

void Explorer::focusNextPane()
{
    // F6: navigation pane, files, address bar, search box
    if (m_places->hasFocus())
        focusFileView();
    else if (m_searchEdit->hasFocus())
        m_places->setFocus(Qt::ShortcutFocusReason);
    else if (m_pathEdit->hasFocus())
        m_searchEdit->setFocus(Qt::ShortcutFocusReason);
    else
        focusAddressBar();
}

void Explorer::toggleFullScreen()
{
    for (QWidget *w = parentWidget(); w; w = w->parentWidget()) {
        if (auto *host = qobject_cast<WinWindow *>(w); host && !host->isStandalone()) {
            host->toggleMaximize(); // part of the desktop window: this is as large as it gets
            return;
        }
    }
    window()->setWindowState(window()->windowState() ^ Qt::WindowFullScreen);
}

void Explorer::copySelected(bool cut)
{
    m_clipPaths.clear();
    m_clipCut = cut;
    for (const QModelIndex &i : selectedFileIndexes())
        m_clipPaths << filePathOf(i);
    if (m_clipPaths.isEmpty())
        return;

    publishClipboard(m_clipPaths, cut);
    m_status->setText(QString("%1 item(s) %2").arg(m_clipPaths.size()).arg(cut ? "geknipt" : "gekopieerd"));
}

QStringList Explorer::clipboardFilePaths(bool *cut) const
{
    // Only what the clipboard holds now: after copying text elsewhere an old cut must not move
    if (cut) *cut = false;
    const QMimeData *md = QApplication::clipboard()->mimeData();
    if (md && md->hasUrls()) {
        QStringList paths;
        for (const QUrl &u : md->urls())
            if (u.isLocalFile()) paths << QDir::cleanPath(u.toLocalFile());
        if (!paths.isEmpty()) {
            if (cut) {
                if (md->hasFormat("x-special/gnome-copied-files"))
                    *cut = md->data("x-special/gnome-copied-files").startsWith("cut");
                else if (md->hasFormat("application/x-kde-cutselection"))
                    *cut = md->data("application/x-kde-cutselection").trimmed() == "1";
            }
            return paths;
        }
    }
    return {};
}

FileOpProgressDialog *Explorer::runFileOperation(const QStringList &sources, const QString &destDir, bool move)
{
    if (sources.isEmpty() || destDir.isEmpty() || isVirtualUri(destDir))
        return nullptr;

    // Dropping / moving onto the Prullenbak = move to trash (with .trashinfo); a copy never does
    if (isTrashFolder(destDir)) {
        if (!move) {
            m_status->setText("Kopiëren naar de Prullenbak kan niet; gebruik Verwijderen of Verplaatsen");
            return nullptr;
        }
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
    if (!QFileInfo(destDir).isDir())
        return nullptr;

    auto *dlg = new FileOpProgressDialog(sources, destDir, move, m_dark, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    connect(dlg, &FileOpProgressDialog::operationFinished, this, [this, dlg, move] {
        const FileOpResult res = dlg->result();
        if (move && (!res.movedPairs.isEmpty() || !res.removedDirs.isEmpty())) {
            UndoEntry u;
            u.kind = UndoEntry::Move;
            u.pairs = res.movedPairs;
            u.removedDirs = res.removedDirs;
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
        paths << filePathOf(i);
    if (paths.isEmpty()) return;
    const QString dir = QFileDialog::getExistingDirectory(this, move ? "Verplaatsen naar map" : "Kopiëren naar map",
                                                          currentDirPath());
    if (!dir.isEmpty())
        runFileOperation(paths, dir, move);
}

void Explorer::startFileDrag(QAbstractItemView *view)
{
    if (!view || !view->selectionModel() || (view->model() != m_model && view->model() != m_splitModel)) return;
    QStringList paths;
    QModelIndex first;
    for (const QModelIndex &i : view->selectionModel()->selectedIndexes()) {
        if (i.column() != 0) continue;
        if (!first.isValid()) first = i;
        paths << filePathOf(i);
    }
    if (paths.isEmpty()) return;

    QList<QUrl> urls;
    for (const QString &p : paths) urls << QUrl::fromLocalFile(p);
    auto *mime = new QMimeData;
    mime->setUrls(urls);                 // text/uri-list: Firefox, Thunderbird, desktop, other Explorers
    mime->setText(paths.join('\n'));

    QPixmap pm = static_cast<const QFileSystemModel *>(view->model())->fileIcon(first).pixmap(48, 48);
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
    drag->exec(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, Qt::CopyAction);
}

QString Explorer::dropTargetDir(QObject *viewport, const QPoint &pos) const
{
    if (viewport == m_places->viewport()) {
        auto *it = m_places->itemAt(pos);
        if (!it) return QString();
        const QString p = it->data(Qt::UserRole).toString();
        if (p.isEmpty() || isVirtualUri(p))
            return QString();
        // The Prullenbak entry accepts its first drop before Trash/files exists
        return (isTrashFolder(p) || QFileInfo(p).isDir()) ? p : QString();
    }
    QAbstractItemView *view = nullptr;
    if (viewport == m_view->viewport()) view = m_view;
    else if (viewport == m_treeView->viewport()) view = m_treeView;
    else if (m_splitView && viewport == m_splitView->viewport()) view = m_splitView;
    if (!view) return QString();
    const QModelIndex idx = view->indexAt(pos);
    if (idx.isValid() && (isDirAt(idx) || filePathOf(idx).endsWith(".zip", Qt::CaseInsensitive)))
        return filePathOf(idx);
    if (view == m_splitView) {
        const QString root = filePathOf(m_splitView->rootIndex());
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
    // Some sources only offer plain text: accept it when every line is an existing absolute path
    if (paths.isEmpty() && md && md->hasText() && !md->hasUrls()) {
        for (QString line : md->text().split('\n', Qt::SkipEmptyParts)) {
            if (line.endsWith('\r'))
                line.chop(1); // a line separator, not part of the name; other spaces are
            if (line.isEmpty())
                continue;
            if (!QDir::isAbsolutePath(line) || !QFileInfo::exists(line)) {
                paths.clear();
                break;
            }
            paths << QDir::cleanPath(line);
        }
    }
    if (paths.isEmpty()) {
        de->ignore();
        return true;
    }

    const QString target = QDir::cleanPath(dropTargetDir(viewport, de->position().toPoint()));
    const bool toTrash = !target.isEmpty() && target != "." && isTrashFolder(target);
    const bool toZip = target.endsWith(".zip", Qt::CaseInsensitive) && QFileInfo(target).isFile();
    bool allowed = !target.isEmpty() && target != "." && (toTrash || toZip || QFileInfo(target).isDir());
    const bool link = FileOps::dropActionForModifiers(de->modifiers()) == Qt::LinkAction && (de->possibleActions() & Qt::LinkAction) && !toTrash && !toZip;
    if (allowed) {
        bool allInTarget = true;
        for (const QString &p : paths) {
            if (p == target) { allowed = false; break; }           // onto itself
            if (QFileInfo(p).absolutePath() != target) allInTarget = false;
        }
        if (allInTarget && !link) allowed = false;                 // same folder: Windows does nothing
    }

    // Without a key: move on the same drive, copy to another one
    Qt::DropAction act = FileOps::dropActionForModifiers(de->modifiers(), allowed && !toZip && FileOps::onSameDrive(paths, target));
    if (!(de->possibleActions() & act))
        act = (de->possibleActions() & Qt::CopyAction) ? Qt::CopyAction
            : (de->possibleActions() & Qt::MoveAction) ? Qt::MoveAction : Qt::IgnoreAction;
    if (toTrash) // a drop on the Prullenbak deletes, whatever the modifiers say
        act = (de->possibleActions() & Qt::MoveAction) ? Qt::MoveAction : Qt::IgnoreAction;
    if (toZip) // adding never removes the originals
        act = (de->possibleActions() & Qt::CopyAction) ? Qt::CopyAction : Qt::IgnoreAction;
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
        // An external source may delete its files as soon as it is told "moved", which is before
        // the deferred transfer runs: report a copy and do the move here
        if (move && !de->source())
            de->setDropAction(Qt::CopyAction);
        // Defer: the drag source may still be inside QDrag::exec()
        if (toZip) {
            QTimer::singleShot(0, this, [this, paths, target] { addToArchive(paths, target); });
            return true;
        }
        if (link) {
            QTimer::singleShot(0, this, [this, paths, target] {
                int made = 0;
                for (const QString &p : paths)
                    made += NewFile::createShortcut(p, target).isEmpty() ? 0 : 1;
                refreshView();
                m_status->setText(QString("%1 snelkoppeling(en) gemaakt").arg(made));
            });
            return true;
        }
        QTimer::singleShot(0, this, [this, paths, target, move] { runFileOperation(paths, target, move); });
    }
    return true;
}

void Explorer::shareSelected()
{
    QStringList paths;
    for (const QModelIndex &i : selectedFileIndexes())
        paths << filePathOf(i);
    if (paths.isEmpty() && !isVirtualUri(activePanePath()))
        paths << activePanePath();
    if (!paths.isEmpty()) {
        QApplication::clipboard()->setText(paths.join('\n'));
        m_status->setText(QString("Gekopieerd naar klembord (%1 pad(en))").arg(paths.size()));
    }
}

void Explorer::pasteClipboard()
{
    const QString dir = activePanePath();
    if (isVirtualUri(dir)) return;
    pasteClipboardInto(dir);
}

void Explorer::pasteClipboardInto(const QString &dir)
{
    if (dir.isEmpty()) return;
    bool cut = false;
    const QStringList paths = clipboardFilePaths(&cut);
    if (paths.isEmpty()) return;
    auto *dlg = runFileOperation(paths, dir, cut);
    if (dlg && cut) {
        connect(dlg, &FileOpProgressDialog::operationFinished, this, [this, paths] {
            // A cut can only be pasted once (Windows behaviour), but what was not moved
            // (skipped, cancelled, failed) stays cut
            QStringList left;
            for (const QString &p : paths) {
                if (QFileInfo::exists(p) || QFileInfo(p).isSymLink())
                    left << p;
            }
            if (left.size() == paths.size())
                return;
            bool stillCut = false;
            if (clipboardFilePaths(&stillCut) != paths || !stillCut)
                return; // something newer was copied meanwhile
            m_clipPaths = left;
            if (left.isEmpty())
                QApplication::clipboard()->clear();
            else
                publishClipboard(left, true);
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
    // Decide by what is selected, not by the main pane's path: in split view (F3) the
    // selection may live in the other pane.
    const auto trashSel = selectedFileIndexes();
    QStringList trashPaths;
    for (const QModelIndex &i : trashSel) {
        const QString p = filePathOf(i);
        if (!p.isEmpty() && !trashFilesDirContaining(p).isEmpty()) trashPaths << p;
    }
    if (!trashSel.isEmpty() && trashPaths.size() == trashSel.size()) {
        if (QMessageBox::warning(this, "Definitief verwijderen",
                QString("Weet je zeker dat je %1 definitief uit de Prullenbak wilt verwijderen?").arg(itemsPhrase(trashPaths)),
                QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
            return;
        int removedCount = 0;
        int failedCount = 0;
        for (const QString &p : trashPaths) {
            const QFileInfo fi(p);
            const QString filesDir = trashFilesDirContaining(p);
            const bool removed = (fi.isDir() && !fi.isSymLink())
                                     ? QDir(p).removeRecursively()
                                     : QFile::remove(p);
            if (removed) {
                // Only top-level entries of Trash/files have metadata; a nested file must not
                // take the .trashinfo of a same-named top-level item with it
                if (QFileInfo(fi.absolutePath()).canonicalFilePath()
                    == QFileInfo(filesDir).canonicalFilePath())
                    QFile::remove(QDir(FileOps::trashInfoDirForFiles(filesDir))
                                      .filePath(fi.fileName() + ".trashinfo"));
                ++removedCount;
            } else {
                ++failedCount;
            }
        }
        refreshView();
        m_status->setText(failedCount > 0
            ? QString("%1 item(s) verwijderd, %2 kon(den) niet worden verwijderd").arg(removedCount).arg(failedCount)
            : QString("%1 item(s) definitief verwijderd uit de Prullenbak").arg(removedCount));
        return;
    }
    const auto sel = selectedFileIndexes();
    if (sel.isEmpty()) return;
    // Snapshot file paths before the modal dialog so background model updates cannot invalidate QModelIndex.
    QStringList paths;
    paths.reserve(sel.size());
    for (const QModelIndex &i : sel) {
        const QString p = filePathOf(i);
        if (!p.isEmpty())
            paths << p;
    }
    if (paths.isEmpty()) return;
    // As in Windows: no question by default, Ctrl+Z brings the items back
    if (QSettings("Arento", "ArentoOS").value("explorer/confirmDelete", false).toBool()
        && QMessageBox::question(this, "Verwijderen",
            QString("Weet je zeker dat je %1 naar de Prullenbak wilt verplaatsen?").arg(itemsPhrase(paths)))
        != QMessageBox::Yes)
        return;

    QStringList failedTrash;
    UndoEntry trashUndo;
    trashUndo.kind = UndoEntry::Trash;
    for (const QString &path : paths) {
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
                QString("Dit past niet in de Prullenbak: %1.\nWil je het definitief verwijderen?")
                    .arg(itemsPhrase(failedTrash)),
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
            for (const QString &p : failedTrash) {
                const QFileInfo fi(p);
                // Never follow a top-level directory symlink with removeRecursively()
                if (!fi.isSymLink() && fi.isDir()) QDir(p).removeRecursively();
                else QFile::remove(p);
            }
        }
    }
}

void Explorer::deletePermanently()
{
    QStringList paths;
    bool allInTrash = true;
    for (const QModelIndex &i : selectedFileIndexes()) {
        const QString p = filePathOf(i);
        if (p.isEmpty())
            continue;
        paths << p;
        allInTrash = allInTrash && !trashFilesDirContaining(p).isEmpty();
    }
    if (paths.isEmpty())
        return;
    if (allInTrash) {
        deleteSelected(); // asks the same question and clears the .trashinfo files as well
        return;
    }
    const QString what = itemsPhrase(paths);
    if (QMessageBox::warning(this, "Definitief verwijderen",
            QString("Weet je zeker dat je %1 definitief wilt verwijderen?\n"
                    "Dit gaat niet naar de Prullenbak en kan niet ongedaan worden gemaakt.").arg(what),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    m_status->setText("Bezig met verwijderen...");
    AsyncTask::run(this, [paths] {
        int failed = 0;
        for (const QString &p : paths) {
            const QFileInfo fi(p);
            // A link to a folder: only the link goes, never what is in the folder
            const bool removed = (fi.isDir() && !fi.isSymLink()) ? QDir(p).removeRecursively() : QFile::remove(p);
            if (!removed)
                ++failed;
        }
        return failed;
    }, [this, total = int(paths.size())](int failed) {
        refreshView();
        m_status->setText(failed > 0
            ? QString("%1 item(s) definitief verwijderd, %2 kon(den) niet worden verwijderd").arg(total - failed).arg(failed)
            : QString("%1 item(s) definitief verwijderd").arg(total));
    });
}

void Explorer::showProperties()
{
    const auto sel = selectedFileIndexes();
    const QString path = sel.isEmpty() ? currentDirPath() : filePathOf(sel.first());
    const QFileInfo fi(path);
    if (!fi.exists()) return;

    QDialog dlg(this);
    dlg.setWindowTitle(QString("Eigenschappen van %1").arg(fi.fileName().isEmpty() ? path : fi.fileName()));
    dlg.setFixedSize(520, 430);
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
    // Applied with OK. Hidden is the dot before the name; read-only means something else for a folder here
    auto *readOnly = new QCheckBox("Alleen-lezen", tGen);
    readOnly->setObjectName("propReadOnly");
    readOnly->setChecked(!fi.permissions().testFlag(QFileDevice::WriteOwner));
    readOnly->setEnabled(fi.isFile() && !fi.isSymLink());
    auto *hidden = new QCheckBox("Verborgen", tGen);
    hidden->setObjectName("propHidden");
    hidden->setChecked(fi.fileName().startsWith('.'));
    hidden->setEnabled(!sel.isEmpty());
    auto *marks = new QHBoxLayout;
    marks->addWidget(readOnly);
    marks->addWidget(hidden);
    marks->addStretch();
    form->addRow("Kenmerken:", marks);
    gl->addLayout(form);
    gl->addStretch();
    tabs->addTab(tGen, "Algemeen");

    // Tab 2: Beveiliging (Interactieve bestandsrechten)
    auto *tSec = new QWidget(tabs);
    auto *sl = new QVBoxLayout(tSec);
    sl->addWidget(new QLabel("<b>Bestandsmachtigingen</b>", tSec));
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
    // Hashed on a worker thread; closing the dialog cancels it
    auto cancelHash = std::make_shared<std::atomic_bool>(false);
    connect(&dlg, &QDialog::finished, &dlg, [cancelHash] { cancelHash->store(true); });
    connect(hashBtn, &QPushButton::clicked, &dlg, [path, hashLbl, hashBtn, cancelHash] {
        hashBtn->setEnabled(false);
        hashLbl->setText("SHA-256: bezig met berekenen...");
        AsyncTask::run(hashLbl,
            [path, cancelHash] { return ExplorerExtras::sha256OfFile(path, cancelHash.get()); },
            [hashLbl, hashBtn](const QByteArray &hex) {
                hashBtn->setEnabled(true);
                hashLbl->setText(hex.isEmpty() ? QString("SHA-256: bestand kon niet worden gelezen")
                                               : "SHA-256: " + QString::fromLatin1(hex));
            });
    });
    dl->addWidget(hashBtn, 0, Qt::AlignLeft);
    dl->addWidget(hashLbl);
    dl->addStretch();
    tabs->addTab(tDet, "Details");

    // Tab 4: Vorige versies (Timeshift snapshots)
    auto *tVer = new QWidget(tabs);
    auto *vvl = new QVBoxLayout(tVer);
    vvl->addWidget(new QLabel("<b>Vorige versies uit Bestandsgeschiedenis en herstelpunten</b>", tVer));
    auto *verList = new QListWidget(tVer);
    verList->setAccessibleName("Vorige versies");
    auto *verStatus = new QLabel("Vorige versies zoeken...", tVer);
    verStatus->setWordWrap(true);
    auto *verBtn = new QPushButton(fi.isDir() ? "Map openen" : "Kopie terugzetten", tVer);
    verBtn->setEnabled(false);
    vvl->addWidget(verList, 1);
    vvl->addWidget(verStatus);
    vvl->addWidget(verBtn, 0, Qt::AlignLeft);
    auto versions = std::make_shared<QList<ExplorerExtras::FileVersion>>();
    AsyncTask::run(tVer, [path, history = SystemTools::historyFolder()] {
                       auto found = SystemTools::historyVersions(path, history) + ExplorerExtras::previousVersions(path);
                       std::stable_sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.modified > b.modified; });
                       return found;
                   },
                   [versions, verList, verStatus](const QList<ExplorerExtras::FileVersion> &found) {
        *versions = found;
        for (const auto &v : found)
            verList->addItem(QString("%1   (%2, herstelpunt %3)")
                .arg(v.modified.toString("dd-MM-yyyy HH:mm"), formatSize(v.size), v.snapshot));
        verStatus->setText(found.isEmpty()
            ? QStringLiteral("Geen vorige versies gevonden. Zet Bestandsgeschiedenis aan bij Instellingen, "
                             "Systeemherstel & Back-up om ze voortaan te bewaren.")
            : QStringLiteral("Een teruggezette kopie komt naast het huidige bestand te staan."));
    });
    connect(verList, &QListWidget::currentRowChanged, verBtn, [verBtn](int row) { verBtn->setEnabled(row >= 0); });
    connect(verBtn, &QPushButton::clicked, tVer, [versions, verList, verStatus, verBtn, path, isDir = fi.isDir()] {
        const int row = verList->currentRow();
        if (row < 0 || row >= versions->size())
            return;
        const ExplorerExtras::FileVersion version = versions->at(row);
        if (isDir) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(version.path));
            return;
        }
        verBtn->setEnabled(false);
        verStatus->setText("Kopie terugzetten...");
        AsyncTask::run(verStatus, [version, path] { return ExplorerExtras::restoreVersionCopy(version, path); },
                       [verStatus, verBtn](const QString &copy) {
            verBtn->setEnabled(true);
            verStatus->setText(copy.isEmpty() ? QStringLiteral("Terugzetten is mislukt (geen rechten of te weinig ruimte).")
                                              : "Teruggezet als " + QFileInfo(copy).fileName());
        });
    });
    tabs->addTab(tVer, "Vorige versies");

    if (fi.isDir()) {
        auto *tLook = new QWidget(tabs);
        tLook->setObjectName("propLook");
        auto *lookLayout = new QVBoxLayout(tLook);
        lookLayout->addWidget(new QLabel("<b>Pictogram van deze map</b>", tLook));
        auto *preview = new QLabel(tLook);
        const auto showLook = [preview, path] { preview->setPixmap(folderIconOf(path, 64).pixmap(64, 64)); };
        showLook();
        lookLayout->addWidget(preview);
        const auto choose = [this, path, showLook](const QString &look) {
            FolderLook::setLook(path, look);
            folderLookChanged();
            showLook();
        };
        auto *colors = new QHBoxLayout;
        static const QList<QPair<QString, QString>> kColors = {{"Blauw", "#0078d4"}, {"Groen", "#16a34a"}, {"Rood", "#d13438"}, {"Paars", "#8764b8"},
                                                               {"Oranje", "#f7630c"}, {"Roze", "#e3008c"}, {"Grijs", "#767676"}};
        for (const auto &color : kColors) {
            auto *swatch = new QToolButton(tLook);
            swatch->setFixedSize(28, 28);
            swatch->setStyleSheet("background: " + color.second + "; border-radius: 14px; border: none;");
            swatch->setToolTip(color.first);
            swatch->setAccessibleName(color.first);
            connect(swatch, &QToolButton::clicked, &dlg, [choose, color] { choose(color.second); });
            colors->addWidget(swatch);
        }
        colors->addStretch();
        lookLayout->addLayout(colors);
        auto *own = new QHBoxLayout;
        auto *picture = new QPushButton("Eigen afbeelding...", tLook);
        connect(picture, &QPushButton::clicked, &dlg, [&dlg, choose] {
            const QString file = QFileDialog::getOpenFileName(&dlg, "Afbeelding kiezen", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                                                              "Afbeeldingen (*.png *.jpg *.jpeg *.webp *.svg *.ico)");
            if (!file.isEmpty())
                choose(file);
        });
        auto *otherColor = new QPushButton("Andere kleur...", tLook);
        connect(otherColor, &QPushButton::clicked, &dlg, [&dlg, choose] {
            const QColor color = QColorDialog::getColor(QColor("#0078d4"), &dlg, "Kleur van de map");
            if (color.isValid())
                choose(color.name());
        });
        auto *standard = new QPushButton("Standaard", tLook);
        connect(standard, &QPushButton::clicked, &dlg, [choose] { choose(QString()); });
        for (QPushButton *b : {picture, otherColor, standard})
            own->addWidget(b);
        own->addStretch();
        lookLayout->addLayout(own);
        lookLayout->addStretch();
        tabs->addTab(tLook, "Aanpassen");
    }

    vl->addWidget(tabs, 1);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    bb->button(QDialogButtonBox::Cancel)->setText("Annuleren");
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    vl->addWidget(bb);
    const bool wasReadOnly = readOnly->isChecked();
    const bool wasHidden = hidden->isChecked();
    if (dlg.exec() != QDialog::Accepted)
        return;
    if (readOnly->isChecked() != wasReadOnly) {
        QFileDevice::Permissions now = QFileInfo(path).permissions(); // the Beveiliging tab may have changed them
        const auto write = QFileDevice::WriteOwner | QFileDevice::WriteUser;
        if (readOnly->isChecked())
            now &= ~(write | QFileDevice::WriteGroup | QFileDevice::WriteOther);
        else
            now |= write;
        if (!QFile::setPermissions(path, now))
            QMessageBox::warning(this, "Eigenschappen", "Alleen-lezen kon niet worden gewijzigd (geen rechten).");
    }
    if (hidden->isChecked() != wasHidden) {
        QString name = fi.fileName();
        static const QRegularExpression dots("^\\.+");
        name = hidden->isChecked() ? '.' + name : name.remove(dots);
        const QString renamed = fi.dir().filePath(name);
        if (name.isEmpty() || QFileInfo::exists(renamed) || !QFile::rename(path, renamed)) {
            QMessageBox::warning(this, "Eigenschappen", "Verborgen kon niet worden gewijzigd. Bestaat er al iets met die naam?");
            return;
        }
        UndoEntry u;
        u.kind = UndoEntry::Rename;
        u.pairs.append({path, renamed});
        m_undoStack.append(u);
        m_redoStack.clear();
        refreshView();
    }
}

void Explorer::extractArchive(const QString &path)
{
    const QFileInfo fi(path);
    const QString outDir = ExplorerExtras::unusedPath(fi.absolutePath(), ExplorerExtras::archiveBaseName(path), QString());
    QDir().mkpath(outDir);

    const auto plan = extractPlan(path, outDir);
    m_status->setText("Uitpakken naar " + outDir + "...");
    const QPointer<Explorer> self(this);
    startArchiveJob(plan.first, plan.second, QString(), "Uitpakken: " + fi.fileName(),
                    [self, outDir](bool ok, bool cancelled) {
        // Only succeeds when nothing was extracted (e.g. a password-protected archive)
        const bool removed = !ok && QDir().rmdir(outDir);
        if (!self) return;
        self->refreshView();
        if (ok)
            self->m_status->setText("Uitgepakt naar " + outDir);
        else if (cancelled)
            self->m_status->setText(removed ? QString("Uitpakken geannuleerd")
                                            : "Uitpakken geannuleerd; deels uitgepakte bestanden staan in " + outDir);
        else
            self->m_status->setText("Uitpakken mislukt (wachtwoord nodig, archief beschadigd of unzip/tar/7z ontbreekt)");
    });
}

QPair<QString, QStringList> Explorer::extractPlan(const QString &archive, const QString &outDir)
{
    // The password switches keep the tools from prompting: an encrypted archive fails at once
    const QString lower = archive.toLower();
    if (lower.endsWith(".zip"))
        return {"unzip", {"-n", "-P", "", "--", archive, "-d", outDir}};
    const QPair<QString, QStringList> sevenZip{"7z", {"x", "-y", "-p", "-o" + outDir, "--", archive}};
    if (lower.endsWith(".7z"))
        return sevenZip;
    if (lower.endsWith(".rar")) {
        if (!QStandardPaths::findExecutable("unrar").isEmpty())
            return {"unrar", {"x", "-o-", "-p-", "--", archive, outDir + "/"}};
        return sevenZip;
    }
    return {"tar", {"--force-local", "--no-same-owner", "--no-same-permissions", "-xf", archive, "-C", outDir}};
}

void Explorer::startArchiveJob(const QString &program, const QStringList &args, const QString &workDir,
                               const QString &title, std::function<void(bool ok, bool cancelled)> onDone)
{
    // Parented to the application, not to an Explorer: closing the window does not abort the job
    auto *proc = new QProcess(qApp);
    // Keeps the program running when the last window closes; released with the process
    auto lock = std::make_shared<QEventLoopLocker>();
    if (!workDir.isEmpty())
        proc->setWorkingDirectory(workDir);
    proc->setStandardInputFile(QProcess::nullDevice()); // nobody can answer a prompt
    proc->setStandardOutputFile(QProcess::nullDevice());
    proc->setStandardErrorFile(QProcess::nullDevice());

    auto *dlg = new QDialog;
    dlg->setObjectName("archiveProgress");
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(title);
    dlg->setMinimumWidth(360);
    auto *vl = new QVBoxLayout(dlg);
    auto *label = new QLabel(title, dlg);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    vl->addWidget(label);
    auto *bar = new QProgressBar(dlg);
    bar->setRange(0, 0); // the tools report no usable progress
    bar->setTextVisible(false);
    vl->addWidget(bar);
    auto *cancelBtn = new QPushButton("Annuleren", dlg);
    cancelBtn->setObjectName("archiveCancel");
    vl->addWidget(cancelBtn, 0, Qt::AlignRight);
    connect(cancelBtn, &QPushButton::clicked, dlg, &QDialog::reject);

    auto cancelled = std::make_shared<bool>(false);
    connect(dlg, &QDialog::rejected, proc, [proc, cancelled] {
        *cancelled = true;
        // SIGTERM first: zip then removes its temporary file
        proc->terminate();
        QTimer::singleShot(3000, proc, &QProcess::kill);
    });

    const QPointer<QDialog> guard(dlg);
    auto done = std::make_shared<bool>(false);
    auto finish = [proc, guard, cancelled, done, onDone, lock](bool ok) {
        if (*done) return;
        *done = true;
        proc->deleteLater();
        if (guard) {
            guard->hide();
            guard->deleteLater();
        }
        if (onDone) onDone(ok, !ok && *cancelled);
    };
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), proc,
            [finish](int code, QProcess::ExitStatus st) { finish(st == QProcess::NormalExit && code == 0); });
    connect(proc, &QProcess::errorOccurred, proc, [proc, finish](QProcess::ProcessError) {
        if (proc->state() == QProcess::NotRunning)
            finish(false);
    });

    // Quick jobs finish without flashing a window
    QTimer::singleShot(400, dlg, [dlg, done] { if (!*done) dlg->show(); });
    proc->start(program, args);
}

void Explorer::compressSelected()
{
    const auto sel = selectedFileIndexes();
    if (sel.isEmpty()) return;
    QStringList paths;
    for (const auto &i : sel)
        paths << filePathOf(i);
    const auto plan = compressPlan(paths);
    if (plan.first.isEmpty()) return;
    const QString zipName = plan.second.at(1);
    // Two zip runs writing the same archive would overwrite each other
    auto &busy = busyArchiveTargets();
    const QString target = archiveTargetKey(QDir(plan.first).absoluteFilePath(zipName));
    if (busy.contains(target)) {
        m_status->setText("Comprimeren naar " + zipName + " is al bezig");
        return;
    }
    busy.insert(target);
    m_status->setText("Comprimeren naar " + zipName + "...");
    const QPointer<Explorer> self(this);
    startArchiveJob("zip", plan.second, plan.first, "Comprimeren naar " + zipName,
                    [self, zipName, target](bool ok, bool cancelled) {
        busyArchiveTargets().remove(target);
        if (!self) return;
        self->refreshView();
        self->m_status->setText(ok ? "Gecomprimeerd naar " + zipName
                                   : cancelled ? "Comprimeren naar " + zipName + " is geannuleerd"
                                               : "Comprimeren naar " + zipName + " is mislukt");
    });
}

QString Explorer::archiveTargetKey(const QString &path)
{
    // Walk the path as the kernel does: a symlinked folder is followed before a ".." after it is
    // applied, so no lexical cleanPath() up front. Missing folders and the file name stay as is.
    const QString full = QDir::isAbsolutePath(path) ? path : QDir::currentPath() + '/' + path;
    QStringList parts = full.split('/', Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return QDir::rootPath();
    const QString name = parts.takeLast();
    QString dir = QDir::rootPath();
    for (const QString &part : std::as_const(parts)) {
        if (part == ".") continue;
        if (part == "..") {
            dir = QFileInfo(dir).path(); // dir is already physical here
            continue;
        }
        dir = QDir(dir).filePath(part);
        const QString canonical = QFileInfo(dir).canonicalFilePath();
        if (!canonical.isEmpty())
            dir = canonical;
    }
    const QString target = QDir::cleanPath(QDir(dir).filePath(name));
    // An existing file symlink is written through: reserve the file it points to
    const QString canonical = QFileInfo(target).canonicalFilePath();
    return canonical.isEmpty() ? target : canonical;
}

QPair<QString, QStringList> Explorer::compressPlan(const QStringList &paths)
{
    if (paths.isEmpty()) return {};
    // The selection may come from the split pane, which can show another folder than the
    // main view: work in the folder of the selected items, not in the current folder.
    const QString workDir = QFileInfo(paths.first()).absolutePath();
    const QDir base(workDir);
    // Never add to (and so overwrite) an archive that is already there
    QString zipName = QFileInfo(ExplorerExtras::unusedPath(
        workDir, ExplorerExtras::archiveBaseName(paths.first()), ".zip")).fileName();
    if (zipName.startsWith('-'))
        zipName.prepend("./");
    QStringList args = {"-r", zipName};
    for (const QString &p : paths) {
        QString rel = base.relativeFilePath(QFileInfo(p).absoluteFilePath());
        if (rel.startsWith('-'))
            rel.prepend("./");
        args << rel;
    }
    return {workDir, args};
}

void Explorer::emptyTrash()
{
    if (QMessageBox::warning(this, "Prullenbak leegmaken",
            "Weet je zeker dat je alle items in de Prullenbak definitief wilt verwijderen?",
            QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
        return;
    int failed = 0;
    // Empty the trash that is on screen (home or a per-volume trash)
    QString filesDir = isVirtualUri(m_currentPath) ? QString() : trashFilesDirFor(m_currentPath);
    if (filesDir.isEmpty())
        filesDir = trashFilesDir();
    const QString infoDir = FileOps::trashInfoDirForFiles(filesDir);
    for (const auto &e : QDir(filesDir).entryInfoList(
             QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
        // Never follow a directory symlink into its target when emptying the Trash
        const bool removed = (!e.isSymLink() && e.isDir())
            ? QDir(e.absoluteFilePath()).removeRecursively()
            : QFile::remove(e.absoluteFilePath());
        if (removed)
            QFile::remove(QDir(infoDir).filePath(e.fileName() + ".trashinfo"));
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
    QString filesDir;
    for (const auto &i : sel) {
        filesDir = trashFilesDirFor(QFileInfo(filePathOf(i)).absolutePath());
        if (!filesDir.isEmpty())
            break;
    }
    if (filesDir.isEmpty())
        filesDir = trashFilesDir();
    filesDir = QDir::cleanPath(filesDir);
    const QString filesCanon = QFileInfo(filesDir).canonicalFilePath();
    const QString trashDir = FileOps::trashRootForFiles(filesDir); // .../Trash, or $topdir/.Trash-$uid
    const QString infoDir = FileOps::trashInfoDirForFiles(filesDir);
    QList<QPair<QString, QString>> items;
    QHash<QString, QString> infoForSrc;
    int rejectedCount = 0;
    for (const auto &i : sel) {
        const QString src = QDir::cleanPath(filePathOf(i));
        const QFileInfo sfi(src);
        // Only top-level entries of Trash/files carry a .trashinfo
        if (QFileInfo(sfi.absolutePath()).canonicalFilePath() != filesCanon) continue;
        const QString infoFile = QDir(infoDir).filePath(sfi.fileName() + ".trashinfo");
        QString target;
        bool rejected = false;
        QFile f(infoFile);
        if (f.open(QIODevice::ReadOnly))
            target = FileOps::trashInfoOriginalPath(QString::fromUtf8(f.readAll()), trashDir, &rejected);
        if (rejected) {
            ++rejectedCount;
            continue;
        }
        if (target.isEmpty())
            target = QDir(QDir::homePath()).filePath(sfi.fileName());
        QDir().mkpath(QFileInfo(target).absolutePath());
        items.append({src, target});
        infoForSrc.insert(src, infoFile);
    }
    if (items.isEmpty()) {
        m_status->setText(rejectedCount > 0
            ? "Onveilig herstelpad geweigerd: item blijft in de Prullenbak"
            : "Selecteer items in de Prullenbak om terug te zetten");
        return;
    }
    auto *dlg = new FileOpProgressDialog(items, true, m_dark, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setOperationVerb("Terugzetten");
    connect(dlg, &FileOpProgressDialog::operationFinished, this, [this, dlg, infoForSrc, rejectedCount] {
        const FileOpResult res = dlg->result();
        for (const auto &pr : res.movedPairs)
            QFile::remove(infoForSrc.value(QDir::cleanPath(pr.first)));
        refreshView();
        QString msg = QString("%1 item(s) teruggezet naar de oorspronkelijke locatie").arg(res.movedPairs.size());
        if (rejectedCount > 0)
            msg += QString(", %1 geweigerd wegens een onveilig herstelpad").arg(rejectedCount);
        m_status->setText(msg);
    });
    // A folder merged into an existing one moves file by file, and failures must be visible
    connect(dlg, &FileOpProgressDialog::operationFinished, this, [this, dlg, infoForSrc] {
        for (auto it = infoForSrc.cbegin(); it != infoForSrc.cend(); ++it) {
            const QFileInfo left(it.key());
            if (!left.exists() && !left.isSymLink())
                QFile::remove(it.value());
        }
        const QStringList errors = dlg->result().errors;
        if (!errors.isEmpty())
            QMessageBox::warning(this, "Terugzetten", errors.mid(0, 8).join('\n'));
    });
    dlg->start();
}

void Explorer::rebuildGalleryPage()
{
    const int generation = ++*m_galleryGeneration;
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
                // Decoded in the background, below the priority of the details pane
                AsyncTask::run(pic,
                    [file = fi.absoluteFilePath(), generation, latest = m_galleryGeneration] {
                        if (latest->load() != generation)
                            return QImage();
                        QImageReader r(file);
                        r.setAutoTransform(true);
                        r.setScaledSize(QSize(148, 96));
                        return r.read();
                    },
                    [pic](const QImage &img) {
                        if (!img.isNull())
                            pic->setPixmap(QPixmap::fromImage(img));
                    }, -1);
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
    uriEdit->installEventFilter(this); // Ctrl+E / Ctrl+F reach the search box
    uriEdit->setPlaceholderText("smb://192.168.1.10/gedeeld  of  sftp://gebruiker@server/pad");
    auto *connBtn = new QPushButton("Verbinden", connCard);
    connBtn->setObjectName("actionBtn");
    connBtn->setFocusPolicy(Qt::NoFocus);
    connect(connBtn, &QPushButton::clicked, this, [this, uriEdit] {
        const QString uri = uriEdit->text().trimmed();
        if (uri.isEmpty()) return;
        QPointer<Explorer> self(this);
        const bool started = ExplorerExtras::mountGvfsUri(uri, QString(), QString(), [self, uri](bool mounted) {
            if (!self) return;
            self->m_status->setText(mounted
                ? ("Verbonden met " + uri)
                : ("Verbinding mislukt: " + uri + " (wachtwoord nodig? Gebruik Netwerkverbinding toevoegen)"));
            // Only rebuild the page when it is still the one on screen
            if (mounted && self->m_currentPath == kNetworkUri)
                self->rebuildNetworkPage();
        });
        m_status->setText(started ? ("Verbinding maken met " + uri + "...") : ("Kan niet verbinden met " + uri));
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
            auto *btn = new QPushButton(WinIcons::network(22, QColor("#0067c0")), "  " + prettyGvfsName(fi.fileName()), container);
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
    m_status->setText("ISO koppelen...");
    // Generous deadlines: udisks may wait for a polkit password
    AsyncProc::run("udisksctl", {"loop-setup", "-f", path}, this,
                   [this](int code, const QString &out, const QString &) {
        if (code != 0) {
            m_status->setText("ISO koppelen mislukt (controleer of udisks2 actief is)");
            return;
        }
        const QRegularExpression re("(/dev/loop\\d+)");
        const auto m = re.match(out);
        if (!m.hasMatch()) {
            m_status->setText("ISO koppelen mislukt (geen loop-apparaat)");
            return;
        }
        const QString loopDev = m.captured(1);
        AsyncProc::run("udisksctl", {"mount", "-b", loopDev}, this,
                       [this, loopDev](int, const QString &, const QString &) {
            // Ask for the mount point instead of reading udisksctl's translated message; this also
            // finds a disc that the automounter mounted first
            AsyncProc::run("findmnt", {"-n", "-f", "-o", "TARGET", "--source", loopDev}, this,
                           [this, loopDev](int, const QString &mnt, const QString &) {
                if (mnt.isEmpty()) {
                    m_status->setText("ISO koppelen mislukt");
                    // No leftover /dev/loopN; also finishes when the window is closed meanwhile
                    const QPointer<Explorer> self(this);
                    runKeepAlive("udisksctl", {"loop-delete", "-b", loopDev},
                                 [self, loopDev](int code, const QString &, const QString &) {
                        if (self && code != 0)
                            self->m_status->setText("ISO koppelen mislukt; " + loopDev + " kon niet worden opgeruimd");
                    }, 60000);
                    return;
                }
                rebuildPlaces();
                addTab(mnt);
                m_status->setText("ISO gekoppeld op " + mnt);
            }, 5000);
        }, 60000);
    }, 60000);
}

void Explorer::showOpenWithDialog(const QString &path)
{
    QDialog dlg(this);
    dlg.setWindowTitle("Openen met...");
    dlg.resize(400, 480);
    auto *vl = new QVBoxLayout(&dlg);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    auto *hdr = new QLabel(&dlg);
    hdr->setTextFormat(Qt::PlainText);
    hdr->setText(QString("Kies een app om %1 te openen").arg(QFileInfo(path).fileName()));
    hdr->setWordWrap(true);
    hdr->setStyleSheet("font-weight: 600;");
    vl->addWidget(hdr);

    auto *filter = new QLineEdit(&dlg);
    filter->setPlaceholderText("Apps zoeken");
    filter->setClearButtonEnabled(true);
    vl->addWidget(filter);

    auto *list = new QListWidget(&dlg);
    list->setIconSize(QSize(24, 24));
    const QString mime = QMimeDatabase().mimeTypeForFile(path).name();
    const QList<DesktopAppEntry> all = AppIndex::allApps();
    QList<DesktopAppEntry> choices = AppIndex::appsForMimeType(mime, all);
    const int suggested = int(choices.size());
    for (const DesktopAppEntry &app : all) {
        const bool listed = std::any_of(choices.cbegin(), choices.cend(),
                                        [&app](const DesktopAppEntry &c) { return c.desktopFile == app.desktopFile; });
        if (!listed)
            choices << app;
    }
    auto addHeading = [list](const QString &text) {
        auto *it = new QListWidgetItem(text, list);
        it->setFlags(Qt::NoItemFlags);
    };
    auto addCommand = [list](const QString &name, const QString &command, const QIcon &icon) {
        auto *it = new QListWidgetItem(icon, name, list);
        it->setData(Qt::UserRole, command);
    };
    addHeading("Aanbevolen");
    if (mime.startsWith("image/"))
        addCommand("Foto's", "__photos__", WinIcons::fluentGlyph("app", 24));
    addCommand("Standaardapp", "xdg-open", WinIcons::fluentGlyph("app", 24));
    for (int i = 0; i < choices.size(); ++i) {
        if (i == suggested)
            addHeading("Andere apps");
        auto *it = new QListWidgetItem(AppIndex::iconForApp(choices.at(i), 24), choices.at(i).name, list);
        it->setData(Qt::UserRole + 1, QFileInfo(choices.at(i).desktopFile).fileName());
        it->setData(Qt::UserRole + 2, i);
        it->setToolTip(choices.at(i).comment);
    }
    addCommand("Terminal", "x-terminal-emulator", WinIcons::fluentGlyph("app", 24));
    list->setCurrentRow(1);
    connect(filter, &QLineEdit::textChanged, list, [list](const QString &text) {
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *it = list->item(i);
            it->setHidden(!text.isEmpty() && (it->flags() == Qt::NoItemFlags || !it->text().contains(text, Qt::CaseInsensitive)));
        }
        for (int i = 0; i < list->count(); ++i) {
            if (!list->item(i)->isHidden() && list->item(i)->flags() != Qt::NoItemFlags) {
                list->setCurrentRow(i);
                break;
            }
        }
    });
    connect(list, &QListWidget::itemDoubleClicked, &dlg, &QDialog::accept);
    vl->addWidget(list, 1);

    auto *alwaysChk = new QCheckBox("Altijd deze app gebruiken voor dit bestandstype", &dlg);
    vl->addWidget(alwaysChk);
    connect(list, &QListWidget::currentItemChanged, alwaysChk, [alwaysChk](QListWidgetItem *now) {
        const bool installed = now && !now->data(Qt::UserRole + 1).toString().isEmpty();
        alwaysChk->setEnabled(installed); // only an installed app can become the default
        if (!installed)
            alwaysChk->setChecked(false);
    });
    alwaysChk->setEnabled(false);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    vl->addWidget(bb);

    if (dlg.exec() != QDialog::Accepted || !list->currentItem() || list->currentItem()->isHidden())
        return;

    const QString cmd = list->currentItem()->data(Qt::UserRole).toString();
    const QString deskId = list->currentItem()->data(Qt::UserRole + 1).toString();
    if (alwaysChk->isChecked() && !deskId.isEmpty()) {
        // Per MIME type the choice of the latest request wins, whatever order the queries answer in
        static int requestCounter = 0;
        static QHash<QString, int> appliedRequest;
        const int request = ++requestCounter;
        runKeepAlive("xdg-mime", {"query", "filetype", path},
                       [deskId, request](int code, const QString &mime, const QString &) {
            if (code != 0 || mime.isEmpty() || appliedRequest.value(mime, 0) > request)
                return;
            appliedRequest.insert(mime, request);
            QProcess::startDetached("xdg-mime", {"default", deskId, mime});
        }, 5000);
    }

    if (cmd == "__photos__") {
        emit openImageRequested(path);
    } else if (!deskId.isEmpty()) {
        AppIndex::launchApp(choices.at(list->currentItem()->data(Qt::UserRole + 2).toInt()), {path});
    } else if (cmd == "x-terminal-emulator") {
        // A terminal runs a program; anything else opens in the terminal editor
        QProcess::startDetached(cmd, QFileInfo(path).isExecutable()
                                         ? QStringList{"-e", path}
                                         : QStringList{"-e", "sensible-editor", path},
                                QFileInfo(path).absolutePath());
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
    m_status->setText("Apparaat uitwerpen: " + mountPoint + "...");
    // Run on the application: closing the window must not abort the eject half way
    const QPointer<Explorer> self(this);
    runKeepAlive("findmnt", {"-n", "-o", "SOURCE", mountPoint},
                   [self, mountPoint](int, const QString &dev, const QString &) {
        if (dev.isEmpty()) {
            if (self) self->m_status->setText("Kon schijfapparaat niet bepalen voor " + mountPoint);
            return;
        }
        if (self) {
            // "/media/usb" must not match "/media/usb2"
            const auto onDrive = [&mountPoint](const QString &p) {
                return p == mountPoint || p.startsWith(mountPoint + '/');
            };
            if (self->m_splitView && self->m_splitView->rootIndex().isValid()
                && onDrive(filePathOf(self->m_splitView->rootIndex())))
                self->m_splitView->setRootIndex(self->m_splitModel->index(QDir::homePath()));
            if (onDrive(self->m_currentPath))
                self->navigate(kThisPcUri);
        }

        // Long deadline: flushing a slow USB stick takes a while
        runKeepAlive("udisksctl", {"unmount", "-b", dev},
                       [self, dev, mountPoint](int code, const QString &, const QString &) {
            if (code != 0) {
                if (self) self->m_status->setText("Kon schijf niet uitwerpen (mogelijk nog in gebruik)");
                return;
            }
            if (dev.startsWith("/dev/mapper/") || dev.startsWith("/dev/dm-")) {
                // Encrypted volume: close it, then switch off the drive it is on
                runKeepAlive("sh", {"-c", "p=$(lsblk -nrso PATH \"$1\" | sed -n 2p); [ -n \"$p\" ] && udisksctl lock -b \"$p\" && udisksctl power-off -b \"$p\"", "sh", dev},
                             [self, mountPoint](int lockCode, const QString &, const QString &) {
                    if (!self) return;
                    self->rebuildPlaces();
                    self->refreshLockedVolumes();
                    self->m_status->setText(lockCode == 0 ? "Apparaat veilig verwijderd: " + mountPoint
                                                          : "Ontkoppeld, maar het apparaat kon niet worden verwijderd: " + mountPoint);
                }, 60000);
                return;
            }
            // A mounted ISO is a loop device: delete it, there is nothing to power off
            runKeepAlive("udisksctl", {dev.startsWith("/dev/loop") ? "loop-delete" : "power-off", "-b", dev},
                           [self, mountPoint](int offCode, const QString &, const QString &) {
                if (!self) return;
                self->rebuildPlaces();
                self->m_status->setText(offCode == 0
                    ? "Apparaat veilig verwijderd: " + mountPoint
                    : "Ontkoppeld, maar het apparaat kon niet worden verwijderd: " + mountPoint);
            }, 60000);
        }, 300000);
    }, 5000);
}

void Explorer::undoLastAction()
{
    if (m_undoStack.isEmpty()) {
        m_status->setText("Niets om ongedaan te maken");
        return;
    }
    const UndoEntry u = m_undoStack.takeLast();
    int undone = 0;
    // Folders that a merge-move emptied and removed come back first (empty, parents as needed)
    // Only folders that are gone now get their old permissions back: decide that before mkpath,
    // which also creates a removed parent while making its child
    QList<QPair<QString, QFileDevice::Permissions>> recreated;
    for (const auto &d : u.removedDirs) {
        if (!QFileInfo::exists(d.first))
            recreated.append(d);
    }
    // Owner-only until the files are back, so nothing is exposed and a read-only folder can be filled
    QList<QPair<QString, QFileDevice::Permissions>> doneDirs, failedDirs;
    for (const auto &d : u.removedDirs) {
        if (!recreated.contains(d))
            doneDirs.append(d);
    }
    for (const auto &d : std::as_const(recreated)) {
        if (!QDir().mkpath(d.first)) {
            failedDirs.append(d);
            continue;
        }
        doneDirs.append(d);
        QFile::setPermissions(d.first, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        ++undone;
    }
    QList<QPair<QString, QString>> undonePairs;
    QList<QPair<QString, QString>> remainingPairs;
    for (const auto &pr : u.pairs) {
        const QString &origPath = pr.first;
        const QString &newPath = pr.second;
        bool ok = false;
        if (u.kind == UndoEntry::NewFolder) {
            const QFileInfo nfi(newPath);
            // Only remove the folder if it is still an empty non-symlink directory:
            // never recursively destroy user files placed inside it.
            if (!newPath.isEmpty() && !nfi.isSymLink() && nfi.isDir()) {
                if (QDir().rmdir(newPath)) {
                    ok = true;
                } else {
                    m_status->setText("Map is niet leeg en werd niet verwijderd bij Ongedaan maken");
                }
            }
        } else if (!newPath.isEmpty() && (QFileInfo::exists(newPath) || QFileInfo(newPath).isSymLink())) {
            QDir().mkpath(QFileInfo(origPath).absolutePath());
            if (FileOps::movePathNoClobber(newPath, origPath)) {
                if (u.kind == UndoEntry::Trash)
                    QFile::remove(QDir(FileOps::trashInfoDirForFiles(QFileInfo(newPath).absolutePath()))
                                      .filePath(QFileInfo(newPath).fileName() + ".trashinfo"));
                ok = true;
            }
        }
        if (ok) {
            undonePairs.append(pr);
            ++undone;
        } else {
            remainingPairs.append(pr);
        }
    }
    // Children first, so a restrictive parent is closed last
    for (const auto &d : std::as_const(recreated))
        QFile::setPermissions(d.first, d.second);
    // An entry of removed folders only (no pairs) stays redoable too
    if (!undonePairs.isEmpty() || (u.pairs.isEmpty() && undone > 0)) {
        UndoEntry redoEntry = u;
        redoEntry.pairs = undonePairs;
        redoEntry.removedDirs = doneDirs;
        m_redoStack.append(redoEntry);
    }
    // When not a single file came back, the whole entry is retried
    const bool noneMoved = !u.pairs.isEmpty() && undonePairs.isEmpty();
    if (!remainingPairs.isEmpty() || !failedDirs.isEmpty()) {
        UndoEntry remEntry = u;
        remEntry.pairs = remainingPairs;
        remEntry.removedDirs = noneMoved ? u.removedDirs : failedDirs;
        m_undoStack.append(remEntry);
    }
    refreshView();
    m_status->setText(QString("Ongedaan gemaakt (%1 item(s))").arg(undone));
}

void Explorer::redoLastAction()
{
    if (m_redoStack.isEmpty()) {
        m_status->setText("Niets om opnieuw uit te voeren");
        return;
    }
    UndoEntry u = m_redoStack.takeLast();
    int redone = 0;
    QList<QPair<QString, QString>> updatedPairs;
    QList<QPair<QString, QString>> remainingPairs;
    for (const auto &pr : u.pairs) {
        const QString &origPath = pr.first;
        const QString &newPath = pr.second;
        bool ok = false;
        if (u.kind == UndoEntry::NewFolder) {
            if (QDir().mkpath(newPath)) {
                updatedPairs.append(pr);
                ok = true;
            }
        } else if (u.kind == UndoEntry::Trash) {
            if (!origPath.isEmpty() && (QFileInfo::exists(origPath) || QFileInfo(origPath).isSymLink())) {
                QString trashedPath;
                if (QFile::moveToTrash(origPath, &trashedPath)) {
                    updatedPairs.append({origPath, trashedPath});
                    ok = true;
                }
            }
        } else if (!origPath.isEmpty() && (QFileInfo::exists(origPath) || QFileInfo(origPath).isSymLink())) {
            QDir().mkpath(QFileInfo(newPath).absolutePath());
            if (FileOps::movePathNoClobber(origPath, newPath)) {
                updatedPairs.append(pr);
                ok = true;
            }
        }
        if (ok)
            ++redone;
        else
            remainingPairs.append(pr);
    }
    // Remove the re-created folders again, only when empty (rmdir never touches content)
    // (recorded children-first, so walking forward removes the deepest folder first)
    QList<QPair<QString, QFileDevice::Permissions>> goneDirs, stillDirs;
    for (const auto &d : u.removedDirs) {
        if (QDir().rmdir(d.first)) {
            ++redone;
            goneDirs.append(d);
        } else if (QFileInfo::exists(d.first)) {
            stillDirs.append(d);
        } else {
            goneDirs.append(d);
        }
    }
    if (!updatedPairs.isEmpty() || (u.pairs.isEmpty() && redone > 0)) {
        UndoEntry undoEntry = u;
        undoEntry.pairs = updatedPairs;
        undoEntry.removedDirs = goneDirs;
        m_undoStack.append(undoEntry);
    }
    const bool noneMoved = !u.pairs.isEmpty() && updatedPairs.isEmpty();
    if (!remainingPairs.isEmpty() || !stillDirs.isEmpty()) {
        UndoEntry remEntry = u;
        remEntry.pairs = remainingPairs;
        remEntry.removedDirs = noneMoved ? u.removedDirs : stillDirs;
        m_redoStack.append(remEntry);
    }
    refreshView();
    m_status->setText(QString("Opnieuw uitgevoerd (%1 item(s))").arg(redone));
}

void Explorer::runContentSearch()
{
    if (isVirtualUri(m_currentPath) || m_searchQuery.isEmpty())
        return;
    const QString needle = m_searchQuery;
    m_contentSearch = true;
    ExplorerExtras::SearchOptions options;
    options.text = needle;
    options.types = typeFilters();
    options.content = true;
    options.subfolders = m_searchSubfolders;
    options.hidden = m_model->filter().testFlag(QDir::Hidden);
    options.maxScanned = 2000;
    // The size and date filters stay in force, also when the search is repeated
    options.minBytes = static_cast<qint64>(searchMinMb()) * 1024LL * 1024LL;
    if (searchMaxDays() > 0)
        options.modifiedSince = QDateTime::currentDateTime().addDays(-searchMaxDays());
    const QString dir = m_currentPath;
    const int generation = ++*m_searchGeneration;
    options.cancelled = [generation, latest = m_searchGeneration] { return latest->load() != generation; };
    m_status->setText(QString("Zoeken in bestandsinhoud naar '%1'...").arg(needle));
    AsyncTask::run(this,
        [dir, options] { return ExplorerExtras::findFiles(dir, options); },
        [this, needle, dir, generation](const QStringList &found) {
            // Dropped when the folder, the search term or a filter changed meanwhile
            if (generation != m_searchGeneration->load() || dir != m_currentPath || needle != m_searchQuery)
                return;
            QStringList names;
            bool below = false;
            for (const QString &p : found) {
                const QFileInfo fi(p);
                below = below || fi.absolutePath() != m_currentPath;
                names << ExplorerExtras::escapeNameFilter(fi.fileName());
            }
            if (below || found.isEmpty() || m_groupByMode != GroupByMode::None) {
                showSearchResults(found);
            } else {
                if (m_showingResults) {
                    m_showingResults = false;
                    m_viewStack->setCurrentIndex(m_viewMode == 3 ? 1 : 0);
                }
                m_model->setNameFilters(names);
            }
            m_status->setText(found.isEmpty()
                ? QString("Geen bestandsinhoud gevonden voor '%1'").arg(needle)
                : QString("Inhoudszoekopdracht: %1 bestand(en) bevatten '%2'").arg(found.size()).arg(needle));
        });
}

QWidget *Explorer::searchBox() const
{
    return m_searchEdit;
}
