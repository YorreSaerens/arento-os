#include "appindex.h"
#include <QFileIconProvider>
#include <cmath>
#include "icons.h"
#include "pluginapi.h"
#include "startmenu.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QReadWriteLock>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QProcess>
#include <QThread>
#include <QUrl>
#include <QXmlStreamReader>
#include <QSet>
#include <algorithm>
#include <atomic>

namespace AppIndex {

static QList<DesktopAppEntry> &appCache()
{
    static QList<DesktopAppEntry> cache;
    return cache;
}

static QStringList &fileCache()
{
    static QStringList files;
    return files;
}

// Removes the Exec field codes; "%%" is a literal percent sign and not the start of one
static QString cleanExec(const QString &exec)
{
    static const QString kFieldCodes = QStringLiteral("fFuUdDnNickvm");
    QString out;
    out.reserve(exec.size());
    for (int i = 0; i < exec.size(); ++i) {
        if (exec[i] == '%' && i + 1 < exec.size()) {
            const QChar next = exec[i + 1];
            if (next == '%') { out += '%'; ++i; continue; }
            if (kFieldCodes.contains(next)) { ++i; continue; }
        }
        out += exec[i];
    }
    return out.trimmed();
}

QList<DesktopAppEntry> allApps(bool forceRefresh)
{
    auto &cache = appCache();
    if (!cache.isEmpty() && !forceRefresh)
        return cache;

    // XDG order: the user's own directories override the system ones
    cache = scanApplicationDirs({
        QDir::homePath() + "/.local/share/applications",
        QDir::homePath() + "/.local/share/flatpak/exports/share/applications",
        "/var/lib/flatpak/exports/share/applications",
        "/usr/share/applications"
    });
    // Parts of the desktop itself. Arento has its own settings for them, and a change here
    // would be overwritten at the next sign-in.
    static const QStringList internals = {"obconf.desktop", "openbox.desktop", "qt5ct.desktop", "qt6ct.desktop",
        "picom.desktop", "compton.desktop", "xfce4-terminal-settings.desktop", "org.xfce.mousepad-settings.desktop",
        "uxterm.desktop", "debian-uxterm.desktop", "debian-xterm.desktop"};
    cache.removeIf([](const DesktopAppEntry &app) { return internals.contains(QFileInfo(app.desktopFile).fileName()); });
    return cache;
}

// Desktop entry string escapes: \s space, \n newline, \t tab, \r return, \\ backslash
static QString decodeDesktopString(const QString &in)
{
    QString out;
    for (int i = 0; i < in.size(); ++i) {
        if (in[i] == QLatin1Char('\\') && i + 1 < in.size()) {
            const QChar c = in[i + 1];
            if (c == 's') { out += QLatin1Char(' '); ++i; continue; }
            if (c == 'n') { out += QLatin1Char('\n'); ++i; continue; }
            if (c == 't') { out += QLatin1Char('\t'); ++i; continue; }
            if (c == 'r') { out += QLatin1Char('\r'); ++i; continue; }
            if (c == QLatin1Char('\\')) { out += QLatin1Char('\\'); ++i; continue; }
        }
        out += in[i];
    }
    return out;
}

QList<DesktopAppEntry> scanApplicationDirs(const QStringList &dirs)
{
    QList<DesktopAppEntry> apps;
    QSet<QString> seenFiles;
    QSet<QString> seenNames;
    for (const QString &dirPath : dirs) {
        QDir d(dirPath);
        if (!d.exists()) continue;
        for (const QFileInfo &fi : d.entryInfoList({"*.desktop"}, QDir::Files)) {
            if (seenFiles.contains(fi.fileName())) continue;
            QFile f(fi.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
            seenFiles.insert(fi.fileName());
            bool inEntry = false;
            bool hidden = false;
            DesktopAppEntry e;
            e.desktopFile = fi.absoluteFilePath();

            while (!f.atEnd()) {
                const QString ln = QString::fromUtf8(f.readLine()).trimmed();
                if (ln.startsWith('[')) {
                    inEntry = (ln == "[Desktop Entry]");
                    continue;
                }
                if (!inEntry) continue;
                if (ln == "NoDisplay=true" || ln == "Hidden=true") {
                    hidden = true;
                    break;
                }
                if (ln.startsWith("Name=") && e.name.isEmpty()) e.name = ln.mid(5).trimmed();
                else if (ln.startsWith("Comment=") && e.comment.isEmpty()) e.comment = ln.mid(8).trimmed();
                else if (ln.startsWith("Exec=") && e.execCmd.isEmpty()) { e.rawExec = ln.mid(5).trimmed(); e.execCmd = cleanExec(e.rawExec); }
                else if (ln.startsWith("Icon=") && e.iconName.isEmpty()) e.iconName = ln.mid(5).trimmed();
                else if (ln.startsWith("Categories=")) e.categories = ln.mid(11).trimmed();
                else if (ln.startsWith("Path=") && e.workingDir.isEmpty()) e.workingDir = decodeDesktopString(ln.mid(5).trimmed());
                else if (ln == "Terminal=true") e.terminal = true;
                else if (ln.startsWith("MimeType=")) e.mimeTypes = ln.mid(9).trimmed().split(';', Qt::SkipEmptyParts);
                else if (ln.startsWith("StartupWMClass=")) e.startupWmClass = ln.mid(15).trimmed();
            }
            if (!hidden && !e.name.isEmpty() && !e.execCmd.isEmpty() && !seenNames.contains(e.name.toLower() + '\n' + e.execCmd)) {
                // Only an identical name and command counts as the same app: a different app
                // that merely shares a Name stays visible
                seenNames.insert(e.name.toLower() + '\n' + e.execCmd);
                apps.append(e);
            }
        }
    }

    std::sort(apps.begin(), apps.end(), [](const DesktopAppEntry &a, const DesktopAppEntry &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return apps;
}

QList<DesktopAppEntry> searchApps(const QString &query, int maxResults)
{
    const QString q = query.trimmed().toLower();
    if (q.isEmpty()) return {};
    QList<DesktopAppEntry> out;
    for (const auto &e : allApps()) {
        if (e.name.toLower().contains(q) || e.comment.toLower().contains(q) || e.categories.toLower().contains(q)) {
            out.append(e);
            if (out.size() >= maxResults) break;
        }
    }
    return out;
}

QIcon iconForApp(const DesktopAppEntry &app, int size)
{
    // Arento's own apps have an icon of their own, whatever the icon theme offers
    static const QRegularExpression own("(?:^|/)arento\\s+--app=([\\w-]+)");
    if (const auto m = own.match(app.execCmd); m.hasMatch())
        return WinIcons::forAppId(m.captured(1), size);
    if (!app.iconName.isEmpty()) {
        // Only an absolute path is a file; a bare name must not match a file in the working directory
        if (QDir::isAbsolutePath(app.iconName) && QFile::exists(app.iconName))
            return QIcon(app.iconName);
        QIcon ic = QIcon::fromTheme(app.iconName);
        if (!ic.isNull()) return ic;
    }
    return WinIcons::fluentGlyph("app", size);
}

QStringList launchCommand(const DesktopAppEntry &app)
{
    QStringList parts = QProcess::splitCommand(app.execCmd);
    if (app.terminal && !parts.isEmpty())
        parts = QStringList{"x-terminal-emulator", "-e"} + parts;
    return parts;
}

void launchApp(const DesktopAppEntry &app)
{
    QStringList parts = launchCommand(app);
    if (parts.isEmpty()) return;
    const QString prog = parts.takeFirst();
    const QString dir = !app.workingDir.isEmpty() && QDir(app.workingDir).exists() ? app.workingDir : QString();
    QProcess::startDetached(prog, parts, dir);
}

QStringList launchCommand(const DesktopAppEntry &app, const QStringList &files)
{
    QStringList out;
    bool placed = false;
    for (const QString &part : QProcess::splitCommand(app.rawExec.isEmpty() ? app.execCmd : app.rawExec)) {
        if (part == "%f" || part == "%F" || part == "%u" || part == "%U") {
            out << files;
            placed = true;
        } else if (part == "@@" || part == "@@u") {
            // Markers of Flatpak around the file: they only work together with "%f" between them
            out << part;
        } else {
            const QString plain = cleanExec(part);
            if (!plain.isEmpty() || part.isEmpty())
                out << plain;
        }
    }
    if (!placed)
        out << files;
    if (app.terminal && !out.isEmpty())
        out = QStringList{"x-terminal-emulator", "-e"} + out;
    return out;
}

void launchApp(const DesktopAppEntry &app, const QStringList &files)
{
    QStringList parts = launchCommand(app, files);
    if (parts.isEmpty())
        return;
    const QString prog = parts.takeFirst();
    QProcess::startDetached(prog, parts, QDir(app.workingDir).exists() ? app.workingDir : QString());
}

QList<DesktopAppEntry> appsForMimeType(const QString &mimeType, const QList<DesktopAppEntry> &apps)
{
    QStringList wanted{mimeType};
    wanted += QMimeDatabase().mimeTypeForName(mimeType).allAncestors(); // C++ source is also plain text
    wanted.removeAll(QStringLiteral("application/octet-stream")); // every file is one
    QList<DesktopAppEntry> out;
    QSet<QString> seen;
    for (const QString &type : std::as_const(wanted)) {
        for (const DesktopAppEntry &app : apps) {
            if (app.mimeTypes.contains(type, Qt::CaseInsensitive) && !seen.contains(app.desktopFile)) {
                seen.insert(app.desktopFile);
                out << app;
            }
        }
    }
    return out;
}

static const QLatin1String kInstalledAppPrefix("desktop:");

QString pinIdForApp(const DesktopAppEntry &app)
{
    return app.desktopFile.isEmpty() ? QString() : kInstalledAppPrefix + QFileInfo(app.desktopFile).fileName();
}

bool isInstalledAppId(const QString &pinId)
{
    return pinId.startsWith(kInstalledAppPrefix);
}

DesktopAppEntry appForPinId(const QString &pinId)
{
    if (isInstalledAppId(pinId)) {
        for (const DesktopAppEntry &app : allApps()) {
            if (pinIdForApp(app) == pinId)
                return app;
        }
    }
    return DesktopAppEntry();
}

QString nameForPinId(const QString &pinId)
{
    if (isInstalledAppId(pinId)) {
        const QString name = appForPinId(pinId).name;
        return name.isEmpty() ? QFileInfo(pinId.mid(kInstalledAppPrefix.size())).completeBaseName() : name;
    }
    for (const BuiltinAppEntry &b : builtinApps()) {
        if (b.id == pinId)
            return b.name;
    }
    if (pinId.startsWith(QLatin1String("path:"))) // a file or folder on Start
        return QFileInfo(pinId.mid(5)).fileName();
    return pinId;
}

QIcon iconForPinId(const QString &pinId, int size)
{
    if (pinId.startsWith(QLatin1String("path:")))
        return QFileIconProvider().icon(QFileInfo(pinId.mid(5)));
    return isInstalledAppId(pinId) ? iconForApp(appForPinId(pinId), size) : WinIcons::forAppId(pinId, size);
}

bool matchesWmClass(const DesktopAppEntry &app, const QString &wmClass)
{
    if (wmClass.isEmpty())
        return false;
    auto same = [&wmClass](const QString &s) { return !s.isEmpty() && s.compare(wmClass, Qt::CaseInsensitive) == 0; };
    if (!app.startupWmClass.isEmpty())
        return same(app.startupWmClass);
    const QString base = QFileInfo(app.desktopFile).completeBaseName();
    if (same(base) || same(base.section('.', -1))) // org.gnome.Calculator
        return true;
    // Starters say nothing about the app they start
    static const QStringList kStarters{"flatpak", "env", "sh", "bash", "python3", "java", "wine", "snap", "pkexec", "gtk-launch"};
    const QString program = QFileInfo(QProcess::splitCommand(app.execCmd).value(0)).fileName();
    return !kStarters.contains(program) && same(program);
}

DesktopAppEntry appForWmClass(const QString &wmClass)
{
    for (const DesktopAppEntry &app : allApps()) {
        if (matchesWmClass(app, wmClass))
            return app;
    }
    return DesktopAppEntry();
}

QStringList recentFiles(int maxResults)
{
    QStringList out;
    const QString xbel = QDir::homePath() + "/.local/share/recently-used.xbel";
    QFile f(xbel);
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QXmlStreamReader xml(&f);
        QList<QPair<qint64, QString>> found; // last use, path
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement() && xml.name() == QStringLiteral("bookmark")) {
                const QString href = xml.attributes().value("href").toString();
                if (href.startsWith("file://")) {
                    const QString local = QUrl(href).toLocalFile();
                    if (local.isEmpty() || !QFileInfo::exists(local))
                        continue;
                    qint64 used = 0;
                    for (const char *attr : {"visited", "modified", "added"}) {
                        const QDateTime t = QDateTime::fromString(
                            xml.attributes().value(QLatin1String(attr)).toString(), Qt::ISODate);
                        if (t.isValid())
                            used = qMax(used, t.toMSecsSinceEpoch());
                    }
                    found.append({used, local});
                }
            }
        }
        // Newest first; without timestamps the entry appended last wins
        std::reverse(found.begin(), found.end());
        std::stable_sort(found.begin(), found.end(), [](const auto &a, const auto &b) {
            return a.first > b.first;
        });
        for (int i = 0; i < found.size() && out.size() < maxResults; ++i) {
            if (!out.contains(found[i].second))
                out.append(found[i].second);
        }
    }
    return out;
}

// Age of the file name index; searchFiles() rebuilds it when it gets older than this
static constexpr qint64 kFileIndexMaxAgeMs = 30000;

static QElapsedTimer &fileCacheAge()
{
    static QElapsedTimer age;
    return age;
}

QStringList collectIndexFiles(const QStringList &roots, int perRootCap)
{
    QStringList files;
    for (const QString &root : roots) {
        if (root.isEmpty() || !QDir(root).exists()) continue;
        const int limit = files.size() + perRootCap;
        const QFileInfoList top = QDir(root).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &fi : top) {
            if (files.size() >= limit) break;
            files.append(fi.absoluteFilePath());
        }
        for (const QFileInfo &fi : top) {
            if (files.size() >= limit) break;
            if (!fi.isDir() || fi.isSymLink()) continue;
            for (const QFileInfo &sub : QDir(fi.absoluteFilePath()).entryInfoList(QDir::Files | QDir::NoDotAndDotDot)) {
                if (files.size() >= limit) break;
                files.append(sub.absoluteFilePath());
            }
        }
    }
    return files;
}

