#include "appindex.h"
#include <cmath>
#include "icons.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QProcess>
#include <QUrl>
#include <QXmlStreamReader>
#include <QSet>
#include <algorithm>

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

static QString cleanExec(QString exec)
{
    exec.remove(QRegularExpression("%[fFuUdDnNickvm]"));
    return exec.trimmed();
}

QList<DesktopAppEntry> allApps(bool forceRefresh)
{
    auto &cache = appCache();
    if (!cache.isEmpty() && !forceRefresh)
        return cache;

    cache.clear();
    QSet<QString> seenNames;
    const QStringList dirs = {
        "/usr/share/applications",
        QDir::homePath() + "/.local/share/applications",
        "/var/lib/flatpak/exports/share/applications",
        QDir::homePath() + "/.local/share/flatpak/exports/share/applications"
    };

    for (const QString &dirPath : dirs) {
        QDir d(dirPath);
        if (!d.exists()) continue;
        for (const QFileInfo &fi : d.entryInfoList({"*.desktop"}, QDir::Files)) {
            QFile f(fi.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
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
                else if (ln.startsWith("Exec=") && e.execCmd.isEmpty()) e.execCmd = cleanExec(ln.mid(5));
                else if (ln.startsWith("Icon=") && e.iconName.isEmpty()) e.iconName = ln.mid(5).trimmed();
                else if (ln.startsWith("Categories=")) e.categories = ln.mid(11).trimmed();
            }
            if (!hidden && !e.name.isEmpty() && !e.execCmd.isEmpty() && !seenNames.contains(e.name.toLower())) {
                seenNames.insert(e.name.toLower());
                cache.append(e);
            }
        }
    }

    std::sort(cache.begin(), cache.end(), [](const DesktopAppEntry &a, const DesktopAppEntry &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return cache;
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
    if (!app.iconName.isEmpty()) {
        if (QFile::exists(app.iconName))
            return QIcon(app.iconName);
        QIcon ic = QIcon::fromTheme(app.iconName);
        if (!ic.isNull()) return ic;
    }
    return WinIcons::fluentGlyph("app", size);
}

void launchApp(const DesktopAppEntry &app)
{
    if (app.execCmd.isEmpty()) return;
    QStringList parts = QProcess::splitCommand(app.execCmd);
    if (parts.isEmpty()) return;
    const QString prog = parts.takeFirst();
    QProcess::startDetached(prog, parts);
}

QStringList recentFiles(int maxResults)
{
    QStringList out;
    const QString xbel = QDir::homePath() + "/.local/share/recently-used.xbel";
    QFile f(xbel);
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QXmlStreamReader xml(&f);
        QStringList allPaths;
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement() && xml.name() == QStringLiteral("bookmark")) {
                const QString href = xml.attributes().value("href").toString();
                if (href.startsWith("file://")) {
                    const QString local = QUrl(href).toLocalFile();
                    if (!local.isEmpty() && QFileInfo::exists(local))
                        allPaths.append(local);
                }
            }
        }
        // Most recently appended entries are at the bottom of recently-used.xbel
        for (int i = allPaths.size() - 1; i >= 0 && out.size() < maxResults; --i) {
            if (!out.contains(allPaths[i]))
                out.append(allPaths[i]);
        }
    }
    return out;
}

void refreshFileIndex()
{
    auto &files = fileCache();
    files.clear();
    const QList<QStandardPaths::StandardLocation> locs = {
        QStandardPaths::DocumentsLocation,
        QStandardPaths::DownloadLocation,
        QStandardPaths::DesktopLocation,
        QStandardPaths::PicturesLocation,
        QStandardPaths::MusicLocation,
        QStandardPaths::MoviesLocation
    };
    for (auto loc : locs) {
        const QString d = QStandardPaths::writableLocation(loc);
        if (d.isEmpty() || !QDir(d).exists()) continue;
        for (const QFileInfo &fi : QDir(d).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
            files.append(fi.absoluteFilePath());
            if (fi.isDir() && !fi.isSymLink()) {
                for (const QFileInfo &sub : QDir(fi.absoluteFilePath()).entryInfoList(QDir::Files | QDir::NoDotAndDotDot)) {
                    files.append(sub.absoluteFilePath());
                    if (files.size() >= 2500) return;
                }
            }
            if (files.size() >= 2500) return;
        }
    }
}

