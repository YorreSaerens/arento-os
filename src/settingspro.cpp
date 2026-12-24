#include "settingspro.h"
#include <QStorageInfo>
#include <QPainterPath>
#include <QMimeDatabase>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>

namespace SettingsPro {

// ============================================================================
// 1. Default Apps per File Extension & URI Protocol
// ============================================================================
QString mimeTypeForDefaultAppKey(const QString &key)
{
    if (key.endsWith(':') && key.size() > 1)
        return QStringLiteral("x-scheme-handler/") + key.left(key.size() - 1);
    if (key.startsWith('.') && key.size() > 1) {
        const QString mime = QMimeDatabase().mimeTypeForFile("file" + key, QMimeDatabase::MatchExtension).name();
        return mime == QLatin1String("application/octet-stream") ? QString() : mime;
    }
    return QString();
}

QList<DefaultAppMapping> listDefaultAppMappings()
{
    static const QList<DefaultAppMapping> defaults = {
        {".pdf",   "application/pdf",         "org.gnome.Evince.desktop",          "PDF-documenten"},
        {".png",   "image/png",               "arento-photos.desktop",             "PNG-afbeeldingen"},
        {".jpg",   "image/jpeg",              "arento-photos.desktop",             "JPEG-afbeeldingen"},
        {".mp4",   "video/mp4",               "org.videolan.VLC.desktop",          "MP4-video's"},
        {".mkv",   "video/x-matroska",        "org.videolan.VLC.desktop",          "MKV-video's"},
        {".mp3",   "audio/mpeg",              "org.videolan.VLC.desktop",          "MP3-audio"},
        {".txt",   "text/plain",              "arento-notepad.desktop",            "Tekstbestanden"},
        {".code",  "text/x-c++src",           "com.vscodium.codium.desktop",       "Broncodebestanden"},
        {".docx",  "application/vnd.openxmlformats-officedocument.wordprocessingml.document",
                   "org.onlyoffice.desktopeditors.desktop",                        "Word-documenten"},
        {"https:", "x-scheme-handler/https",  "app.zen_browser.zen.desktop",       "Webkoppelingen (HTTPS)"},
        {"http:",  "x-scheme-handler/http",   "app.zen_browser.zen.desktop",       "Webkoppelingen (HTTP)"},
        {"mailto:","x-scheme-handler/mailto", "arento-mail.desktop",               "E-mailkoppelingen"},
        {"magnet:","x-scheme-handler/magnet", "org.qbittorrent.qBittorrent.desktop","Torrent Magnet-links"},
        {"steam:", "x-scheme-handler/steam",  "com.valvesoftware.Steam.desktop",   "Steam-protocol"}
    };
    QSettings s("Arento", "ArentoOS");
    const QVariantMap overrides = s.value("apps/defaultMappingsMap").toMap();
    QList<DefaultAppMapping> out;
    for (auto m : defaults) {
        if (overrides.contains(m.key))
            m.desktopId = overrides.value(m.key).toString();
        out << m;
    }
    // Keys chosen by the user that are not in the built-in list (".webp", "irc:") stay listed
    for (auto it = overrides.constBegin(); it != overrides.constEnd(); ++it) {
        bool known = false;
        for (const auto &m : out)
            known = known || m.key == it.key();
        if (known)
            continue;
        DefaultAppMapping m;
        m.key = it.key();
        m.mimeType = mimeTypeForDefaultAppKey(it.key());
        m.desktopId = it.value().toString();
        m.description = it.key();
        if (!m.mimeType.isEmpty())
            out << m;
    }
    return out;
}

QList<DefaultAppMapping> searchDefaultAppMappings(const QString &query)
{
    const QString q = query.trimmed();
    const auto all = listDefaultAppMappings();
    if (q.isEmpty()) return all;
    QList<DefaultAppMapping> out;
    for (const auto &m : all) {
        if (m.key.contains(q, Qt::CaseInsensitive) ||
            m.description.contains(q, Qt::CaseInsensitive) ||
            m.desktopId.contains(q, Qt::CaseInsensitive))
            out << m;
    }
    return out;
}

QString builtinDesktopName(const QString &desktopId)
{
    static const QHash<QString, QString> names{{"arento-photos.desktop", "Foto's"}, {"arento-mediaplayer.desktop", "Mediaspeler"},
        {"arento-notepad.desktop", "Kladblok"}, {"arento-paint.desktop", "Paint"}, {"arento-mail.desktop", "Mail"}};
    return names.value(desktopId);
}

QString installedAppFor(const DefaultAppMapping &mapping, const QList<DesktopAppEntry> &installed)
{
    for (const DesktopAppEntry &app : installed)
        if (QFileInfo(app.desktopFile).fileName() == mapping.desktopId)
            return mapping.desktopId;
    if (!builtinDesktopName(mapping.desktopId).isEmpty())
        return mapping.desktopId;
    const QString type = mimeTypeForDefaultAppKey(mapping.key);
    const auto able = AppIndex::appsForMimeType(type, installed);
    if (!able.isEmpty())
        return QFileInfo(able.first().desktopFile).fileName();
    if (type.startsWith("video/") || type.startsWith("audio/"))
        return QStringLiteral("arento-mediaplayer.desktop");
    return type.startsWith("text/") ? QStringLiteral("arento-notepad.desktop") : QString();
}

void setDefaultAppForKey(const QString &key, const QString &desktopId)
{
    if (key.isEmpty() || desktopId.isEmpty()) return;
    QSettings s("Arento", "ArentoOS");
    QVariantMap overrides = s.value("apps/defaultMappingsMap").toMap();
    overrides.insert(key, desktopId);
    s.setValue("apps/defaultMappingsMap", overrides);

    for (const auto &m : listDefaultAppMappings()) {
        if (m.key == key && !QStandardPaths::findExecutable("xdg-mime").isEmpty()) {
            QProcess::startDetached("xdg-mime", {"default", desktopId, m.mimeType});
            break;
        }
    }
}

QString defaultAppForKey(const QString &key)
{
    for (const auto &m : listDefaultAppMappings()) {
        if (m.key == key) return m.desktopId;
    }
    return {};
}

// ============================================================================
// 2. Automatic Storage Sense Schedule
// ============================================================================
void saveStorageSenseConfig(const StorageSenseConfig &cfg)
{
    QSettings s("Arento", "ArentoOS");
    s.setValue("storage/schedule", static_cast<int>(cfg.schedule));
    s.setValue("storage/trashMaxDays", cfg.trashMaxDays);
    s.setValue("storage/downloadsMaxDays", cfg.downloadsMaxDays);
}

StorageSenseConfig loadStorageSenseConfig()
{
    QSettings s("Arento", "ArentoOS");
    StorageSenseConfig c;
    c.schedule = static_cast<StorageSchedule>(qBound(0, s.value("storage/schedule", static_cast<int>(c.schedule)).toInt(), 3));
    c.trashMaxDays = s.value("storage/trashMaxDays", c.trashMaxDays).toInt();
    c.downloadsMaxDays = s.value("storage/downloadsMaxDays", c.downloadsMaxDays).toInt();
    return c;
}

int storageScheduleDays(StorageSchedule schedule)
{
    switch (schedule) {
    case StorageSchedule::Off:     return 0;
    case StorageSchedule::Daily:   return 1;
    case StorageSchedule::Weekly:  return 7;
    case StorageSchedule::Monthly: return 30;
    }
    return 0;
}

bool isUnusedDownload(const QDateTime &modified, const QDateTime &changed, const QDateTime &read, const QDateTime &cutoff)
{
    // A download can carry the old modification time of the server: the other two times count as well
    return modified.isValid() && modified <= cutoff && changed.isValid() && changed <= cutoff
           && (!read.isValid() || read <= cutoff);
}

StorageSenseResult runStorageSenseCleanup(const StorageSenseConfig &cfg, bool dryRun, const QString &overrideTrashDir)
{
    StorageSenseResult result;
    const QDateTime now = QDateTime::currentDateTime();
    const QString trashDir = overrideTrashDir.isEmpty()
        ? (QDir::homePath() + "/.local/share/Trash/files")
        : overrideTrashDir;
    const QString trashInfoDir = overrideTrashDir.isEmpty()
        ? (QDir::homePath() + "/.local/share/Trash/info")
        : QDir(overrideTrashDir + "/../info").absolutePath();
    if (cfg.trashMaxDays > 0 && QDir(trashDir).exists()) {
        const QDateTime cutoff = now.addDays(-cfg.trashMaxDays);
        for (const QFileInfo &fi : QDir(trashDir).entryInfoList(
                 QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
            // Prefer Freedesktop Trash DeletionDate from .trashinfo over file mtime so
            // recently trashed older files are never permanently deleted early.
            // Without that file the change time (set when it was moved here) guards against the same.
            QDateTime deletedAt = qMax(fi.lastModified(), fi.metadataChangeTime());
            const QString infoPath = QDir(trashInfoDir).filePath(fi.fileName() + ".trashinfo");
            QFile infoF(infoPath);
            if (infoF.open(QIODevice::ReadOnly | QIODevice::Text)) {
                while (!infoF.atEnd()) {
                    const QString ln = QString::fromUtf8(infoF.readLine()).trimmed();
                    if (ln.startsWith("DeletionDate=")) {
                        const QDateTime parsed = QDateTime::fromString(ln.mid(13).trimmed(), Qt::ISODate);
                        if (parsed.isValid())
                            deletedAt = parsed;
                        break;
                    }
                }
            }
            if (deletedAt <= cutoff) {
                if (dryRun) {
                    ++result.trashDeleted;
                } else {
                    const bool removed = (!fi.isSymLink() && fi.isDir())
                        ? QDir(fi.absoluteFilePath()).removeRecursively()
                        : QFile::remove(fi.absoluteFilePath());
                    if (removed)
                        ++result.trashDeleted;
                    if (removed && QFile::exists(infoPath))
                        QFile::remove(infoPath);
                }
            }
        }
    }
    // After the Prullenbak, so that a download always stays there for the whole period first.
    // Only loose files: the dates of a folder say nothing about the use of its contents.
    const QString downloads = overrideTrashDir.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : QString();
    // Without a Downloads folder of its own the location can be the home folder itself
    if (cfg.downloadsMaxDays > 0 && !downloads.isEmpty() && QDir(downloads) != QDir::home()) {
        const QDateTime cutoff = now.addDays(-cfg.downloadsMaxDays);
        for (const QFileInfo &fi : QDir(downloads).entryInfoList(QDir::Files | QDir::NoSymLinks)) {
            if (!isUnusedDownload(fi.lastModified(), fi.metadataChangeTime(), fi.lastRead(), cutoff))
                continue;
            if (dryRun || QFile::moveToTrash(fi.absoluteFilePath()))
                ++result.downloadsTrashed;
        }
    }
    return result;
}

// ============================================================================
// 3. Disk Usage by Category
// ============================================================================
// Large safety limit only (a runaway symlink farm); real home folders are measured in full
static qint64 dirSizeCapped(const QString &path, int maxFiles = 2000000)
{
    if (path.isEmpty() || !QDir(path).exists()) return 0;
    qint64 total = 0;
    int cnt = 0;
    QDirIterator it(path, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext() && cnt < maxFiles) {
        it.next();
        total += it.fileInfo().size();
        ++cnt;
    }
    return total;
}

QList<DiskCategoryUsage> scanDiskUsageByCategory(const QString &homeDir)
{
    const QString h = homeDir.isEmpty() ? QDir::homePath() : homeDir;
    QList<DiskCategoryUsage> list{
        {"Apps",                 dirSizeCapped(h + "/.local/share/flatpak"), "#0067c0"},
        {"Documenten",           dirSizeCapped(h + "/Documents") + dirSizeCapped(h + "/Documenten"), "#10b981"},
        {"Afbeeldingen",         dirSizeCapped(h + "/Pictures") + dirSizeCapped(h + "/Afbeeldingen"), "#f59e0b"},
        {"Video's",              dirSizeCapped(h + "/Videos") + dirSizeCapped(h + "/Video's"), "#8b5cf6"},
        {"Tijdelijke bestanden", dirSizeCapped(h + "/.cache"), "#14b8a6"},
        {"Downloads",            dirSizeCapped(h + "/Downloads"), "#db2777"}
    };
    // Everything else in use on the drive: Arento OS itself, apps for all users and other files
    qint64 found = 0;
    for (const auto &c : list) found += c.bytes;
    const QStorageInfo drive(h);
    list << DiskCategoryUsage{"Systeem en overige", qMax<qint64>(0, drive.bytesTotal() - drive.bytesFree() - found), "#64748b"};
    return list;
}

DiskCategoryBarWidget::DiskCategoryBarWidget(const QList<DiskCategoryUsage> &cats, QWidget *parent)
    : QWidget(parent), m_cats(cats)
{
    setFixedHeight(22);
}

void DiskCategoryBarWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    QPainterPath shape;
    shape.addRoundedRect(QRectF(rect()), 6, 6);
    p.setClipPath(shape);
    p.fillRect(rect(), QColor(128, 128, 128, 40)); // what stays grey is free
    qint64 total = 0;
    for (const auto &c : m_cats) total += c.bytes;
    total = qMax(total, QStorageInfo::root().bytesTotal());
    if (total <= 0) return;

    double x = 0.0;
    for (const auto &c : m_cats) {
        if (c.bytes <= 0) continue;
        const double w = qMax(4.0, (double(c.bytes) / double(total)) * width());
        p.setBrush(QColor(c.colorHex));
        p.drawRect(QRectF(x, 0, w, height()));
        x += w;
    }
}

// ============================================================================
// 4. Nearby Share (LocalSend Protocol)
// ============================================================================
QByteArray buildLocalSendMulticastAnnouncement(const QString &alias, int port)
{
    QJsonObject o;
    o["alias"] = alias.isEmpty() ? "Arento PC" : alias;
    o["version"] = "2.0";
    o["deviceModel"] = "Arento OS";
    o["deviceType"] = "desktop";
    o["fingerprint"] = "arento-localsend-v2";
    o["port"] = port;
    o["protocol"] = "https";
    o["announce"] = true;
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

NearbyPeer parseLocalSendAnnouncement(const QByteArray &jsonPayload, const QString &senderIp)
{
    NearbyPeer peer;
    peer.ip = senderIp;
    const auto doc = QJsonDocument::fromJson(jsonPayload);
    if (!doc.isObject()) return peer;
    const auto o = doc.object();
    peer.alias = o.value("alias").toString();
    peer.port = o.value("port").toInt(53317);
    peer.deviceModel = o.value("deviceModel").toString("Onbekend apparaat");
    return peer;
}

// ============================================================================
// 6. Do Not Disturb Automatic Rules
// ============================================================================
void saveDndAutoRules(const DndAutoRules &rules)
{
    QSettings s("Arento", "ArentoOS");
    s.setValue("dnd/onScreenShare", rules.onScreenShare);
    s.setValue("dnd/onGaming", rules.onGaming);
    s.setValue("dnd/onFullscreenVideo", rules.onFullscreenVideo);
    s.setValue("dnd/onPresentation", rules.onPresentation);
}

DndAutoRules loadDndAutoRules()
{
    QSettings s("Arento", "ArentoOS");
    DndAutoRules r;
    r.onScreenShare = s.value("dnd/onScreenShare", true).toBool();
    r.onGaming = s.value("dnd/onGaming", true).toBool();
    r.onFullscreenVideo = s.value("dnd/onFullscreenVideo", true).toBool();
    r.onPresentation = s.value("dnd/onPresentation", true).toBool();
    return r;
}

bool shouldAutoEnableDnd(const DndAutoRules &rules, const DndActivityContext &ctx)
{
    return (rules.onScreenShare && ctx.screenSharing) ||
           (rules.onGaming && ctx.gamingActive) ||
           (rules.onFullscreenVideo && ctx.fullscreenVideo) ||
           (rules.onPresentation && ctx.presentationMode);
}

// ============================================================================
// 7. Clipboard History Sync + Image & HTML Pinning in Win+V
// ============================================================================
static QList<ClipboardProItem> &clipItemsStore()
{
    static QList<ClipboardProItem> store;
    return store;
}

void ClipboardProStore::addItem(const ClipboardProItem &item)
{
    auto &st = clipItemsStore();
    ClipboardProItem copy = item;
    if (copy.id.isEmpty()) copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    st.prepend(copy);
    // Only unpinned items fall off the end; pinned ones stay
    if (st.size() > 50) {
        for (int i = st.size() - 1; i >= 0; --i) {
            if (!st[i].pinned) { st.removeAt(i); break; }
        }
    }
}

void ClipboardProStore::setPinned(const QString &id, bool pinned)
{
    for (auto &it : clipItemsStore()) {
        if (it.id == id) { it.pinned = pinned; return; }
    }
}

QList<ClipboardProItem> ClipboardProStore::items()
{
    return clipItemsStore();
}

void ClipboardProStore::clearUnpinned()
{
    auto &st = clipItemsStore();
    for (int i = st.size() - 1; i >= 0; --i) {
        if (!st[i].pinned) st.removeAt(i);
    }
}

void ClipboardProStore::clearAllForTests()
{
    clipItemsStore().clear();
}

void ClipboardProStore::setSyncBackend(const QString &backend, const QString &endpointUrl)
{
    QSettings s("Arento", "ArentoOS");
    s.setValue("clipboard/syncBackend", backend);
    s.setValue("clipboard/syncEndpoint", endpointUrl);
}

QString ClipboardProStore::syncBackend()
{
    return QSettings("Arento", "ArentoOS").value("clipboard/syncBackend", "off").toString();
}

QString ClipboardProStore::syncEndpointUrl()
{
    return QSettings("Arento", "ArentoOS").value("clipboard/syncEndpoint", "").toString();
}

} // namespace SettingsPro
