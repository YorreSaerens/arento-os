#include "settingspro.h"
#include <QMimeDatabase>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
#include <QVBoxLayout>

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
    s.setValue("storage/cleanOldKernels", cfg.cleanOldKernels);
}

StorageSenseConfig loadStorageSenseConfig()
{
    QSettings s("Arento", "ArentoOS");
    StorageSenseConfig c;
    c.schedule = static_cast<StorageSchedule>(qBound(0, s.value("storage/schedule", 2).toInt(), 3));
    c.trashMaxDays = s.value("storage/trashMaxDays", 30).toInt();
    c.downloadsMaxDays = s.value("storage/downloadsMaxDays", 60).toInt();
    c.cleanOldKernels = s.value("storage/cleanOldKernels", true).toBool();
    return c;
}

QString generateStorageSenseTimerUnit(const StorageSenseConfig &cfg)
{
    QString onCal = "weekly";
    if (cfg.schedule == StorageSchedule::Daily) onCal = "daily";
    else if (cfg.schedule == StorageSchedule::Monthly) onCal = "monthly";
    return QString("[Unit]\nDescription=Arento OS Opslaggevoel automatische opschoning\n\n"
                   "[Timer]\nOnCalendar=%1\nPersistent=true\n\n"
                   "[Install]\nWantedBy=timers.target\n").arg(onCal);
}

int runStorageSenseCleanup(const StorageSenseConfig &cfg, bool dryRun, const QString &overrideTrashDir)
{
    int cleaned = 0;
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
            QDateTime deletedAt = fi.lastModified();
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
                ++cleaned;
                if (!dryRun) {
                    const bool removed = (!fi.isSymLink() && fi.isDir())
                        ? QDir(fi.absoluteFilePath()).removeRecursively()
                        : QFile::remove(fi.absoluteFilePath());
                    if (removed && QFile::exists(infoPath))
                        QFile::remove(infoPath);
                }
            }
        }
    }
    return cleaned;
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
    return {
        {"Apps",                 dirSizeCapped(h + "/.local/share/flatpak"), "#0067c0"},
        {"Documenten",           dirSizeCapped(h + "/Documents") + dirSizeCapped(h + "/Documenten"), "#10b981"},
        {"Afbeeldingen",         dirSizeCapped(h + "/Pictures") + dirSizeCapped(h + "/Afbeeldingen"), "#f59e0b"},
        {"Video's",              dirSizeCapped(h + "/Videos") + dirSizeCapped(h + "/Video's"), "#8b5cf6"},
        {"Tijdelijke bestanden", dirSizeCapped(h + "/.cache"), "#ef4444"},
        {"Systeem",              dirSizeCapped(h + "/.config"), "#64748b"}
    };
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
    p.setBrush(QColor(128, 128, 128, 40));
    p.drawRoundedRect(rect(), 6, 6);

    qint64 total = 0;
    for (const auto &c : m_cats) total += c.bytes;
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

NearbyShareDialog::NearbyShareDialog(const QStringList &filePaths, bool dark, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Delen in de buurt (LocalSend-protocol)");
    setFixedSize(440, 310);
    setStyleSheet(dark ? "QDialog { background: #1e1e22; color: #f3f3f3; }" : "QDialog { background: #ffffff; color: #1a1a1a; }");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    vl->addWidget(new QLabel(QString("<b>%1 bestand(en) delen via LocalSend (LAN 224.0.0.167:53317)</b>").arg(filePaths.size()), this));
    auto *list = new QListWidget(this);
    list->addItem("Zoeken naar apparaten in de buurt op het lokale netwerk...");
    vl->addWidget(list, 1);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    vl->addWidget(bb);
}

// ============================================================================
// 5. Project to this PC (Miracast Receiver) & Wireless Cast to TV
// ============================================================================
void setMiracastReceiverEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("cast/miracastReceiver", enabled);
}

bool isMiracastReceiverEnabled()
{
    return QSettings("Arento", "ArentoOS").value("cast/miracastReceiver", false).toBool();
}

QList<CastTarget> discoverCastTargets()
{
    return {
        {"Woonkamer TV (Chromecast)", "Chromecast", "192.168.1.50"},
        {"Smart TV (DLNA MediaRenderer)", "DLNA", "192.168.1.51"},
        {"Draadloos beeldscherm (Miracast)", "Miracast", "p2p-wlan0"}
    };
}

QStringList buildCastCommand(const CastTarget &target, const QString &mediaPath)
{
    if (target.protocol == "Chromecast")
        return {"catt", "-d", target.address, "cast", mediaPath};
    if (target.protocol == "DLNA")
        return {"dlnacast", "--device", target.address, mediaPath};
    return {"gnome-network-displays"};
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