QStringList searchFiles(const QString &query, int maxResults)
{
    const QString q = query.trimmed().toLower();
    if (q.size() < 2) return {};
    if (fileCache().isEmpty())
        refreshFileIndex();

    QStringList out;
    for (const QString &p : fileCache()) {
        if (QFileInfo(p).fileName().toLower().contains(q)) {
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
        {"security",    "Arento Beveiliging openen",   "Firewall, ClamAV-scanner & LUKS2/TPM",             "beveiliging firewall virus clamav security"},
        {"drivers",     "Stuurprogrammabeheer openen", "GPU, Wi-Fi & Audio drivers beheren",               "driver stuurprogramma nvidia gpu hardware"},
        {"taskmgr",       "Taakbeheer (Ctrl+Shift+Esc)", "CPU, geheugen en actieve processen bekijken",      "taakbeheer task manager cpu ram proces"},
        {"eventviewer",   "Logboeken openen",            "Systeemgebeurtenissen & fouten (systemd journal)", "logboeken event viewer journalctl logs fouten"},
        {"devicemanager", "Apparaatbeheer openen",       "PCI, USB, schijven & invoerapparaten bekijken",    "apparaatbeheer device manager hardware pci usb"},
        {"ai",            "Arento AI openen",            "Lokale privacy-first AI-assistent (Ollama)",       "ai assistent copilot llm ollama hulp"},
        {"mediaplayer",   "Mediaspeler openen",          "Video & muziek afspelen met afspeellijst & .srt",  "media video muziek speler mpv film geluid"},
        {"services",      "Services openen (services.msc)", "systemd-diensten starten, stoppen & autostart","services diensten systemd msconfig daemon"},
        {"rdp",           "Externe bureaubladverbinding","Verbind met Windows/Linux-pc's via RDP (mstsc)",  "rdp mstsc extern bureaublad remote desktop"},
        {"phonelink",     "Telefoonkoppeling openen",    "Koppel je Android/iPhone via KDE Connect",         "telefoon phone link sms kde connect mobiel"},
        {"feedback",      "Feedback-hub openen",         "Meld een bug of idee direct op GitHub Issues",     "feedback bug melding issue probleem"},
        {"tips",          "Tips & Aan de slag openen",   "Interactieve rondleiding & sneltoetsen",           "tips aan de slag hulp rondleiding shortcuts"},
        {"weather",       "Weer openen",                 "Actueel weer & meerdaagse voorspelling",           "weer weather temperatuur regen zon"},
        {"contacts",      "Contacten openen",            "Lokaal adresboek & vCard (.vcf) export",           "contacten contacts adresboek telefoonboek"},
        {"maps",          "Kaarten openen",              "OpenStreetMap locatiezoeker & routes",             "kaarten maps kaart route openstreetmap"},
        {"crashes",       "Crash-rapportage openen",     "Recente crashes & backtraces (coredumpctl)",       "crash coredump fout rapportage backtrace"},
        {"mail",          "Mail & Agenda openen",        "E-mail opstellen & Thunderbird/CalDAV openen",     "mail email agenda outlook thunderbird bericht"},
        {"oobe",          "Eerste configuratie (OOBE)",  "Start de 6-stappen instelwizard opnieuw",          "oobe welkom wizard configuratie"}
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
            cur.execCmd = ln.mid(5).trimmed();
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
QList<IndexedDoc> &fullTextStore()
{
    static QList<IndexedDoc> store;
    return store;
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
    auto &store = fullTextStore();
    QDirIterator it(rootDir, QDir::Files, QDirIterator::Subdirectories);
    int indexed = 0;
    while (it.hasNext() && indexed < 500) {
        const QString path = it.next();
        const QFileInfo fi(path);
        if (fi.size() <= 0 || fi.size() > 2 * 1024 * 1024) continue;
        const QString ext = fi.suffix().toLower();
        QString content;

        if (kPlainExts.contains(ext)) {
            QFile f(path);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text))
                content = QString::fromUtf8(f.read(128 * 1024));
        } else if (ext == "pdf" && !QStandardPaths::findExecutable("pdftotext").isEmpty()) {
            QProcess p;
            p.start("pdftotext", {path, "-"});
            if (p.waitForFinished(1200))
                content = QString::fromUtf8(p.readAllStandardOutput().left(128 * 1024));
        } else if ((ext == "docx" || ext == "odt") && !QStandardPaths::findExecutable("unzip").isEmpty()) {
            QProcess p;
            p.start("unzip", {"-p", path, ext == "docx" ? "word/document.xml" : "content.xml"});
            if (p.waitForFinished(1200)) {
                content = QString::fromUtf8(p.readAllStandardOutput().left(128 * 1024));
                content.remove(QRegularExpression("<[^>]+>"));
            }
        }
        if (!content.isEmpty()) {
            for (int i = store.size() - 1; i >= 0; --i) {
                if (store[i].path == path) store.removeAt(i);
            }
            store.append({path, content});
            ++indexed;
        }
    }
}

QList<FullTextHit> searchFullText(const QString &query, int maxResults)
{
    QList<FullTextHit> hits;
    const QString q = query.trimmed();
    if (q.size() < 2) return hits;

    for (const auto &doc : fullTextStore()) {
        const int pos = doc.text.indexOf(q, 0, Qt::CaseInsensitive);
        if (pos >= 0) {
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

} // namespace AppIndex
