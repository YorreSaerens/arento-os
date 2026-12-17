#pragma once
#include <QDialog>
#include <QFileInfoList>
#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <atomic>
#include <memory>

namespace ExplorerExtras {

// 1. Rich Details Pane Metadata (EXIF camera, MP3/FLAC tags, Video codec/FPS, Samba share status)
struct RichMetadata {
    QString dimensions;
    QString exifSummary;  // ISO, aperture, shutter, GPS
    QString audioSummary; // Artist, album, bitrate
    QString videoSummary; // Codec, FPS
    QString shareStatus;  // Shared via Samba or Private
};
RichMetadata probeRichMetadata(const QString &filePath);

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
bool mountGvfsUri(const QString &uri, const QString &user = QString(), const QString &password = QString());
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
