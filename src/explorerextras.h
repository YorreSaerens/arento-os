#pragma once
#include <QDateTime>
#include <QDialog>
#include <QFileInfoList>
#include <QFileSystemModel>
#include <QCache>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>
#include <memory>

namespace ExplorerExtras {

// "Afbeeldingen" for ~/Pictures and so on; empty for every other folder
QString knownFolderName(const QString &path);

// 1. Rich Details Pane Metadata (EXIF camera, MP3/FLAC tags, Video codec/FPS, Samba share status)
struct RichMetadata {
    QString dimensions;
    QString exifSummary;  // ISO, aperture, shutter, GPS
    QString audioSummary; // Artist, album, bitrate
    QString videoSummary; // Codec, FPS
    QString shareStatus;  // Shared via Samba or Private
};
RichMetadata probeRichMetadata(const QString &filePath);

// Parsers for the helper programs, by field name so a missing tag cannot shift the others
QString parseExifJson(const QByteArray &json); // `exiftool -j`
struct MediaInfo {
    QString artist;
    QString album;
    QString codec;
    QString fps;
    qint64 bitRate = 0; // bit/s, 0 = unknown
    double duration = 0; // seconds, 0 = unknown
};
QStringList ffprobeArguments(const QString &filePath);
MediaInfo parseFfprobeJson(const QByteArray &json);
// True when `net usershare info` output shares exactly this folder (not merely a path below it)
bool usershareContains(const QString &usershareInfo, const QString &dirPath);

// Program + arguments that list an archive: unzip for .zip, lsar/unrar for .rar, 7z for .7z, else tar
QPair<QString, QStringList> archiveListCommand(const QString &path, bool hasLsar, bool hasUnrar);
QStringList parseArchiveListing(const QString &program, const QString &output);
// Name without the archive extension ("a.tar.gz" -> "a"); dotfiles and folders keep their full name
QString archiveBaseName(const QString &path);
// "<dir>/<base><ext>", or "<base> (2)<ext>", ... when that already exists
QString unusedPath(const QString &dir, const QString &base, const QString &ext);

// A file name as QFileSystemModel name filter: "[", "]", "*" and "?" are literal characters
QString escapeNameFilter(const QString &name);

struct SearchOptions {
    QString text;           // file name (or content) contains this
    QStringList types;      // "*.ext" patterns, empty = every type
    qint64 minBytes = 0;
    QDateTime modifiedSince; // invalid = any date
    bool subfolders = true;
    bool hidden = false;
    bool content = false;    // search inside files instead of in their names
    int maxScanned = 5000;
    int maxResults = 500;
    std::function<bool()> cancelled; // polled between files; may be empty
};
QStringList findFiles(const QString &root, const SearchOptions &options);

// 2. Persistent File Tags & Color Labels
class FileTagStore {
public:
    static void addTag(const QString &filePath, const QString &tag);
    static void removeTag(const QString &filePath, const QString &tag);
    static QStringList tagsForFile(const QString &filePath);
    static QStringList filesWithTag(const QString &tag);
    static QStringList presetColorLabels();
};

// 3. Full GVFS / GIO + Keyring Integration (smb, sftp, ftp, mtp, gphoto2, davs/Nextcloud, google-drive)
struct GvfsMountInfo {
    QString name;
    QString uri;
    QString scheme;
};
QStringList supportedGvfsSchemes();

// Encrypted partitions without an opened volume, from "lsblk -J -o NAME,PATH,FSTYPE"
QStringList lockedVolumes(const QByteArray &lsblkJson);
// The user name belongs in the URI: gio takes it from there
QString gvfsUriWithUser(const QString &uri, const QString &user);
// Runs `gio mount`, answering its prompts with user and password; done(mounted) reports the result
bool mountGvfsUri(const QString &uri, const QString &user = QString(), const QString &password = QString(),
                  std::function<void(bool)> done = {});
QList<GvfsMountInfo> parseGvfsMounts(const QString &gioMountOutput);

// 4. Fast Disk Space Treemap Analyzer ("Grootste mappen" from Deze pc)
struct FolderUsage {
    QString path;
    QString name;
    qint64 bytes = 0;
};
// Blocks while walking the tree: run it on a worker thread. Stops early once *cancel is set.
QList<FolderUsage> scanLargestFolders(const QString &rootDir, int maxFolders = 12,
                                      const std::atomic_bool *cancel = nullptr);
// SHA-256 as hex; empty when the file cannot be read or *cancel is set. Blocks: use a worker thread.
QByteArray sha256OfFile(const QString &path, const std::atomic_bool *cancel = nullptr);

// Older copies of a file or folder in the Timeshift (rsync) snapshots, newest first. Copies equal to
// the current file or to the next newer one are left out. Reads the disk: use a worker thread.
struct FileVersion {
    QString snapshot; // "2026-12-01_10-00-01"
    QString path;     // inside the snapshot
    QDateTime modified;
    qint64 size = 0;
};
QList<FileVersion> previousVersions(const QString &path, const QString &snapshotRoot = QStringLiteral("/timeshift/snapshots"));
// Copies a version next to the current file as "<name> (versie <snapshot>)<ext>", so nothing is
// overwritten. Returns the new path, empty on failure. Blocks while copying.
QString restoreVersionCopy(const FileVersion &version, const QString &originalPath);

// Small picture of a photo or video through the shared cache in ~/.cache/thumbnails; null when there
// is none. Blocks while decoding: use a worker thread.
QImage loadThumbnail(const QString &path);
bool hasThumbnail(const QString &path); // by extension

// 5. 24H2 Customizable Context Menu Extensions
bool isContextExtensionEnabled(const QString &extId);
void setContextExtensionEnabled(const QString &extId, bool enabled);
QList<QPair<QString, QString>> availableContextExtensions();

// 6. Gallery Year/Month Timeline Grouping (for 50,000+ photos virtual scroll)
struct TimelineBucket {
    QString yearMonth; // e.g. "2026-12"
    QString label;     // e.g. "december 2026"
    QStringList paths;
};
QList<TimelineBucket> groupPhotosByYearMonth(const QFileInfoList &photos);

} // namespace ExplorerExtras

