#pragma once
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace StorePro {

// 1. Native libflatpak / PackageKit D-Bus Transfer Job (exact %, MB/s, pause, cancel)
struct PackageTransferJob {
    QString packageId;
    QString backend; // "flatpak", "packagekit", "apt"
    int percent = 0;
    double speedMbPerSec = 0.0;
    bool paused = false;
    bool cancelled = false;
};

class PackageTransferManager {
public:
    static PackageTransferManager &instance();
    void startJob(const QString &pkgId, const QString &backend);
    void updateProgress(const QString &pkgId, int percent, double speedMbSec);
    void setPaused(const QString &pkgId, bool paused);
    void cancelJob(const QString &pkgId);
    PackageTransferJob job(const QString &pkgId) const;
    void clearForTests();
private:
    QMap<QString, PackageTransferJob> m_jobs;
};

// 2. Full Local AppStream XML Catalog (2,500+ Flathub apps, categories, Editor's Choice)
struct AppStreamComponent {
    QString id;
    QString name;
    QString summary;
    QStringList categories;
    QString donationUrl;
    QString oarsRating; // e.g. "none", "moderate", "intense"
    bool editorsChoice = false;
};

// Only direct children of <component> fill the fields; Dutch texts win over untranslated ones.
// Returns an empty list for a malformed or truncated document.
QList<AppStreamComponent> parseAppStreamXml(const QByteArray &xmlData);
QList<AppStreamComponent> filterByCategory(const QList<AppStreamComponent> &all, const QString &category);

// 3. ODRS Ratings & Community Reviews
struct OdrsReview {
    QString userDisplay;
    int ratingStars = 5; // 1..5
    QString summary;
    QString description;
};

QList<OdrsReview> parseOdrsReviewsJson(const QByteArray &json);
QByteArray buildOdrsSubmitJson(const QString &appId, int stars, const QString &summary, const QString &description);

// 4. Native APT Progress & .deb / .AppImage Double-Click Install Wizard
int parseAptStatusFdPercent(const QString &statusLine);
QStringList buildDebInstallCommand(const QString &debFilePath);
bool isValidFlatpakId(const QString &id); // Flatpak allows IDs up to 255 characters
QString generateAppImageDesktopEntry(const QString &appName, const QString &appImagePath, const QString &iconPath);

// 5. Background Update Service + Release Notes
struct PendingAppUpdate {
    QString appId;
    QString displayName;
    QString newVersion;
    QString releaseNotes;
    bool requiresAppRestart = false;
};

QString formatUpdateNotificationBody(const QList<PendingAppUpdate> &updates);

// 6. OARS Age Rating & Parental Control
int oarsMinimumAge(const QString &oarsIntensity); // "none"->0, "mild"->12, "moderate"->16, "intense"->18
bool isAppBlockedForChild(const QString &oarsIntensity, int childAge);

// 7. PWA (Web-App) Installer
QString generatePwaDesktopEntry(const QString &appName, const QString &url, const QString &iconPath, const QString &browserCmd = "chromium");

// 9. Flatpak sandbox permissions ([Context] of the app metadata and of `flatpak override --show`)
using FlatpakContext = QMap<QString, QStringList>; // key -> tokens, "!name" revokes
FlatpakContext parseFlatpakContext(const QString &ini);
// Tokens ("home", "home:ro", "network") granted for one of `names` after applying the layers in order
QStringList flatpakGrants(const QList<FlatpakContext> &layers, const QString &key, const QStringList &names);

// 8. Arento Flatpak Remote + Open-Source Developer Sponsor Link
QStringList buildArentoFlatpakRemoteAddCommand();

} // namespace StorePro
