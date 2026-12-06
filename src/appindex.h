#pragma once
#include <QString>
#include <QStringList>
#include <QList>
#include <QIcon>

struct DesktopAppEntry {
    QString name;
    QString comment;
    QString execCmd;
    QString iconName;
    QString categories;
    QString desktopFile;
};

struct SystemActionEntry {
    QString id;
    QString title;
    QString subtitle;
    QString keywords;
};

namespace AppIndex {

// Scans all system, user & Flatpak .desktop files (cached, sorted A-Z)
QList<DesktopAppEntry> allApps(bool forceRefresh = false);
QList<DesktopAppEntry> searchApps(const QString &query, int maxResults = 8);
QIcon iconForApp(const DesktopAppEntry &app, int size = 24);
void launchApp(const DesktopAppEntry &app);

// Parses freedesktop ~/.local/share/recently-used.xbel for real recent documents
QStringList recentFiles(int maxResults = 8);

// Fast in-memory file index across user folders (Documents, Downloads, Desktop, Pictures, Music, Videos)
void refreshFileIndex();
QStringList searchFiles(const QString &query, int maxResults = 6);

// Natural Dutch/English system actions ("donkere modus", "bluetooth", "vergrootglas", etc.)
QList<SystemActionEntry> matchSystemActions(const QString &query, int maxResults = 3);

} // namespace AppIndex
