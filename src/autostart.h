#pragma once
#include <QList>
#include <QString>
#include <QStringList>

// Opstart-apps: the freedesktop.org autostart entries (~/.config/autostart and /etc/xdg/autostart).
// The Arento session starts plain Openbox or labwc, so nobody else runs them.
namespace Autostart {

struct Entry {
    QString id;         // file name, e.g. "syncthing.desktop"
    QString name;
    QString exec;       // without field codes
    QString tryExec;
    QString workingDir;
    QString condition;  // AutostartCondition=
    QStringList onlyShowIn;
    QStringList notShowIn;
    bool terminal = false;
    bool enabled = true;
};

Entry parse(const QString &id, const QString &content);
// OnlyShowIn / NotShowIn for one of the names in XDG_CURRENT_DESKTOP ("Arento", "Arento:GNOME")
bool appliesTo(const Entry &entry, const QStringList &desktops);

// Highest priority first: the user's own directory, then the system ones
QStringList directories();
// Entries meant for this desktop, on or off. A file in an earlier directory replaces the one with
// the same name in a later directory. System entries for parts the shell has itself (network and
// Bluetooth tray icon, compositor, notifications, screen lock) are left out.
QList<Entry> entries(const QStringList &dirs, const QStringList &desktops);
QList<Entry> entries();

// The same file switched on or off; the other keys and groups are kept
QString withEnabled(const QString &content, const QString &name, bool enabled);
// Writes the choice to the user's own directory (dirs.first()); system files are never changed
bool setEnabled(const QString &id, bool enabled, const QStringList &dirs = directories());

// Starts everything that is switched on, once per login: a shell that comes back after a crash
// does not start it a second time. Does nothing outside an Arento session.
void startForSession();

} // namespace Autostart
