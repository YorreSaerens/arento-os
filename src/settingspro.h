#pragma once
#include "appindex.h"
#include <QDateTime>
#include <QImage>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QWidget>

namespace SettingsPro {

// 1. Default Apps per File Extension & URI Protocol
struct DefaultAppMapping {
    QString key;         // e.g. ".pdf", ".png", ".mp4", ".code", "https:", "mailto:", "magnet:", "steam:"
    QString mimeType;    // e.g. "application/pdf", "x-scheme-handler/https"
    QString desktopId;   // e.g. "app.zen_browser.zen.desktop"
    QString description;
};

// "x-scheme-handler/irc" for "irc:", the MIME type of ".webp" for ".webp", else empty
QString mimeTypeForDefaultAppKey(const QString &key);
QList<DefaultAppMapping> listDefaultAppMappings();
QList<DefaultAppMapping> searchDefaultAppMappings(const QString &query);
QString builtinDesktopName(const QString &desktopId); // empty when it is not part of Arento OS
// The app that really opens this type: the choice or the standard one when installed, else another
// installed app that can, else empty
QString installedAppFor(const DefaultAppMapping &mapping, const QList<DesktopAppEntry> &installed);
void setDefaultAppForKey(const QString &key, const QString &desktopId);
QString defaultAppForKey(const QString &key);

// 2. Automatic Storage Sense Schedule
enum class StorageSchedule { Off = 0, Daily = 1, Weekly = 2, Monthly = 3 };

struct StorageSenseConfig {
    // Deletes files without asking, so nothing runs until the user has chosen a schedule
    StorageSchedule schedule = StorageSchedule::Off;
    int trashMaxDays = 30;    // 0 = never
    int downloadsMaxDays = 0; // 0 = never
};
struct StorageSenseResult {
    int trashDeleted = 0;     // old items deleted from the Prullenbak
    int downloadsTrashed = 0; // unused downloads moved to the Prullenbak
};

void saveStorageSenseConfig(const StorageSenseConfig &cfg);
StorageSenseConfig loadStorageSenseConfig();
int storageScheduleDays(StorageSchedule schedule); // 0 = off
// Not changed, moved into the folder or opened since the cutoff
bool isUnusedDownload(const QDateTime &modified, const QDateTime &changed, const QDateTime &read, const QDateTime &cutoff);
// Blocks: use a worker thread. With a trash folder of its own (tests) the Downloads folder is left alone.
// dryRun only counts.
StorageSenseResult runStorageSenseCleanup(const StorageSenseConfig &cfg, bool dryRun = true, const QString &overrideTrashDir = QString());

// 3. Disk Usage by Category
struct DiskCategoryUsage {
    QString name;   // Apps, Documenten, Afbeeldingen, Video's, Tijdelijke bestanden, Systeem
    qint64 bytes = 0;
    QString colorHex;
};

QList<DiskCategoryUsage> scanDiskUsageByCategory(const QString &homeDir = QString());

class DiskCategoryBarWidget : public QWidget
{
    Q_OBJECT
public:
    explicit DiskCategoryBarWidget(const QList<DiskCategoryUsage> &cats, QWidget *parent = nullptr);
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QList<DiskCategoryUsage> m_cats;
};

// 4. Nearby Share (LocalSend Protocol)
struct NearbyPeer {
    QString alias;
    QString ip;
    int port = 53317;
    QString deviceModel;
};

QByteArray buildLocalSendMulticastAnnouncement(const QString &alias, int port = 53317);
NearbyPeer parseLocalSendAnnouncement(const QByteArray &jsonPayload, const QString &senderIp);

// 6. Do Not Disturb Automatic Rules
struct DndAutoRules {
    bool onScreenShare = true;
    bool onGaming = true;
    bool onFullscreenVideo = true;
    bool onPresentation = true;
};

struct DndActivityContext {
    bool screenSharing = false;
    bool gamingActive = false;
    bool fullscreenVideo = false;
    bool presentationMode = false;
};

void saveDndAutoRules(const DndAutoRules &rules);
DndAutoRules loadDndAutoRules();
bool shouldAutoEnableDnd(const DndAutoRules &rules, const DndActivityContext &ctx);

// 7. Clipboard History Sync (Nextcloud/WebDAV or KDE Connect) + Image & HTML Pinning in Win+V
enum class ClipboardItemKind { Text = 0, Html = 1, Image = 2 };

struct ClipboardProItem {
    QString id;
    ClipboardItemKind kind = ClipboardItemKind::Text;
    QString textOrHtml;
    QString imagePath;
    bool pinned = false;
};

class ClipboardProStore {
public:
    static void addItem(const ClipboardProItem &item);
    static void setPinned(const QString &id, bool pinned);
    static QList<ClipboardProItem> items();
    static void clearUnpinned();
    static void clearAllForTests();
    static void setSyncBackend(const QString &backend, const QString &endpointUrl = QString()); // "off", "webdav", "kdeconnect"
    static QString syncBackend();
    static QString syncEndpointUrl();
};

} // namespace SettingsPro
