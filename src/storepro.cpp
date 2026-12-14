#include "storepro.h"
#include <QUrl>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QXmlStreamReader>

namespace StorePro {

// 1. PackageTransferManager
PackageTransferManager &PackageTransferManager::instance()
{
    static PackageTransferManager inst;
    return inst;
}

void PackageTransferManager::startJob(const QString &pkgId, const QString &backend)
{
    m_jobs.insert(pkgId, PackageTransferJob{pkgId, backend, 0, 0.0, false, false});
}

void PackageTransferManager::updateProgress(const QString &pkgId, int percent, double speedMbSec)
{
    if (!m_jobs.contains(pkgId)) return;
    auto &j = m_jobs[pkgId];
    j.percent = qBound(0, percent, 100);
    j.speedMbPerSec = qMax(0.0, speedMbSec);
}

void PackageTransferManager::setPaused(const QString &pkgId, bool paused)
{
    if (m_jobs.contains(pkgId)) m_jobs[pkgId].paused = paused;
}

void PackageTransferManager::cancelJob(const QString &pkgId)
{
    if (m_jobs.contains(pkgId)) m_jobs[pkgId].cancelled = true;
}

PackageTransferJob PackageTransferManager::job(const QString &pkgId) const
{
    return m_jobs.value(pkgId);
}

void PackageTransferManager::clearForTests()
{
    m_jobs.clear();
}

// 2. AppStream XML Catalog Parser
QList<AppStreamComponent> parseAppStreamXml(const QByteArray &xmlData)
{
    QList<AppStreamComponent> out;
    QXmlStreamReader xr(xmlData);
    AppStreamComponent cur;
    bool inComp = false;
    while (!xr.atEnd()) {
        xr.readNext();
        if (xr.isStartElement()) {
            const QString tag = xr.name().toString();
            if (tag == "component") {
                cur = AppStreamComponent{};
                inComp = true;
            } else if (inComp && tag == "id") {
                cur.id = xr.readElementText().trimmed();
            } else if (inComp && tag == "name" && cur.name.isEmpty()) {
                cur.name = xr.readElementText().trimmed();
            } else if (inComp && tag == "summary" && cur.summary.isEmpty()) {
                cur.summary = xr.readElementText().trimmed();
            } else if (inComp && tag == "category") {
                cur.categories << xr.readElementText().trimmed();
            } else if (inComp && tag == "url" && xr.attributes().value("type") == QStringLiteral("donation")) {
                cur.donationUrl = xr.readElementText().trimmed();
            } else if (inComp && tag == "content_attribute") {
                const QString val = xr.readElementText().trimmed();
                if (val == "intense" || (val == "moderate" && cur.oarsRating != "intense") ||
                    (val == "mild" && cur.oarsRating.isEmpty()))
                    cur.oarsRating = val;
            }
        } else if (xr.isEndElement() && xr.name() == QStringLiteral("component") && inComp) {
            if (!cur.id.isEmpty()) out << cur;
            inComp = false;
        }
    }
    return out;
}

QList<AppStreamComponent> filterByCategory(const QList<AppStreamComponent> &all, const QString &category)
{
    QList<AppStreamComponent> out;
    for (const auto &c : all) {
        if (c.categories.contains(category, Qt::CaseInsensitive)) out << c;
    }
    return out;
}

// 3. ODRS Ratings & Reviews
QList<OdrsReview> parseOdrsReviewsJson(const QByteArray &json)
{
    QList<OdrsReview> out;
    const auto doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) return out;
    for (const auto &v : doc.array()) {
        const auto o = v.toObject();
        OdrsReview r;
        r.userDisplay = o.value("user_display").toString("Anoniem");
        const int raw = o.value("rating").toInt(100);
        r.ratingStars = qBound(1, qRound(raw / 20.0), 5);
        r.summary = o.value("summary").toString();
        r.description = o.value("description").toString();
        out << r;
    }
    return out;
}

