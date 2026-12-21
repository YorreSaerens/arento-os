#include "autostart.h"
#include "appindex.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

namespace Autostart {

namespace {

QStringList listValue(const QString &value)
{
    QStringList out;
    for (const QString &part : value.split(';', Qt::SkipEmptyParts))
        out << part.trimmed();
    return out;
}

// Parts of other desktops that Arento has itself: a second copy would show double tray icons
// or fight over the lock screen and the notifications
bool replacedByShell(const QString &id)
{
    static const QSet<QString> ids = {
        QStringLiteral("nm-applet.desktop"), QStringLiteral("blueman.desktop"),
        QStringLiteral("pasystray.desktop"), QStringLiteral("volumeicon.desktop"),
        QStringLiteral("picom.desktop"), QStringLiteral("compton.desktop"),
        QStringLiteral("notification-daemon.desktop"), QStringLiteral("xfce4-notifyd.desktop"),
        QStringLiteral("light-locker.desktop"), QStringLiteral("xscreensaver.desktop"),
        QStringLiteral("xfce4-screensaver.desktop"),
    };
    return ids.contains(id);
}

QStringList currentDesktops()
{
    return qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':', Qt::SkipEmptyParts);
}

bool conditionMet(const QString &condition)
{
    if (condition.isEmpty())
        return true;
    // "if-exists FILE" / "unless-exists FILE", relative to ~/.config. Every other kind asks for
    // another desktop's own settings.
    const QString kind = condition.section(' ', 0, 0);
    const QString file = condition.section(' ', 1).trimmed();
    const QString path = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)).filePath(file);
    if (kind == QLatin1String("if-exists"))
        return !file.isEmpty() && QFileInfo::exists(path);
    if (kind == QLatin1String("unless-exists"))
        return file.isEmpty() || !QFileInfo::exists(path);
    return false;
}

bool canStart(const Entry &e)
{
    if (!e.enabled || e.exec.isEmpty() || !conditionMet(e.condition))
        return false;
    if (e.tryExec.isEmpty())
        return true;
    return QDir::isAbsolutePath(e.tryExec) ? QFileInfo(e.tryExec).isExecutable()
                                           : !QStandardPaths::findExecutable(e.tryExec).isEmpty();
}

// True for the first shell process of this login. The runtime directory is emptied at logout.
bool claimSession()
{
    const QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty())
        return true;
    QString session = qEnvironmentVariable("XDG_SESSION_ID");
    session.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9]")));
    QFile marker(QDir(dir).filePath(QStringLiteral("arento-autostart-") + session));
    return marker.open(QIODevice::WriteOnly | QIODevice::NewOnly) || !marker.exists();
}

} // namespace

Entry parse(const QString &id, const QString &content)
{
    Entry e;
    e.id = id;
    bool inEntry = false;
    for (const QString &line : content.split('\n')) {
        const QString t = line.trimmed();
        if (t.startsWith('[')) {
            inEntry = t == QLatin1String("[Desktop Entry]");
            continue;
        }
        const qsizetype eq = t.indexOf('=');
        if (!inEntry || eq <= 0 || t.startsWith('#'))
            continue;
        const QString key = t.left(eq).trimmed();
        const QString value = t.mid(eq + 1).trimmed();
        if (key == QLatin1String("Name")) {
            e.name = value;
        } else if (key == QLatin1String("Exec")) {
            static const QRegularExpression fieldCode(QStringLiteral("%[a-zA-Z]"));
            e.exec = value;
            e.exec.remove(fieldCode);
            e.exec.replace(QLatin1String("%%"), QLatin1String("%"));
            e.exec = e.exec.trimmed();
        } else if (key == QLatin1String("TryExec")) {
            e.tryExec = value;
        } else if (key == QLatin1String("Path")) {
            e.workingDir = value;
        } else if (key == QLatin1String("AutostartCondition")) {
            e.condition = value;
        } else if (key == QLatin1String("OnlyShowIn")) {
            e.onlyShowIn = listValue(value);
        } else if (key == QLatin1String("NotShowIn")) {
            e.notShowIn = listValue(value);
        } else if (key == QLatin1String("Terminal")) {
            e.terminal = value == QLatin1String("true");
        } else if ((key == QLatin1String("Hidden") && value == QLatin1String("true"))
                   || (key == QLatin1String("X-GNOME-Autostart-enabled") && value == QLatin1String("false"))) {
            e.enabled = false;
        }
    }
    if (e.name.isEmpty())
        e.name = QFileInfo(id).completeBaseName();
    return e;
}