// QFileSystemModel with the extra Details columns: Rechten, Auteur, Afmetingen, Duur, Bitrate
class ExplorerFsModel : public QFileSystemModel
{
public:
    static constexpr int kFirstExtraColumn = 4;
    static QStringList extraColumnKeys() { return {"rechten", "auteur", "afmetingen", "duur", "bitrate"}; }

    using QFileSystemModel::QFileSystemModel;
    // "foto" instead of "foto.jpg"; renaming still shows the whole name
    void setExtensionsHidden(bool hidden);
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    // Text of an extra column. Duur and Bitrate come from ffprobe in the background: the text
    // is empty at first and onReady runs once the value is known.
    QString extraText(const QFileInfo &info, int column, std::function<void()> onReady = {}) const;

private:
    void startProbes() const;
    QIcon thumbnail(const QFileInfo &info) const;
    void startThumbnails() const;

    mutable QHash<QString, ExplorerExtras::MediaInfo> m_media;
    mutable QHash<QString, QList<std::function<void()>>> m_waiting; // queued or running paths
    mutable QHash<QString, qint64> m_failed; // time of the last failed probe (ms since epoch)
    bool m_hideExtensions = false;
    mutable QStringList m_queue;
    mutable int m_running = 0;
    mutable QCache<QString, QIcon> m_thumbs{200}; // a null icon: tried, no picture
    mutable QList<QPair<QString, QString>> m_thumbQueue; // key, path
    mutable int m_thumbsRunning = 0;
};

// Interactive Squarified Treemap Dialog launched from Deze pc
class DiskTreemapDialog : public QDialog
{
    Q_OBJECT
public:
    explicit DiskTreemapDialog(const QString &rootDir, bool dark, QWidget *parent = nullptr);
    ~DiskTreemapDialog() override;
    // Empty until the background scan has finished
    QList<ExplorerExtras::FolderUsage> usages() const { return m_usages; }
    bool isScanning() const { return m_scanning; }

private:
    QList<ExplorerExtras::FolderUsage> m_usages;
    std::shared_ptr<std::atomic_bool> m_cancel;
    bool m_scanning = true;
};