QByteArray buildOdrsSubmitJson(const QString &appId, int stars, const QString &summary, const QString &description)
{
    QJsonObject o;
    o["app_id"] = appId;
    o["rating"] = qBound(1, stars, 5) * 20;
    o["summary"] = summary;
    o["description"] = description;
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

// 4. Native APT Progress & .deb / .AppImage Wizard
int parseAptStatusFdPercent(const QString &statusLine)
{
    // APT status-fd format: pmstatus:pkg:42.50:Unpacking...
    const QStringList parts = statusLine.split(':');
    if (parts.size() >= 3)
        return qBound(0, qRound(parts[2].toDouble()), 100);
    return -1;
}

bool isValidFlatpakId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("\\A[A-Za-z0-9_][A-Za-z0-9_.\\-]{1,254}\\z"));
    return re.match(id).hasMatch();
}

QStringList buildDebInstallCommand(const QString &debFilePath)
{
    // The path is passed through exactly: surrounding whitespace is part of a Linux file name
    QString safePath = debFilePath;
    if (!safePath.isEmpty() && !safePath.startsWith('/') && !safePath.startsWith("./") && !safePath.startsWith("../"))
        safePath.prepend(QStringLiteral("./"));
    return {"pkexec", "apt-get", "install", "-y", "--fix-broken", "--", safePath};
}

namespace {
QString stripDesktopCtrl(QString s)
{
    s.remove(QRegularExpression(QStringLiteral("[\\r\\n\\x00]")));
    return s;
}
QString escapeDesktopExecArg(QString s)
{
    s = stripDesktopCtrl(s);
    s.replace('\\', "\\\\").replace('"', "\\\"").replace('$', "\\$").replace('`', "\\`").replace('%', "%%");
    return s;
}
} // namespace

QString generateAppImageDesktopEntry(const QString &appName, const QString &appImagePath, const QString &iconPath)
{
    return QString("[Desktop Entry]\nType=Application\nName=%1\nExec=\"%2\" %U\nIcon=%3\nTerminal=false\nCategories=Utility;\n")
        .arg(stripDesktopCtrl(appName), escapeDesktopExecArg(appImagePath), stripDesktopCtrl(iconPath));
}

// 5. Background Update Service
QString formatUpdateNotificationBody(const QList<PendingAppUpdate> &updates)
{
    if (updates.isEmpty()) return "Alle apps zijn up-to-date.";
    bool needRestart = false;
    QStringList names;
    for (const auto &u : updates) {
        names << QString("%1 (%2)").arg(u.displayName, u.newVersion);
        if (u.requiresAppRestart) needRestart = true;
    }
    return needRestart
        ? QString("Herstart app om bij te werken: %1").arg(names.join(", "))
        : QString("Updates geïnstalleerd: %1").arg(names.join(", "));
}

// 6. OARS Age Rating & Parental Control
int oarsMinimumAge(const QString &oarsIntensity)
{
    const QString s = oarsIntensity.trimmed().toLower();
    if (s == "intense") return 18;
    if (s == "moderate") return 16;
    if (s == "mild") return 12;
    return 0;
}

bool isAppBlockedForChild(const QString &oarsIntensity, int childAge)
{
    return childAge < oarsMinimumAge(oarsIntensity);
}

// 7. PWA Installer
QString generatePwaDesktopEntry(const QString &appName, const QString &url, const QString &iconPath, const QString &browserCmd)
{
    const QUrl parsed(url.trimmed());
    const QString scheme = parsed.scheme().toLower();
    if (!parsed.isValid() || (scheme != QLatin1String("https") && scheme != QLatin1String("http")))
        return {};
    const QString safeName = stripDesktopCtrl(appName);
    const QString safeBrowser = escapeDesktopExecArg(browserCmd);
    const QString safeUrl = escapeDesktopExecArg(parsed.toString(QUrl::FullyEncoded));
    const QString safeClass = escapeDesktopExecArg(safeName);
    return QString("[Desktop Entry]\nType=Application\nName=%1\nExec=\"%2\" \"--app=%3\" \"--class=%4\"\nIcon=%5\nTerminal=false\nCategories=Network;WebBrowser;\n")
        .arg(safeName, safeBrowser, safeUrl, safeClass, stripDesktopCtrl(iconPath));
}

// 8. Arento Flatpak Remote
QStringList buildArentoFlatpakRemoteAddCommand()
{
    return {"flatpak", "remote-add", "--if-not-exists", "--user",
            "arento-os", "https://repo.arento-os.org/flatpak/arento.flatpakrepo"};
}

} // namespace StorePro