void refreshFileIndex()
{
    QStringList roots;
    for (auto loc : {QStandardPaths::DocumentsLocation, QStandardPaths::DownloadLocation,
                     QStandardPaths::DesktopLocation, QStandardPaths::PicturesLocation,
                     QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation}) {
        const QString d = QStandardPaths::writableLocation(loc);
        if (!roots.contains(d))
            roots.append(d);
    }
    fileCache() = collectIndexFiles(roots, 1500);
    fileCacheAge().start();
}

QStringList searchFiles(const QString &query, int maxResults)
{
    const QString q = query.trimmed().toLower();
    if (q.size() < 2) return {};
    if (!fileCacheAge().isValid() || fileCacheAge().hasExpired(kFileIndexMaxAgeMs))
        refreshFileIndex();

    QStringList out;
    for (const QString &p : fileCache()) {
        if (QFileInfo(p).fileName().toLower().contains(q) && QFileInfo::exists(p)) {
            out.append(p);
            if (out.size() >= maxResults) break;
        }
    }
    return out;
}

QList<SystemActionEntry> matchSystemActions(const QString &query, int maxResults)
{
    const QString q = query.trimmed().toLower();
    if (q.size() < 2) return {};

    static const QList<SystemActionEntry> kActions = {
        {"dark_on",     "Donkere modus inschakelen",   "Schakel Arento OS en alle apps naar donker thema", "donker dark nacht thema mode"},
        {"dark_off",    "Lichte modus inschakelen",    "Schakel Arento OS en alle apps naar licht thema",  "licht light dag thema mode"},
        {"lock",        "Scherm vergrendelen (Win+L)", "Vergrendel je sessie direct",                      "vergrendel lock slot"},
        {"colorpicker", "Kleurkiezer (Win+Shift+C)",   "Pik elke kleur van je scherm (HEX/RGB/HSL)",       "kleur color picker hex rgb"},
        {"magnifier",   "Vergrootglas (Win+Plus)",     "Open het live schermvergrootglas",                 "vergrootglas zoom magnifier"},
        {"osk",         "Schermtoetsenbord",           "Open het touch-toetsenbord",                       "toetsenbord osk keyboard touch"},
        {"snip",        "Knipprogramma (Win+Shift+S)", "Maak een schermafbeelding of OCR-knipsel",         "knip screenshot schermfoto snip"},
        {"security",    "Arento Beveiliging openen",   "Firewall, virusscanner en schijfversleuteling",             "beveiliging firewall virus clamav security"},
        {"drivers",     "Stuurprogrammabeheer openen", "GPU, Wi-Fi & Audio drivers beheren",               "driver stuurprogramma nvidia gpu hardware"},
        {"taskmgr",       "Taakbeheer (Ctrl+Shift+Esc)", "CPU, geheugen en actieve processen bekijken",      "taakbeheer task manager cpu ram proces"},
        {"winver",        "Info over Arento OS (winver)", "Versie en systeeminformatie",                      "winver over info versie about"},
        {"eventviewer",   "Logboeken openen",            "Systeemgebeurtenissen en fouten", "logboeken event viewer journalctl logs fouten"},
        {"devicemanager", "Apparaatbeheer openen",       "PCI, USB, schijven & invoerapparaten bekijken",    "apparaatbeheer device manager hardware pci usb"},
        {"ai",            "Arento AI openen",            "AI-assistent die op je eigen computer draait",       "ai assistent copilot llm ollama hulp"},
        {"mediaplayer",   "Mediaspeler openen",          "Video & muziek afspelen met afspeellijst & .srt",  "media video muziek speler mpv film geluid"},
        {"services",      "Services openen (services.msc)", "Services starten, stoppen en automatisch starten","services diensten systemd msconfig daemon"},
        {"rdp",           "Externe bureaubladverbinding","Verbinding maken met een andere pc via RDP (mstsc)",  "rdp mstsc extern bureaublad remote desktop"},
        {"phonelink",     "Telefoonkoppeling openen",    "Koppel je Android/iPhone via KDE Connect",         "telefoon phone link sms kde connect mobiel"},
        {"feedback",      "Feedback-hub openen",         "Meld een bug of idee direct op GitHub Issues",     "feedback bug melding issue probleem"},
        {"tips",          "Tips & Aan de slag openen",   "Interactieve rondleiding & sneltoetsen",           "tips aan de slag hulp rondleiding shortcuts"},
        {"weather",       "Weer openen",                 "Actueel weer & meerdaagse voorspelling",           "weer weather temperatuur regen zon"},
        {"contacts",      "Contacten openen",            "Lokaal adresboek & vCard (.vcf) export",           "contacten contacts adresboek telefoonboek"},
        {"maps",          "Kaarten openen",              "OpenStreetMap locatiezoeker & routes",             "kaarten maps kaart route openstreetmap"},
        {"crashes",       "Crash-rapportage openen",     "Recente crashes & backtraces (coredumpctl)",       "crash coredump fout rapportage backtrace"},
        {"mail",          "Mail & Agenda openen",        "E-mail opstellen & Thunderbird/CalDAV openen",     "mail email agenda outlook thunderbird bericht"},
        {"oobe",          "Eerste configuratie",  "Doorloop de instelwizard opnieuw",          "oobe welkom wizard configuratie"}
    };

    QList<SystemActionEntry> out;
    for (const auto &a : kActions) {
        if (a.title.toLower().contains(q) || a.keywords.contains(q)) {
            out.append(a);
            if (out.size() >= maxResults) break;
        }
    }
    return out;
}