bool appliesTo(const Entry &entry, const QStringList &desktops)
{
    auto matches = [&desktops](const QStringList &list) {
        for (const QString &d : desktops) {
            if (list.contains(d, Qt::CaseInsensitive))
                return true;
        }
        return false;
    };
    if (!entry.onlyShowIn.isEmpty() && !matches(entry.onlyShowIn))
        return false;
    return !matches(entry.notShowIn);
}

QStringList directories()
{
    QStringList dirs{QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                     + QStringLiteral("/autostart")};
    const QString system = qEnvironmentVariable("XDG_CONFIG_DIRS", QStringLiteral("/etc/xdg"));
    for (const QString &d : system.split(':', Qt::SkipEmptyParts)) {
        const QString dir = QDir::cleanPath(d + QStringLiteral("/autostart"));
        if (!dirs.contains(dir))
            dirs << dir;
    }
    return dirs;
}

QList<Entry> entries(const QStringList &dirs, const QStringList &desktops)
{
    QList<Entry> out;
    QSet<QString> seen;
    for (int i = 0; i < dirs.size(); ++i) {
        const QDir dir(dirs.at(i));
        for (const QString &id : dir.entryList({QStringLiteral("*.desktop")}, QDir::Files, QDir::Name)) {
            if (seen.contains(id))
                continue;
            seen.insert(id);
            QFile f(dir.filePath(id));
            if ((i > 0 && replacedByShell(id)) || !f.open(QIODevice::ReadOnly | QIODevice::Text))
                continue;
            const Entry e = parse(id, QString::fromUtf8(f.readAll()));
            if (appliesTo(e, desktops))
                out << e;
        }
    }
    return out;
}

QList<Entry> entries()
{
    return entries(directories(), currentDesktops());
}

QString withEnabled(const QString &content, const QString &name, bool enabled)
{
    QStringList lines = content.split('\n');
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();
    if (lines.isEmpty())
        lines << QStringLiteral("[Desktop Entry]") << QStringLiteral("Type=Application")
              << QStringLiteral("Name=") + name;
    const QString hidden = enabled ? QStringLiteral("Hidden=false") : QStringLiteral("Hidden=true");
    QStringList out;
    bool inEntry = false;
    bool written = false;
    for (const QString &line : lines) {
        const QString t = line.trimmed();
        if (t.startsWith('[')) {
            if (inEntry && !written) {
                out << hidden;
                written = true;
            }
            inEntry = t == QLatin1String("[Desktop Entry]");
            out << line;
        } else if (inEntry && t.startsWith(QLatin1String("Hidden="))) {
            if (!written)
                out << hidden;
            written = true;
        } else if (inEntry && t.startsWith(QLatin1String("X-GNOME-Autostart-enabled="))) {
            out << (enabled ? QStringLiteral("X-GNOME-Autostart-enabled=true")
                            : QStringLiteral("X-GNOME-Autostart-enabled=false"));
        } else {
            out << line;
        }
    }
    if (!written)
        out << hidden;
    return out.join('\n') + '\n';
}

bool setEnabled(const QString &id, bool enabled, const QStringList &dirs)
{
    // An id is a plain file name: never write outside the autostart directory
    if (dirs.isEmpty() || !id.endsWith(QLatin1String(".desktop")) || id.contains('/'))
        return false;
    QString content;
    for (const QString &d : dirs) {
        QFile f(QDir(d).filePath(id));
        if (!f.exists())
            continue;
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            return false; // unreadable: a new file would lose its Exec line
        content = QString::fromUtf8(f.readAll());
        break;
    }
    if (!QDir().mkpath(dirs.first()))
        return false;
    QSaveFile out(QDir(dirs.first()).filePath(id));
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    out.write(withEnabled(content, QFileInfo(id).completeBaseName(), enabled).toUtf8());
    return out.commit();
}

void startForSession()
{
    // Arento can also run inside another desktop, which starts these apps itself
    if (!currentDesktops().contains(QLatin1String("Arento"), Qt::CaseInsensitive) || !claimSession())
        return;
    for (const Entry &e : entries()) {
        if (!canStart(e))
            continue;
        DesktopAppEntry app;
        app.name = e.name;
        app.execCmd = e.exec;
        app.workingDir = e.workingDir;
        app.terminal = e.terminal;
        AppIndex::launchApp(app);
    }
}

} // namespace Autostart
