#pragma once
#include <QString>
#include <QStringList>
#include <QList>
#include <QIcon>
#include <functional>

struct DesktopAppEntry {
    QString name;
    QString comment;
    QString execCmd;
    QString iconName;
    QString categories;
    QString desktopFile;
    QString workingDir;    // Path=
    bool terminal = false; // Terminal=true
    QString startupWmClass; // StartupWMClass=
    QStringList mimeTypes;  // MimeType=
    QString rawExec;        // Exec= with its field codes (%f, %U)
};

struct SystemActionEntry {
    QString id;
    QString title;
    QString subtitle;
    QString keywords;
};

struct DesktopActionEntry {
    QString id;
    QString name;
    QString execCmd;
};

// One row of the unified search results model (shared by Start search and the taskbar search)
struct UnifiedSearchHit {
    enum Kind { Instant, BuiltinApp, InstalledApp, SystemAction, Plugin, FullTextFile, File, Web };
    Kind kind = BuiltinApp;
    QString title;
    QString subtitle;
    QString id;      // Instant: copy value, BuiltinApp: app id, SystemAction: action id, File: path, Web: url
    QString detail;  // Longer preview text (snippet, path, description)
    DesktopAppEntry app;               // InstalledApp only
    std::function<void()> activate;    // Plugin only
};

struct BuiltinAppEntry {
    QString id;
    QString name;
    QString category;
    QString keywords;
};

namespace AppIndex {

// Scans all system, user & Flatpak .desktop files (cached, sorted A-Z)
QList<DesktopAppEntry> allApps(bool forceRefresh = false);
// Scans the given applications directories, highest priority first: the first file with a
// given name wins, so a user override (also Hidden=true) shadows the system entry
QList<DesktopAppEntry> scanApplicationDirs(const QStringList &dirs);
QList<DesktopAppEntry> searchApps(const QString &query, int maxResults = 8);
QIcon iconForApp(const DesktopAppEntry &app, int size = 24);
void launchApp(const DesktopAppEntry &app);
// Program + arguments that launchApp() starts (Terminal=true entries run inside a terminal)
QStringList launchCommand(const DesktopAppEntry &app);
// The same with files: %f %F %u %U become the path, or the paths come last without such a code
QStringList launchCommand(const DesktopAppEntry &app, const QStringList &files);
void launchApp(const DesktopAppEntry &app, const QStringList &files);
// Apps that say they open this type (also through its parent types), best match first
QList<DesktopAppEntry> appsForMimeType(const QString &mimeType, const QList<DesktopAppEntry> &apps);

// Pins on Start and the taskbar: built-in apps by their id ("notepad"), installed apps by
// "desktop:<file name>" ("desktop:firefox-esr.desktop")
QString pinIdForApp(const DesktopAppEntry &app);
bool isInstalledAppId(const QString &pinId);
// Entry without a desktopFile when the app is not installed (any more)
DesktopAppEntry appForPinId(const QString &pinId);
QString nameForPinId(const QString &pinId);
QIcon iconForPinId(const QString &pinId, int size);
// Does a window with this WM_CLASS belong to the app? (StartupWMClass, file name or program)
bool matchesWmClass(const DesktopAppEntry &app, const QString &wmClass);
DesktopAppEntry appForWmClass(const QString &wmClass);

// Parses [Desktop Action ...] Jump List entries from a .desktop file
QList<DesktopActionEntry> parseDesktopActions(const QString &desktopContent);
QList<DesktopActionEntry> desktopActionsForFile(const QString &desktopPath);

// Parses freedesktop ~/.local/share/recently-used.xbel for real recent documents
QStringList recentFiles(int maxResults = 8);

// Fast in-memory file index across user folders (Documents, Downloads, Desktop, Pictures, Music, Videos)
void refreshFileIndex();
// Files and folders (one level deep) below the roots; every root has its own cap
QStringList collectIndexFiles(const QStringList &roots, int perRootCap);
QStringList searchFiles(const QString &query, int maxResults = 6);

// Full-text background file indexer (.pdf, .docx, .odt, .md, .txt, source code) with battery pause
struct FullTextHit {
    QString filePath;
    QString snippet;
};
bool isOnBatteryPower();
void indexDirectoryFullText(const QString &rootDir, bool respectBattery = true);
QList<FullTextHit> searchFullText(const QString &query, int maxResults = 6);

// Natural Dutch/English system actions ("donkere modus", "bluetooth", "vergrootglas", etc.)
QList<SystemActionEntry> matchSystemActions(const QString &query, int maxResults = 3);

// Instant arithmetic, unit conversion, currency rates ("100 USD in EUR") & dictionary definitions
QString evaluateQuickMath(const QString &query);
QString evaluateCurrency(const QString &query);
QString lookupDictionary(const QString &query);

// Built-in Arento apps (ids understood by Desktop::launchPinnedApp)
QList<BuiltinAppEntry> builtinApps();

// Instant answer card: currency, dictionary, unit conversion, then full arithmetic (25*48 = 1200)
bool evaluateInstantAnswer(const QString &query, QString &outTitle, QString &outAnswer);

// Unified search results model: best match first. Order: instant answer, built-in apps,
// installed .desktop/Flatpak apps, system actions, plug-in providers, full-text hits,
// indexed files and finally a web search row.
QList<UnifiedSearchHit> unifiedSearch(const QString &query);

} // namespace AppIndex
