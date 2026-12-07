#pragma once
#include <QDialog>
#include <QFileInfoList>
#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>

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
QList<FolderUsage> scanLargestFolders(const QString &rootDir, int maxFolders = 12);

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
    QList<ExplorerExtras::FolderUsage> usages() const { return m_usages; }

private:
    QList<ExplorerExtras::FolderUsage> m_usages;
};