QList<DesktopActionEntry> parseDesktopActions(const QString &desktopContent)
{
    QList<DesktopActionEntry> actions;
    DesktopActionEntry cur;
    bool inAction = false;
    auto flush = [&]() {
        if (inAction && !cur.name.isEmpty() && !cur.execCmd.isEmpty())
            actions.append(cur);
        cur = DesktopActionEntry{};
    };
    for (const QString &raw : desktopContent.split('\n')) {
        const QString ln = raw.trimmed();
        if (ln.startsWith('[') && ln.endsWith(']')) {
            flush();
            if (ln.startsWith("[Desktop Action ")) {
                inAction = true;
                cur.id = ln.mid(16, ln.size() - 17).trimmed();
            } else {
                inAction = false;
            }
            continue;
        }
        if (!inAction) continue;
        if (ln.startsWith("Name=") && cur.name.isEmpty())
            cur.name = ln.mid(5).trimmed();
        else if (ln.startsWith("Exec="))
            cur.execCmd = cleanExec(ln.mid(5));
    }
    flush();
    return actions;
}

QList<DesktopActionEntry> desktopActionsForFile(const QString &desktopPath)
{
    QFile f(desktopPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return parseDesktopActions(QString::fromUtf8(f.readAll()));
}

QString evaluateQuickMath(const QString &query)
{
    const QString q = query.trimmed().toLower();
    if (q.size() < 3) return QString();

    // 1. Unit conversions: "<val> <from> in/to <to>"
    static const QRegularExpression reUnit("^(-?\\d+(?:[.,]\\d+)?)\\s*([a-z]+)\\s+(?:in|to|naar)\\s+([a-z]+)$");
    const auto mu = reUnit.match(q);
    if (mu.hasMatch()) {
        bool ok = false;
        const double v = mu.captured(1).replace(',', '.').toDouble(&ok);
        if (!ok) return QString();
        const QString from = mu.captured(2);
        const QString to   = mu.captured(3);
        auto fmt = [](double r, const QString &u) { return QString("%1 %2").arg(QString::number(r, 'f', 2), u); };
        if (from == "km" && to == "mi") return fmt(v * 0.621371, "mi");
        if (from == "mi" && to == "km") return fmt(v * 1.60934, "km");
        if (from == "c"  && to == "f")  return fmt(v * 9.0 / 5.0 + 32.0, "°F");
        if (from == "f"  && to == "c")  return fmt((v - 32.0) * 5.0 / 9.0, "°C");
        if (from == "kg" && to == "lb") return fmt(v * 2.20462, "lb");
        if (from == "lb" && to == "kg") return fmt(v * 0.453592, "kg");
        if (from == "mb" && to == "gb") return fmt(v / 1024.0, "GB");
        if (from == "gb" && to == "mb") return fmt(v * 1024.0, "MB");
        if (from == "cm" && to == "in") return fmt(v / 2.54, "in");
        if (from == "in" && to == "cm") return fmt(v * 2.54, "cm");
    }

    // 2. Pure binary arithmetic: "<a> <op> <b>" (+, -, *, /, ^)
    static const QRegularExpression reBin("^(-?\\d+(?:[.,]\\d+)?)\\s*([+\\-*/^])\\s*(-?\\d+(?:[.,]\\d+)?)$");
    const auto mb = reBin.match(q);
    if (mb.hasMatch()) {
        bool ok1 = false, ok2 = false;
        const double a = mb.captured(1).replace(',', '.').toDouble(&ok1);
        const double b = mb.captured(3).replace(',', '.').toDouble(&ok2);
        if (!ok1 || !ok2) return QString();
        const QString op = mb.captured(2);
        double res = 0.0;
        if (op == "+") res = a + b;
        else if (op == "-") res = a - b;
        else if (op == "*") res = a * b;
        else if (op == "/") { if (qFuzzyIsNull(b)) return QString(); res = a / b; }
        else if (op == "^") res = std::pow(a, b);
        return QString("= %1").arg(QString::number(res, 'g', 10));
    }
    return QString();
}

namespace {
struct IndexedDoc {
    QString path;
    QString text;
};
QReadWriteLock &fullTextLock()
{
    static QReadWriteLock lock;
    return lock;
}
QList<IndexedDoc> &fullTextStore()
{
    static QList<IndexedDoc> store;
    return store;
}
std::atomic<bool> &fullTextStopFlag()
{
    static std::atomic<bool> stop{false};
    return stop;
}

// Read at most maxBytes from a child process's stdout to prevent zip-bomb OOM
QByteArray readProcessBounded(const QString &program, const QStringList &args,
                              int maxBytes = 128 * 1024, int timeoutMs = 1200)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForStarted(400))
        return {};
    QByteArray out;
    out.reserve(qMin(maxBytes, 16 * 1024));
    QElapsedTimer timer;
    timer.start();
    while (p.state() != QProcess::NotRunning && out.size() < maxBytes && timer.elapsed() < timeoutMs) {
        const int rem = qMax(10, timeoutMs - static_cast<int>(timer.elapsed()));
        p.waitForReadyRead(qMin(rem, 100));
        const QByteArray chunk = p.read(maxBytes - out.size());
        if (!chunk.isEmpty())
            out.append(chunk);
    }
    if (out.size() < maxBytes)
        out.append(p.read(maxBytes - out.size()));
    if (p.state() != QProcess::NotRunning) {
        p.kill();
        p.waitForFinished(200);
    }
    return out;
}
} // namespace

bool isOnBatteryPower()
{
    QDir ps("/sys/class/power_supply");
    for (const QString &entry : ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!entry.startsWith("BAT")) continue;
        QFile f(ps.filePath(entry + "/status"));
        if (f.open(QIODevice::ReadOnly)) {
            if (QString::fromUtf8(f.readAll()).trimmed().compare("Discharging", Qt::CaseInsensitive) == 0)
                return true;
        }
    }
    return false;
}

void indexDirectoryFullText(const QString &rootDir, bool respectBattery)
{
    if (respectBattery && isOnBatteryPower())
        return; // Automatically pauses full-text indexing on battery power

    static const QStringList kPlainExts = {
        "txt", "md", "cpp", "h", "hpp", "c", "py", "js", "ts", "json", "xml", "yml", "yaml", "sh", "cmake", "rs", "go"
    };
    const bool hasPdfToText = !QStandardPaths::findExecutable("pdftotext").isEmpty();
    const bool hasUnzip = !QStandardPaths::findExecutable("unzip").isEmpty();

    QList<IndexedDoc> batch;
    QSet<QString> seen;
    QDirIterator it(rootDir, QDir::Files, QDirIterator::Subdirectories);
    int indexed = 0;
    while (it.hasNext() && indexed < 500 && !fullTextStopFlag().load()) {
        const QString path = it.next();
        const QFileInfo fi(path);
        if (fi.size() <= 0 || fi.size() > 2 * 1024 * 1024) continue;
        const QString ext = fi.suffix().toLower();
        QString content;

        if (kPlainExts.contains(ext)) {
            QFile f(path);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text))
                content = QString::fromUtf8(f.read(128 * 1024));
        } else if (ext == "pdf" && hasPdfToText) {
            content = QString::fromUtf8(readProcessBounded("pdftotext", {path, "-"}));
        } else if ((ext == "docx" || ext == "odt") && hasUnzip) {
            content = QString::fromUtf8(readProcessBounded(
                "unzip", {"-p", path, ext == "docx" ? "word/document.xml" : "content.xml"}));
            content.remove(QRegularExpression("<[^>]+>"));
        }
        if (!content.isEmpty()) {
            seen.insert(path);
            batch.append({path, content});
            ++indexed;
        }
    }

    QWriteLocker wl(&fullTextLock());
    auto &store = fullTextStore();
    // Prune deleted files and entries being refreshed
    const QString normRoot = QDir::cleanPath(rootDir) + QLatin1Char('/');
    for (int i = store.size() - 1; i >= 0; --i) {
        if (seen.contains(store[i].path)
            || (store[i].path.startsWith(normRoot) && !QFileInfo::exists(store[i].path))) {
            store.removeAt(i);
        }
    }
    store.append(batch);
}

QList<FullTextHit> searchFullText(const QString &query, int maxResults)
{
    QList<FullTextHit> hits;
    const QString q = query.trimmed();
    if (q.size() < 2) return hits;

    QReadLocker rl(&fullTextLock());
    for (const auto &doc : fullTextStore()) {
        const int pos = doc.text.indexOf(q, 0, Qt::CaseInsensitive);
        if (pos >= 0) {
            if (!QFileInfo::exists(doc.path)) continue;
            const int start = qMax(0, pos - 28);
            QString snip = doc.text.mid(start, 96).simplified();
            hits.append({doc.path, snip});
            if (hits.size() >= maxResults) break;
        }
    }
    return hits;
}

QString evaluateCurrency(const QString &query)
{
    static const QRegularExpression re(
        "^\\s*(-?\\d+(?:[.,]\\d+)?)\\s*([a-zA-Z]{3})\\s+(?:in|to|naar)\\s+([a-zA-Z]{3})\\s*$",
        QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(query.trimmed());
    if (!m.hasMatch())
        return QString();

    bool ok = false;
    const double amount = m.captured(1).replace(',', '.').toDouble(&ok);
    if (!ok) return QString();

    const QString from = m.captured(2).toUpper();
    const QString to = m.captured(3).toUpper();

    // Base EUR rates (live-extensible offline fallback table)
    static const QMap<QString, double> kPerEur = {
        {"EUR", 1.0}, {"USD", 1.08}, {"GBP", 0.85}, {"CHF", 0.94},
        {"JPY", 162.0}, {"CAD", 1.50}, {"AUD", 1.65}, {"SEK", 11.4},
        {"NOK", 11.7}, {"DKK", 7.46}, {"PLN", 4.30}, {"CNY", 7.82}
    };
    if (!kPerEur.contains(from) || !kPerEur.contains(to))
        return QString();

    const double eurVal = amount / kPerEur.value(from);
    const double converted = eurVal * kPerEur.value(to);
    return QString("%1 %2 = %3 %4")
        .arg(QString::number(amount, 'f', 2), from, QString::number(converted, 'f', 2), to);
}

QString lookupDictionary(const QString &query)
{
    static const QRegularExpression re("^\\s*(?:define|definitie|betekenis|woordenboek)\\s+([\\p{L}\\-]+)\\s*$",
                                       QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(query.trimmed());
    if (!m.hasMatch())
        return QString();
    const QString word = m.captured(1).toLower();
    static const QMap<QString, QString> kDict = {
        {"compositor", "Grafisch subsysteem dat vensterbuffers samenvoegt met blur, schaduwen en animaties."},
        {"wayland", "Modern Linux-displayprotocol dat X11 vervangt met hogere veiligheid en fractionele schaling."},
        {"mica", "Subtiel bureaublad-materiaal dat de achtergrond zachtjes door een actief venster laat schijnen."},
        {"acrylic", "Matglas-oppervlak met Gaussian blur en fijne ruistextuur voor menu's en zwevende panelen."},
        {"flatpak", "Gesandboxt Linux-pakketformaat waarmee apps veilig en distributie-onafhankelijk draaien."},
        {"kernel", "De kern van het besturingssysteem die CPU, geheugen en hardware-stuurprogramma's beheert."},
        {"shader", "Klein programma dat direct op de GPU draait om pixels en effecten razendsnel te berekenen."}
    };
    if (kDict.contains(word))
        return QString("%1: %2").arg(word, kDict.value(word));
    return QString("%1: Open woordenboek op Wiktionary voor volledige definitie.").arg(word);
}


namespace {
// Recursive-descent arithmetic parser (+ - * / x ^ and parentheses, comma decimals)
struct InstantMathParser {
    QString s;
    int i = 0;
    bool ok = true;
    int depth = 0;
    static constexpr int kMaxDepth = 64;
    void skip() { while (i < s.size() && s[i].isSpace()) ++i; }
    double parseExpr() {
        if (++depth > kMaxDepth) { ok = false; --depth; return 0; }
        double v = parseTerm();
        while (ok) {
            skip();
            if (i < s.size() && s[i] == '+') { ++i; v += parseTerm(); }
            else if (i < s.size() && s[i] == '-') { ++i; v -= parseTerm(); }
            else break;
        }
        --depth;
        return v;
    }
    double parseTerm() {
        double v = parsePow();
        while (ok) {
            skip();
            if (i < s.size() && (s[i] == '*' || s[i] == 'x' || s[i] == 'X' || s[i] == QChar(0x00D7))) { ++i; v *= parsePow(); }
            else if (i < s.size() && (s[i] == '/' || s[i] == ':' || s[i] == QChar(0x00F7))) {
                ++i;
                const double d = parsePow();
                if (d == 0.0) ok = false;
                else v /= d;
            } else break;
        }
        return v;
    }
    double parsePow() {
        if (++depth > kMaxDepth) { ok = false; --depth; return 0; }
        const double b = parseFactor();
        skip();
        double res = b;
        if (ok && i < s.size() && s[i] == '^') { ++i; res = std::pow(b, parsePow()); }
        --depth;
        return res;
    }
    double parseFactor() {
        if (++depth > kMaxDepth) { ok = false; --depth; return 0; }
        skip();
        if (i < s.size() && s[i] == '(') {
            ++i;
            const double v = parseExpr();
            skip();
            if (i < s.size() && s[i] == ')') ++i;
            else ok = false;
            --depth;
            return v;
        }
        if (i < s.size() && s[i] == '-') { ++i; const double v = -parseFactor(); --depth; return v; }
        if (i < s.size() && s[i] == '+') { ++i; const double v = parseFactor(); --depth; return v; }
        const int start = i;
        while (i < s.size() && (s[i].isDigit() || s[i] == '.' || s[i] == ',')) ++i;
        if (i == start) { ok = false; --depth; return 0; }
        bool numOk = false;
        const double val = s.mid(start, i - start).replace(',', '.').toDouble(&numOk);
        if (!numOk) ok = false;
        --depth;
        return val;
    }
};

bool instantMath(const QString &q, QString &out)
{
    static const QRegularExpression reOp("[+\\-*/xX^:\\x{00D7}\\x{00F7}]");
    static const QRegularExpression reDigit("\\d");
    static const QRegularExpression reOnlyNumber("^\\s*-?\\d+(?:[.,]\\d+)?\\s*$");
    if (!q.contains(reOp) || !q.contains(reDigit) || reOnlyNumber.match(q).hasMatch())
        return false;
    InstantMathParser mp{q.trimmed(), 0, true, 0};
    const double val = mp.parseExpr();
    mp.skip();
    if (!mp.ok || mp.i != mp.s.size() || !std::isfinite(val))
        return false;
    if (std::fabs(val) < 9e18 && std::fabs(val - double(qRound64(val))) < 1e-9) {
        out = QString::number(qRound64(val));
    } else if (std::fabs(val) >= 1e15) {
        out = QString::number(val, 'g', 10);
    } else {
        out = QString::number(val, 'f', 6);
        while (out.endsWith('0')) out.chop(1);
        if (out.endsWith('.')) out.chop(1);
    }
    return true;
}

bool instantUnits(const QString &q, QString &title, QString &out)
{
    static const QRegularExpression re("^\\s*(-?\\d+(?:[.,]\\d+)?)\\s*([a-zA-Z\\x{00B0}]+)\\s+(?:in|to|naar)\\s+([a-zA-Z\\x{00B0}]+)\\s*$",
                                       QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(q);
    if (!m.hasMatch()) return false;
    const double v = m.captured(1).replace(',', '.').toDouble();
    const QString u1 = m.captured(2).toLower().remove(QChar(0x00B0));
    const QString u2 = m.captured(3).toLower().remove(QChar(0x00B0));
    auto fmt = [](double r, const QString &unit) { return QString("%1 %2").arg(QString::number(r, 'f', 2), unit); };
    const QString deg = QString(QChar(0x00B0));
    if (u1 == "km" && (u2 == "mi" || u2 == "miles")) { title = "Afstand"; out = fmt(v * 0.621371, "mijl"); return true; }
    if ((u1 == "mi" || u1 == "miles") && u2 == "km") { title = "Afstand"; out = fmt(v * 1.60934, "km"); return true; }
    if (u1 == "kg" && (u2 == "lb" || u2 == "lbs")) { title = "Gewicht"; out = fmt(v * 2.20462, "lbs"); return true; }
    if ((u1 == "lb" || u1 == "lbs") && u2 == "kg") { title = "Gewicht"; out = fmt(v * 0.453592, "kg"); return true; }
    if (u1 == "c" && u2 == "f") { title = "Temperatuur"; out = fmt(v * 9.0 / 5.0 + 32.0, deg + "F"); return true; }
    if (u1 == "f" && u2 == "c") { title = "Temperatuur"; out = fmt((v - 32.0) * 5.0 / 9.0, deg + "C"); return true; }
    if (u1 == "cm" && u2 == "in") { title = "Lengte"; out = fmt(v / 2.54, "inch"); return true; }
    if (u1 == "in" && u2 == "cm") { title = "Lengte"; out = fmt(v * 2.54, "cm"); return true; }
    if (u1 == "mb" && u2 == "gb") { title = "Opslag"; out = fmt(v / 1024.0, "GB"); return true; }
    if (u1 == "gb" && u2 == "mb") { title = "Opslag"; out = fmt(v * 1024.0, "MB"); return true; }
    return false;
}
} // namespace

QList<BuiltinAppEntry> builtinApps()
{
    static const QList<BuiltinAppEntry> kApps = {
        {"settings",      "Instellingen",            "Systeem", "settings configuratie control panel configuratiescherm"},
        {"explorer",      "Verkenner",               "Systeem", "explorer bestanden files mappen"},
        {"browser",       "Browser",                 "App",     "zen firefox internet web"},
        {"terminal",      "Terminal",                "App",     "console shell bash cmd powershell"},
        {"calculator",    "Rekenmachine",            "App",     "calculator calc rekenen"},
        {"notepad",       "Kladblok",                "App",     "notepad tekst editor"},
        {"taskmgr",       "Taakbeheer",              "Systeem", "task manager processen cpu"},
        {"store",         "Arento Store",            "App",     "store winkel apps installeren"},
        {"onlyoffice",    "ONLYOFFICE",              "App",     "office word excel powerpoint document"},
        {"photos",        "Foto's",                  "App",     "photos fotos afbeeldingen images"},
        {"paint",         "Paint",                   "App",     "paint tekenen draw"},
        {"clock",         "Klok",                    "App",     "clock alarm timer wekker"},
        {"snip",          "Knipprogramma",           "App",     "snipping tool screenshot schermafbeelding"},
        {"sticky",        "Plaknotities",            "App",     "sticky notes notities"},
        {"recorder",      "Geluidsrecorder",         "App",     "recorder audio opnemen"},
        {"disks",         "Schijfbeheer",            "Systeem", "disks partities schijven"},
        {"camera",        "Camera",                  "App",     "camera webcam"},
        {"thispc",        "Deze pc",                 "Systeem", "this pc computer"},
        {"trash",         "Prullenbak",              "Systeem", "trash recycle bin"},
        {"drivers",       "Stuurprogramma's",        "Systeem", "drivers nvidia gpu"},
        {"security",      "Arento Beveiliging",      "Systeem", "security firewall virus"},
        {"ai",            "Arento AI (Lokaal)",      "App",     "copilot assistent ollama"},
        {"mediaplayer",   "Mediaspeler",             "App",     "media player video muziek"},
        {"weather",       "Weer",                    "App",     "weather"},
        {"maps",          "Kaarten",                 "App",     "maps"},
        {"contacts",      "Contacten",               "App",     "contacts adresboek"},
        {"mail",          "Mail & Agenda",           "App",     "mail email outlook agenda"},
        {"phonelink",     "Telefoonkoppeling",       "App",     "phone link telefoon"},
        {"rdp",           "Extern bureaublad", "App",     "remote desktop mstsc"},
        {"winver",        "Info over Arento OS",     "Systeem", "winver about versie"},
        {"eventviewer",   "Logboeken",               "Systeem", "event viewer logs"},
        {"devicemanager", "Apparaatbeheer",          "Systeem", "device manager hardware"},
        {"services",      "Services",      "Systeem", "services diensten"},
        {"crashes",       "Crash-rapportage",        "Systeem", "crash coredump"},
        {"feedback",      "Feedback-hub",            "App",     "feedback"},
        {"tips",          "Tips & Aan de slag",      "App",     "tips hulp help"},
    };
    // ONLYOFFICE is an optional download: only an app once it is there
    static const auto officeInstalled = [] {
        return !QStandardPaths::findExecutable("onlyoffice-desktopeditors").isEmpty()
            || QFileInfo::exists("/var/lib/flatpak/app/org.onlyoffice.desktopeditors")
            || QFileInfo::exists(QDir::homePath() + "/.local/share/flatpak/app/org.onlyoffice.desktopeditors");
    };
    if (officeInstalled())
        return kApps;
    QList<BuiltinAppEntry> available = kApps;
    available.removeIf([](const BuiltinAppEntry &b) { return b.id == QLatin1String("onlyoffice"); });
    return available;
}

bool evaluateInstantAnswer(const QString &query, QString &outTitle, QString &outAnswer)
{
    const QString q = query.trimmed();
    if (q.isEmpty()) return false;
    const QString cur = evaluateCurrency(q);
    if (!cur.isEmpty()) { outTitle = "Valutakoers (inline)"; outAnswer = cur; return true; }
    const QString dict = lookupDictionary(q);
    if (!dict.isEmpty()) { outTitle = "Woordenboek"; outAnswer = dict; return true; }
    QString unitTitle, ans;
    if (instantUnits(q, unitTitle, ans)) { outTitle = unitTitle; outAnswer = ans; return true; }
    if (instantMath(q, ans)) { outTitle = "Rekenmachine (inline)"; outAnswer = ans; return true; }
    return false;
}

QList<UnifiedSearchHit> unifiedSearch(const QString &query)
{
    QList<UnifiedSearchHit> out;
    const QString q = query.trimmed();
    const QString ql = q.toLower();
    if (q.isEmpty()) return out;

    // 1. Instant answer (calculator / currency / units / dictionary)
    QString iTitle, iAnswer;
    if (evaluateInstantAnswer(q, iTitle, iAnswer)) {
        UnifiedSearchHit h;
        h.kind = UnifiedSearchHit::Instant;
        h.title = iAnswer.contains(" = ") || iTitle == "Woordenboek" ? iAnswer : ("= " + iAnswer);
        h.subtitle = iTitle + " \u2014 Enter om te kopi\u00EBren";
        h.id = iAnswer.contains(" = ") ? iAnswer.section(" = ", 1) : iAnswer;
        h.detail = q;
        out << h;
    }

    // 2. Built-in apps (prefix matches rank above substring/keyword matches)
    QList<UnifiedSearchHit> prefix, other;
    QStringList builtinIds;
    for (const auto &b : builtinApps()) {
        const QString nl = b.name.toLower();
        const bool isPrefix = nl.startsWith(ql) || nl.contains(" " + ql);
        const bool match = isPrefix || nl.contains(ql) || (ql.size() >= 2 && b.keywords.contains(ql)) || b.id == ql;
        if (!match) continue;
        UnifiedSearchHit h;
        h.kind = UnifiedSearchHit::BuiltinApp;
        h.title = b.name;
        h.subtitle = b.category;
        h.id = b.id;
        (isPrefix ? prefix : other) << h;
        builtinIds << b.id;
    }
    out << prefix << other;

    if (ql.size() >= 2) {
        // 3. Installed Linux / Flatpak .desktop apps
        for (const auto &app : searchApps(q, 6)) {
            // Same app identity as in the A-Z list: only Arento's own launcher duplicates a
            // built-in app; another program with the same name stays findable
            if (builtinIds.contains(StartMenu::builtinIdForDesktopEntry(app))) continue;
            UnifiedSearchHit h;
            h.kind = UnifiedSearchHit::InstalledApp;
            h.title = app.name;
            h.subtitle = "App";
            h.detail = app.comment.isEmpty() ? app.desktopFile : app.comment;
            h.app = app;
            out << h;
        }

        // 4. Natural Dutch/English system actions
        for (const auto &a : matchSystemActions(q, 3)) {
            UnifiedSearchHit h;
            h.kind = UnifiedSearchHit::SystemAction;
            h.title = a.title;
            h.subtitle = "Instelling / actie";
            h.detail = a.subtitle;
            h.id = a.id;
            out << h;
        }

        // 5. Plug-in search providers
        for (const auto &pr : ArentoPlugin::Registry::instance().querySearch(q, 3)) {
            UnifiedSearchHit h;
            h.kind = UnifiedSearchHit::Plugin;
            h.title = pr.title;
            h.subtitle = "Plug-in";
            h.detail = pr.subtitle;
            h.id = pr.id;
            h.activate = pr.onActivate;
            out << h;
        }

        // 6. Full-text hits and indexed file names (kick off background indexing once if empty)
        static std::atomic<bool> bgIndexStarted{false};
        if (QCoreApplication::instance() && !bgIndexStarted.exchange(true)) {
            const QString docsDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
            if (!docsDir.isEmpty() && QDir(docsDir).exists()) {
                auto *t = QThread::create([docsDir] { indexDirectoryFullText(docsDir, true); });
                QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, t, [t] {
                    fullTextStopFlag().store(true);
                    t->wait(500);
                });
                QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
                t->start();
            }
        }
        QStringList seenPaths;
        for (const auto &hit : searchFullText(q, 3)) {
            const QFileInfo fi(hit.filePath);
            UnifiedSearchHit h;
            h.kind = UnifiedSearchHit::FullTextFile;
            h.title = fi.fileName();
            h.subtitle = "Document \u2014 " + fi.absolutePath();
            h.detail = hit.snippet;
            h.id = fi.absoluteFilePath();
            seenPaths << h.id;
            out << h;
        }
        for (const QString &fp : searchFiles(q, 5)) {
            const QFileInfo fi(fp);
            if (seenPaths.contains(fi.absoluteFilePath())) continue;
            UnifiedSearchHit h;
            h.kind = UnifiedSearchHit::File;
            h.title = fi.fileName();
            h.subtitle = (fi.isDir() ? "Map \u2014 " : "Bestand \u2014 ") + fi.absolutePath();
            h.id = fi.absoluteFilePath();
            out << h;
        }
    }

    // 7. Web search row (always last)
    UnifiedSearchHit web;
    web.kind = UnifiedSearchHit::Web;
    web.title = QString("Op internet zoeken naar \"%1\"").arg(q);
    web.subtitle = "Webresultaten weergeven";
    web.id = "https://duckduckgo.com/?q=" + QString::fromUtf8(QUrl::toPercentEncoding(q));
    out << web;
    return out;
}

} // namespace AppIndex
