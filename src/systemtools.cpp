#include "systemtools.h"
#include "asynctask.h"
#include "powersecurity.h"
#include "settingsui.h"
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLineEdit>
#include <QLocale>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTableWidget>
#include <QTimeEdit>
#include <QTimer>
#include <algorithm>
#include <memory>

namespace SystemTools {

using namespace SettingsUi;

static const char kHistoryName[] = "Arento Bestandsgeschiedenis";
static const char kStampFormat[] = "yyyy-MM-dd_HH-mm-ss";

// ---------------------------------------------------------------------------
// Logic
// ---------------------------------------------------------------------------
QList<RestorePoint> parseTimeshiftList(const QString &output)
{
    // "0    >  2026-12-01_10-00-01  O  Voor Arento Update"
    static const QRegularExpression line(QStringLiteral("^\\s*\\d+\\s+>\\s+(\\d{4}-\\d\\d-\\d\\d_\\d\\d-\\d\\d-\\d\\d)\\s*(.*)$"),
                                         QRegularExpression::MultilineOption);
    QList<RestorePoint> out;
    auto it = line.globalMatch(output);
    while (it.hasNext()) {
        const auto m = it.next();
        static const QRegularExpression tags(QStringLiteral("^(?:[OBHDWM]\\s+)*(?:[OBHDWM]$)?"));
        out.prepend({m.captured(1), m.captured(2).trimmed().remove(tags).trimmed()});
    }
    return out;
}

QString taskId(const QString &name)
{
    QString id = name.toLower().normalized(QString::NormalizationForm_D);
    static const QRegularExpression other(QStringLiteral("[^a-z0-9]+"));
    static const QRegularExpression marks(QStringLiteral("\\p{Mn}"));
    id.remove(marks).replace(other, QStringLiteral("-"));
    while (id.startsWith('-')) id.remove(0, 1);
    while (id.endsWith('-')) id.chop(1);
    return id.left(40);
}

static QString oneLine(QString text)
{
    return text.replace('\n', ' ').replace('\r', ' ').trimmed();
}

QString taskTimerUnit(const ScheduledTask &t)
{
    QString when;
    if (t.repeat == QLatin1String("login"))
        when = QStringLiteral("OnStartupSec=1min");
    else
        when = QStringLiteral("OnCalendar=%1*-*-* %2:00\nPersistent=true")
                   .arg(t.repeat == QLatin1String("daily") ? QString() : t.repeat + ' ', t.time.toString(QStringLiteral("HH:mm")));
    // "%" starts a specifier in unit files
    return QStringLiteral("[Unit]\nDescription=%1\n\n[Timer]\n%2\n\n[Install]\nWantedBy=timers.target\n")
        .arg(oneLine(t.name).replace('%', QLatin1String("%%")), when);
}

QString taskServiceUnit(const ScheduledTask &t)
{
    return QStringLiteral("[Unit]\nDescription=%1\n\n[Service]\nType=oneshot\nExecStart=/bin/sh \"%h/.local/share/arento/taken/%2.sh\"\n")
        .replace(QLatin1String("%2"), t.id)
        .replace(QLatin1String("%1"), oneLine(t.name).replace('%', QLatin1String("%%"))); // last: it can hold any text
}

ScheduledTask parseTaskTimer(const QString &id, const QString &unit)
{
    ScheduledTask t;
    t.id = id;
    for (const QString &line : unit.split('\n')) {
        if (line.startsWith(QLatin1String("Description="))) {
            t.name = line.mid(12).replace(QLatin1String("%%"), QLatin1String("%"));
        } else if (line.startsWith(QLatin1String("OnStartupSec="))) {
            t.repeat = QStringLiteral("login");
        } else if (line.startsWith(QLatin1String("OnCalendar="))) {
            const QStringList parts = line.mid(11).split(' ', Qt::SkipEmptyParts);
            t.repeat = parts.size() == 3 ? parts.first() : QStringLiteral("daily");
            t.time = QTime::fromString(parts.value(parts.size() - 1).left(5), QStringLiteral("HH:mm"));
        }
    }
    return t;
}

QList<PendingUpdate> parseUpgradable(const QString &output)
{
    // "firefox-esr/stable-security 128.5.0esr-1~deb12u1 amd64 [upgradable from: 128.4.0esr-1~deb12u1]"
    static const QRegularExpression line(QStringLiteral("^([a-z0-9][a-z0-9+.-]*)/\\S+ (\\S+) \\S+ \\[[^:]+: ([^\\]]+)\\]"),
                                         QRegularExpression::MultilineOption);
    QList<PendingUpdate> out;
    auto it = line.globalMatch(output);
    while (it.hasNext()) {
        const auto m = it.next();
        out << PendingUpdate{m.captured(1), m.captured(2), m.captured(3)};
    }
    return out;
}

bool isPortableSetting(const QString &key)
{
    static const QStringList prefixes{"theme/", "ui/", "taskbar/", "explorer/", "notifications/", "power/", "accessibility/", "desktop/",
                                      "gaming/", "storage/", "store/", "terminal/", "mediaplayer/", "time/", "start/", "update/"};
    static const QStringList local{"desktop/wallpaper", "desktop/slideshowFolder", "desktop/slideshowLast", "storage/lastRun",
                                   "store/lastAutoUpdate", "update/lastCheck", "update/pausedUntil", "power/hwChargeLimit"};
    if (local.contains(key) || key.contains(QLatin1String("geometry"), Qt::CaseInsensitive) || key.startsWith(QLatin1String("explorer/folder")))
        return false;
    return std::any_of(prefixes.cbegin(), prefixes.cend(), [&key](const QString &p) { return key.startsWith(p); });
}

QString historyFolder()
{
    const QString drive = settings().value("history/folder").toString();
    // The folder is made when the drive is chosen. Not there: the drive is not connected.
    const QString root = drive + '/' + QLatin1String(kHistoryName);
    return drive.isEmpty() || !QDir(root).exists() ? QString() : root;
}

QStringList historySources()
{
    QStringList out;
    const QString home = QDir::homePath();
    for (auto place : {QStandardPaths::DocumentsLocation, QStandardPaths::PicturesLocation, QStandardPaths::DesktopLocation,
                       QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation}) {
        const QString path = QDir::cleanPath(QStandardPaths::writableLocation(place));
        // A folder that is missing in the settings of the desktop is the home folder itself: too much
        if (path.startsWith(home + '/') && QDir(path).exists() && !out.contains(path))
            out << path;
    }
    return out;
}

QStringList historyRsyncArgs(const QString &source, const QString &root, const QString &stamp)
{
    const QString part = QDir(QDir::homePath()).relativeFilePath(source);
    // No owners or permissions and two seconds of room: a USB drive is often exFAT
    return {"-rt", "--modify-window=2", "--delete", "--backup", "--backup-dir=" + root + "/versies/" + stamp + '/' + part,
            "--", source + '/', root + "/huidig/" + part + '/'};
}

QList<ExplorerExtras::FileVersion> historyVersions(const QString &path, const QString &root)
{
    QList<ExplorerExtras::FileVersion> out;
    const QString part = QDir(QDir::homePath()).relativeFilePath(QFileInfo(path).absoluteFilePath());
    if (root.isEmpty() || part.startsWith(QLatin1String("..")))
        return out;
    const QFileInfo now(path);
    const auto add = [&](const QString &name, const QString &file) {
        const QFileInfo old(file);
        if (!old.exists() || old.isDir() != now.isDir())
            return;
        if (!old.isDir() && old.size() == now.size() && qAbs(old.lastModified().secsTo(now.lastModified())) <= 2)
            return; // the same as the file itself
        out.append({name, old.absoluteFilePath(), old.lastModified(), old.size()});
    };
    add(QStringLiteral("laatste back-up"), root + "/huidig/" + part);
    for (const QString &stamp : QDir(root + "/versies").entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed))
        add(stamp, root + "/versies/" + stamp + '/' + part);
    return out;
}

QStringList expiredVersions(const QStringList &folders, const QDateTime &now, int days)
{
    QStringList out;
    for (const QString &f : folders) {
        const QDateTime when = QDateTime::fromString(f, QLatin1String(kStampFormat));
        if (days > 0 && when.isValid() && when.addDays(days) < now)
            out << f;
    }
    return out;
}

// ---------------------------------------------------------------------------
// Pages
// ---------------------------------------------------------------------------
static void openTerminal(const QStringList &command)
{
    QProcess::startDetached(QStringLiteral("x-terminal-emulator"), QStringList{"-e"} + command);
}

static QLabel *addNote(QWidget *box, const QString &text)
{
    auto *l = new QLabel(text, box);
    l->setObjectName("cardMuted");
    l->setWordWrap(true);
    l->setTextFormat(Qt::PlainText);
    box->layout()->addWidget(l);
    return l;
}

QWidget *toolsPage(const std::function<void(const QString &, QWidget *)> &open)
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    struct Tool { const char *title; const char *sub; QWidget *(*make)(); };
    const Tool tools[] = {
        {"Schijfopruiming", "Caches, logboeken en oude onderdelen verwijderen", cleanupPage},
        {"Taakplanner", "Een programma of opdracht op vaste tijden starten", taskSchedulerPage},
        {"Probleemoplossers", "Netwerk, geluid, Bluetooth, printer en updates herstellen", troubleshootPage},
        {"Optionele onderdelen", "Onderdelen van Arento toevoegen of verwijderen", optionalPartsPage},
        {"Herstelpunten", "Terug naar een eerdere toestand van het systeem", restorePointsPage},
        {"USB-apparaten", "Een aangesloten apparaat in- of uitschakelen", usbDevicesPage},
        {"Configuratie-editor", "Alle instellingen van Arento en het bureaublad, voor gevorderden", configEditorPage},
    };
    for (const Tool &t : tools) {
        auto *btn = addButton(addCard(page, t.title, t.sub), "Openen");
        btn->setAccessibleName(QString("%1 openen").arg(t.title));
        QObject::connect(btn, &QPushButton::clicked, page, [open, title = QString(t.title), make = t.make] { open(title, make()); });
    }
    // Partitions of a disk in use are work for a tool that is made for it
    auto *parts = addButton(addCard(page, "Partities bewerken", "Partities maken, vergroten en formatteren met GParted"), "Openen");
    QObject::connect(parts, &QPushButton::clicked, page, [page] {
        if (!QStandardPaths::findExecutable("gparted").isEmpty() || QFile::exists("/usr/sbin/gparted"))
            QProcess::startDetached("sh", {"-c", "PATH=$PATH:/usr/sbin exec gparted"});
        else
            warn(page, "Partities bewerken", "GParted is nog niet geïnstalleerd. Dat kan bij Optionele onderdelen.");
    });
    vl->addStretch();
    return page;
}

// Asks something with a command and shows the answer in the text of the card
static void showOutput(QLabel *label, const QString &program, const QStringList &args, const QString &before)
{
    AsyncProc::run(program, args, label, [label, before](int, const QString &out, const QString &) {
        const QString answer = out.trimmed().section('\n', -1).trimmed();
        label->setText(answer.isEmpty() ? before : before + ": " + answer);
    }, 30000);
}

QWidget *cleanupPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    struct Kind { const char *title; const char *sub; const char *size; const char *clean; bool admin; };
    static const Kind kinds[] = {
        {"Gedownloade installatiebestanden", "Oude installatiebestanden", "du -sh /var/cache/apt/archives | cut -f1", "apt-get clean", true},
        {"Onderdelen die niets meer gebruikt", "Pakketten die alleen voor een verwijderd programma nodig waren",
         "LC_ALL=C apt-get -s autoremove | grep -c '^Remv' | sed 's/$/ pakket(ten)/'", "DEBIAN_FRONTEND=noninteractive apt-get -y autoremove", true},
        {"Logboeken", "Bewaart de laatste twee weken", "journalctl --disk-usage 2>/dev/null | grep -o '[0-9.]*[KMGT]' | head -n1",
         "journalctl --vacuum-time=14d", true},
        {"Geheugendumps van crashes", "Alleen nodig om een crash te onderzoeken", "du -sh /var/lib/systemd/coredump 2>/dev/null | cut -f1",
         "find /var/lib/systemd/coredump -xdev -type f -delete", true},
        {"Miniaturen", "Worden opnieuw gemaakt als je een map opent", "du -sh \"$HOME/.cache/thumbnails\" 2>/dev/null | cut -f1",
         "find \"$HOME/.cache/thumbnails\" -xdev -type f -delete", false},
        {"Kaarten", "Opgeslagen stukken van de kaart", "du -sh \"$HOME/.cache/arento/tiles\" 2>/dev/null | cut -f1",
         "find \"$HOME/.cache/arento/tiles\" -xdev -type f -delete", false},
        {"Ongebruikte Flatpak-onderdelen", "Gedeelde onderdelen zonder app", "", "flatpak uninstall --user --unused -y --noninteractive", false},
    };
    for (const Kind &k : kinds) {
        QLabel *status = nullptr;
        auto *btn = addButton(addCard(page, k.title, k.sub, &status), "Opruimen");
        btn->setAccessibleName(QString("%1 opruimen").arg(k.title));
        const auto measure = [status, sub = QString(k.sub), size = QString(k.size)] {
            if (!size.isEmpty())
                showOutput(status, "sh", {"-c", size}, sub);
        };
        measure();
        QObject::connect(btn, &QPushButton::clicked, page, [page, btn, status, measure, clean = QString(k.clean), admin = k.admin] {
            if (clean.contains("autoremove")
                && QMessageBox::question(page, "Schijfopruiming", "Hiermee verwijder je programma-onderdelen die niet meer nodig zijn. Doorgaan?") != QMessageBox::Yes)
                return;
            btn->setEnabled(false);
            QStringList args{"-c", clean};
            if (admin)
                args.prepend("sh");
            AsyncProc::run(admin ? "pkexec" : "sh", args, status, [btn, status, measure](int code, const QString &, const QString &err) {
                btn->setEnabled(true);
                if (code == 0)
                    measure();
                else
                    status->setText(firstLine(err, "Niet opgeruimd"));
            }, 600000);
        });
    }
    vl->addStretch();
    return page;
}

QWidget *troubleshootPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    // Each script prints one line for each check, and repairs what it can
    struct Trouble { const char *title; const char *sub; const char *user; const char *admin; };
    static const Trouble troubles[] = {
        {"Netwerk en internet", "Geen verbinding of websites openen niet",
         "gw=$(ip route | awk '/^default/{print $3; exit}'); "
         "[ -n \"$gw\" ] && echo 'Verbonden met een router' || echo 'Geen verbinding met een router'; "
         "[ -n \"$gw\" ] && { ping -c1 -W2 \"$gw\" >/dev/null 2>&1 && echo 'De router antwoordt' || echo 'De router antwoordt niet'; }; "
         "getent hosts debian.org >/dev/null && echo 'Namen van websites worden gevonden' || echo 'Namen van websites worden niet gevonden (DNS)'",
         "systemctl restart NetworkManager && echo 'Netwerk opnieuw gestart'"},
        {"Geluid", "Je hoort niets of de microfoon werkt niet",
         "systemctl --user restart pipewire pipewire-pulse wireplumber 2>/dev/null && echo 'Geluid opnieuw gestart'; sleep 1; "
         "pactl set-sink-mute @DEFAULT_SINK@ 0 2>/dev/null && echo 'Dempen is uitgezet'; "
         "n=$(pactl list short sinks 2>/dev/null | grep -vc auto_null); echo \"$n uitvoerapparaat(en) gevonden\"", ""},
        {"Bluetooth", "Een apparaat koppelt of verbindt niet",
         "rfkill unblock bluetooth 2>/dev/null; bluetoothctl show 2>/dev/null | grep -q Controller && echo 'Bluetooth-adapter gevonden' || echo 'Geen Bluetooth-adapter gevonden'",
         "systemctl restart bluetooth && echo 'Bluetooth opnieuw gestart'"},
        {"Printer", "Een document blijft in de wachtrij staan",
         "lpstat -p 2>/dev/null | grep -q . && echo 'Printer gevonden' || echo 'Er is geen printer toegevoegd'",
         "systemctl restart cups && for p in $(lpstat -e 2>/dev/null); do cupsenable \"$p\"; done; echo 'Afdrukken opnieuw gestart'"},
        {"Arento Update", "Updates installeren mislukt", "df -h / | awk 'NR==2{print $4 \" vrij op de systeemschijf\"}'",
         "export DEBIAN_FRONTEND=noninteractive; dpkg --force-confdef --force-confold --configure -a && "
         "apt-get -y -f install && apt-get update && echo 'Pakketten hersteld'"},
        {"Bureaublad en taakbalk", "Pictogrammen of sneltoetsen reageren niet goed",
         "update-desktop-database \"$HOME/.local/share/applications\" 2>/dev/null; fc-cache -f && echo 'Lettertypen en apps opnieuw ingelezen'", ""},
    };
    for (const Trouble &t : troubles) {
        QLabel *status = nullptr;
        auto *btn = addButton(addCard(page, t.title, t.sub, &status), "Oplossen");
        btn->setAccessibleName(QString("Problemen oplossen: %1").arg(t.title));
        QObject::connect(btn, &QPushButton::clicked, page, [btn, status, user = QString(t.user), admin = QString(t.admin)] {
            btn->setEnabled(false);
            status->setText("Bezig met controleren...");
            AsyncProc::run("sh", {"-c", user}, status, [btn, status, admin](int, const QString &found, const QString &) {
                status->setText(found.trimmed());
                if (admin.isEmpty()) {
                    btn->setEnabled(true);
                    return;
                }
                AsyncProc::run("pkexec", {"sh", "-c", admin}, status, [btn, status, found](int code, const QString &out, const QString &err) {
                    btn->setEnabled(true);
                    status->setText((found.trimmed() + '\n' + (code == 0 ? out.trimmed().section('\n', -1) : firstLine(err, "Herstellen is niet uitgevoerd"))).trimmed());
                }, 600000);
            }, 30000);
        });
    }
    vl->addStretch();
    return page;
}

static QString taskFolder() { return QDir::homePath() + "/.config/systemd/user"; }
static QString taskScript(const QString &id) { return QDir::homePath() + "/.local/share/arento/taken/" + id + ".sh"; }

static bool writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}

QWidget *taskSchedulerPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    const QStringList days{"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    const QStringList labels{"Elke dag", "Bij aanmelden", "Elke maandag", "Elke dinsdag", "Elke woensdag", "Elke donderdag",
                             "Elke vrijdag", "Elke zaterdag", "Elke zondag"};
    const QStringList repeats = QStringList{"daily", "login"} + days;
    auto *form = new QWidget(page);
    form->setObjectName("card");
    auto *fl = new QFormLayout(form);
    fl->setContentsMargins(16, 12, 16, 12);
    auto *name = new QLineEdit(form);
    name->setPlaceholderText("Back-up van foto's");
    auto *command = new QLineEdit(form);
    command->setPlaceholderText("rsync -a ~/Afbeeldingen /media/usb/");
    auto *repeat = new QComboBox(form);
    repeat->addItems(labels);
    auto *time = new QTimeEdit(QTime(20, 0), form);
    time->setDisplayFormat("HH:mm");
    auto *add = new QPushButton("Taak maken", form);
    add->setObjectName("secondaryBtn");
    fl->addRow("Naam", name);
    fl->addRow("Opdracht", command);
    fl->addRow("Wanneer", repeat);
    fl->addRow("Tijd", time);
    fl->addRow(add);
    vl->addWidget(form);
    QObject::connect(repeat, &QComboBox::currentIndexChanged, time, [time](int i) { time->setEnabled(i != 1); });

    auto *listBox = new QWidget(page);
    stack(listBox);
    vl->addWidget(listBox);
    vl->addStretch();
    auto refresh = std::make_shared<std::function<void()>>();
    *refresh = [page, listBox, labels, repeats, weak = std::weak_ptr<std::function<void()>>(refresh)] {
        clearLayout(listBox->layout());
        const QStringList files = QDir(taskFolder()).entryList({"arento-task-*.timer"}, QDir::Files, QDir::Name);
        if (files.isEmpty())
            addCard(listBox, "Nog geen taken", "Een taak werkt zolang je bent aangemeld; een gemiste taak volgt bij de volgende aanmelding");
        for (const QString &file : files) {
            QFile f(taskFolder() + '/' + file);
            if (!f.open(QIODevice::ReadOnly))
                continue;
            const QString id = file.mid(12, file.size() - 18);
            const ScheduledTask t = parseTaskTimer(id, QString::fromUtf8(f.readAll()));
            QFile script(taskScript(id));
            const QString cmd = script.open(QIODevice::ReadOnly) ? QString::fromUtf8(script.readAll()).trimmed() : QString();
            const QString when = labels.value(int(repeats.indexOf(t.repeat)), t.repeat) + (t.time.isValid() ? " om " + t.time.toString("HH:mm") : QString());
            QLabel *status = nullptr;
            auto *row = addCard(listBox, t.name, when + "\n" + cmd, &status);
            auto *run = addButton(row, "Nu uitvoeren");
            auto *remove = addButton(row, "Verwijderen");
            QObject::connect(run, &QPushButton::clicked, page, [status, id, run] {
                run->setEnabled(false);
                AsyncProc::run("systemctl", {"--user", "start", "arento-task-" + id + ".service"}, status, [status, run](int code, const QString &, const QString &) {
                    run->setEnabled(true);
                    status->setText(code == 0 ? "Uitgevoerd" : "De opdracht gaf een fout. Kijk in Logboeken voor de reden.");
                });
            });
            QObject::connect(remove, &QPushButton::clicked, page, [page, id, name = t.name, weak] {
                if (QMessageBox::question(page, "Taakplanner", QString("De taak '%1' verwijderen?").arg(name.toHtmlEscaped())) != QMessageBox::Yes)
                    return;
                AsyncProc::run("systemctl", {"--user", "disable", "--now", "arento-task-" + id + ".timer"}, page, [id, weak](int, const QString &, const QString &) {
                    QFile::remove(taskFolder() + "/arento-task-" + id + ".timer");
                    QFile::remove(taskFolder() + "/arento-task-" + id + ".service");
                    QFile::remove(taskScript(id));
                    QProcess::startDetached("systemctl", {"--user", "daemon-reload"});
                    if (auto again = weak.lock())
                        (*again)();
                });
            });
        }
    };
    (*refresh)();
    QObject::connect(add, &QPushButton::clicked, page, [=] {
        ScheduledTask t;
        t.name = name->text().trimmed();
        t.id = taskId(t.name);
        t.command = command->text().trimmed();
        t.repeat = repeats.value(repeat->currentIndex());
        t.time = time->time();
        if (t.id.isEmpty() || t.command.isEmpty()) {
            warn(page, "Taakplanner", "Vul een naam en een opdracht in.");
            return;
        }
        const QString unit = taskFolder() + "/arento-task-" + t.id;
        if (QFile::exists(unit + ".timer")) {
            warn(page, "Taakplanner", "Er is al een taak met deze naam.");
            return;
        }
        if (!writeFile(taskScript(t.id), (t.command + '\n').toUtf8()) || !writeFile(unit + ".service", taskServiceUnit(t).toUtf8())
            || !writeFile(unit + ".timer", taskTimerUnit(t).toUtf8())) {
            warn(page, "Taakplanner", "De taak kon niet worden opgeslagen.");
            return;
        }
        AsyncProc::run("sh", {"-c", "systemctl --user daemon-reload && systemctl --user enable --now \"$1\"", "sh", "arento-task-" + t.id + ".timer"}, page,
                       [=](int code, const QString &, const QString &err) {
            if (code != 0)
                warn(page, "Taakplanner", "De taak is opgeslagen maar niet ingeschakeld: " + firstLine(err, "onbekende fout"));
            name->clear();
            command->clear();
            (*refresh)();
        });
    });
    return page;
}

QWidget *optionalPartsPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    struct Part { const char *package; const char *title; const char *sub; };
    static const Part parts[] = {
        {"timeshift", "Herstelpunten", "Terug naar een eerdere toestand van het systeem"},
        {"clamav", "Virusscanner", "Bestanden en downloads controleren"},
        {"orca", "Verteller", "Leest voor wat er op het scherm staat"},
        {"brltty", "Brailleleesregel", "Voor een aangesloten leesregel"},
        {"tesseract-ocr-nld", "Tekst uit beeld", "Tekstherkenning in het Nederlands"},
        {"zbar-tools", "QR-codes", "Codes lezen met de Camera-app"},
        {"ffmpegthumbnailer", "Voorbeelden van video's", "Meer soorten video's in andere bestandsbeheerders"},
        {"heif-thumbnailer", "Voorbeelden van HEIC-foto's", "Foto's van een iPhone in Verkenner"},
        {"kdeconnect", "Telefoonkoppeling", "Meldingen, berichten en bestanden van je telefoon"},
        {"scrcpy", "Telefoonscherm", "Een Android-telefoon bedienen vanaf de pc"},
        {"wine", "Windows-programma's", "Programma's voor Windows (.exe) starten"},
        {"gamemode", "Spelmodus", "Meer rekenkracht voor games"},
        {"gamescope", "Spelvenster", "Games op volledig scherm met opschaling"},
        {"gparted", "Partitiebeheer", "Partities maken, vergroten en formatteren"},
        {"smartmontools", "Schijfgezondheid", "Gezondheid van schijven lezen"},
        {"sane-utils", "Scannen", "Voor scanners en all-in-one-printers"},
        {"distrobox", "Andere Linux-omgevingen", "Een tweede distributie in Terminal"},
        {"virt-manager", "Virtuele machines", "Een heel besturingssysteem in een venster"},
        {"thunderbird", "E-mail en agenda", "Postvak, agenda en contacten met synchronisatie"},
        {"aisleriot", "Patience", "Kaartspellen"},
        {"kdenlive", "Video-editor", "Video's knippen en monteren"},
    };
    QStringList query{"-W", "-f", "${Package} ${db:Status-Abbrev}\\n"};
    auto rows = std::make_shared<QHash<QString, QPointer<QPushButton>>>();
    for (const Part &p : parts) {
        query << p.package;
        QLabel *status = nullptr;
        auto *btn = addButton(addCard(page, p.title, p.sub, &status), "Installeren");
        btn->setAccessibleName(QString("%1 installeren").arg(p.title));
        btn->setEnabled(false); // until it is known what is installed
        rows->insert(p.package, btn);
        QObject::connect(btn, &QPushButton::clicked, page, [page, btn, status, package = QString(p.package), title = QString(p.title), sub = QString(p.sub)] {
            const bool remove = btn->property("installed").toBool();
            if (remove && QMessageBox::question(page, "Optionele onderdelen", QString("%1 verwijderen?").arg(title)) != QMessageBox::Yes)
                return;
            btn->setEnabled(false);
            status->setText(remove ? "Bezig met verwijderen..." : "Bezig met installeren...");
            AsyncProc::run("pkexec", {"env", "DEBIAN_FRONTEND=noninteractive", "apt-get", "-y", remove ? "remove" : "install", package}, status,
                           [btn, status, remove, sub](int code, const QString &, const QString &err) {
                btn->setEnabled(true);
                status->setText(code == 0 ? sub : firstLine(err, "Niet gewijzigd"));
                if (code == 0) {
                    btn->setProperty("installed", !remove);
                    btn->setText(remove ? "Installeren" : "Verwijderen");
                }
            }, 1800000);
        });
    }
    AsyncProc::run("dpkg-query", query, page, [rows](int, const QString &out, const QString &) {
        for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
            QPushButton *btn = rows->value(line.section(' ', 0, 0));
            if (btn && line.section(' ', 1).startsWith("ii")) {
                btn->setProperty("installed", true);
                btn->setText("Verwijderen");
            }
        }
        for (const auto &btn : std::as_const(*rows)) {
            if (btn)
                btn->setEnabled(true);
        }
    }, 15000);
    vl->addStretch();
    return page;
}

QWidget *configEditorPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    addNote(page, "Een verkeerde waarde kan ervoor zorgen dat iets niet meer werkt. Dubbelklik op een regel om die te wijzigen.");
    auto *search = new QLineEdit(page);
    search->setPlaceholderText("Zoeken op naam of waarde");
    search->setClearButtonEnabled(true);
    vl->addWidget(search);
    auto *table = new QTableWidget(0, 3, page);
    table->setHorizontalHeaderLabels({"Bron", "Naam", "Waarde"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->setMinimumHeight(420);
    vl->addWidget(table, 1);
    const auto addRow = [table](const QString &source, const QString &key, const QString &value) {
        const int row = table->rowCount();
        table->insertRow(row);
        table->setItem(row, 0, new QTableWidgetItem(source));
        table->setItem(row, 1, new QTableWidgetItem(key));
        table->setItem(row, 2, new QTableWidgetItem(value));
    };
    const QSettings cfg = settings();
    for (const QString &key : cfg.allKeys()) {
        const QVariant v = cfg.value(key);
        if (!key.startsWith("security/") && v.canConvert<QString>()) // the hash of the PIN stays out of sight
            addRow("Arento", key, v.toString());
    }
    const auto filter = [table, search] {
        const QString q = search->text().trimmed();
        for (int r = 0; r < table->rowCount(); ++r)
            table->setRowHidden(r, !table->item(r, 1)->text().contains(q, Qt::CaseInsensitive) && !table->item(r, 2)->text().contains(q, Qt::CaseInsensitive));
    };
    AsyncProc::run("gsettings", {"list-recursively"}, page, [addRow, filter](int, const QString &out, const QString &) {
        for (const QString &line : out.split('\n', Qt::SkipEmptyParts))
            addRow(line.section(' ', 0, 0), line.section(' ', 1, 1), line.section(' ', 2));
        filter();
    }, 15000);
    QObject::connect(search, &QLineEdit::textChanged, page, filter);
    QObject::connect(table, &QTableWidget::cellDoubleClicked, page, [page, table](int row, int) {
        const QString source = table->item(row, 0)->text(), key = table->item(row, 1)->text();
        bool ok = false;
        const QString value = QInputDialog::getText(page, "Waarde wijzigen", source + "  " + key, QLineEdit::Normal, table->item(row, 2)->text(), &ok);
        if (!ok)
            return;
        if (source == "Arento") {
            settings().setValue(key, value);
            table->item(row, 2)->setText(value);
            return;
        }
        AsyncProc::run("gsettings", {"set", source, key, value}, table, [page, table, row, value](int code, const QString &, const QString &err) {
            if (code == 0)
                table->item(row, 2)->setText(value);
            else
                warn(page, "Configuratie-editor", firstLine(err, "De waarde is niet gewijzigd"));
        }, 5000);
    });
    return page;
}

QWidget *optionalUpdatesPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    QLabel *status = nullptr;
    auto *install = addButton(addCard(page, "Updates apart kiezen", "Zoeken naar updates...", &status), "Gekozen installeren");
    install->setEnabled(false);
    auto *listBox = new QWidget(page);
    stack(listBox);
    vl->addWidget(listBox);
    vl->addStretch();
    auto boxes = std::make_shared<QList<QPointer<QCheckBox>>>();
    AsyncProc::run("env", {"LC_ALL=C", "apt", "list", "--upgradable"}, page, [=](int, const QString &out, const QString &) {
        const auto updates = parseUpgradable(out);
        status->setText(updates.isEmpty() ? "Er zijn geen updates van het systeem" : QString("%1 update(s) gevonden").arg(updates.size()));
        install->setEnabled(!updates.isEmpty());
        for (const PendingUpdate &u : updates) {
            auto *box = new QCheckBox(QString("%1   %2 → %3").arg(u.package, u.oldVersion, u.version), listBox);
            box->setProperty("package", u.package);
            listBox->layout()->addWidget(box);
            *boxes << box;
        }
    }, 30000);
    QObject::connect(install, &QPushButton::clicked, page, [=] {
        QStringList packages;
        for (const auto &box : std::as_const(*boxes)) {
            if (box && box->isChecked())
                packages << box->property("package").toString();
        }
        if (packages.isEmpty()) {
            status->setText("Kies eerst een of meer updates");
            return;
        }
        install->setEnabled(false);
        status->setText("Bezig met installeren...");
        AsyncProc::run("pkexec", QStringList{"env", "DEBIAN_FRONTEND=noninteractive", "apt-get", "-y", "-o", "Dpkg::Options::=--force-confdef",
                                             "-o", "Dpkg::Options::=--force-confold", "install", "--only-upgrade"} + packages, page,
                       [=](int code, const QString &, const QString &err) {
            install->setEnabled(true);
            status->setText(code == 0 ? "De gekozen updates zijn geïnstalleerd" : firstLine(err, "Niet geïnstalleerd"));
            for (const auto &box : std::as_const(*boxes)) {
                if (code == 0 && box && box->isChecked()) {
                    box->setChecked(false);
                    box->hide();
                }
            }
        }, 1800000);
    });
    return page;
}

QWidget *restorePointsPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    QLabel *status = nullptr;
    auto *show = addButton(addCard(page, "Herstelpunten van het systeem", "Je persoonlijke bestanden blijven zoals ze zijn", &status), "Tonen");
    auto *listBox = new QWidget(page);
    stack(listBox);
    vl->addWidget(listBox);
    vl->addStretch();
    QObject::connect(show, &QPushButton::clicked, page, [=] {
        if (QStandardPaths::findExecutable("timeshift").isEmpty()) {
            status->setText("Herstelpunten zijn nog niet beschikbaar. Voeg ze toe bij Optionele onderdelen.");
            return;
        }
        show->setEnabled(false);
        AsyncProc::run("pkexec", {"timeshift", "--list"}, page, [=](int code, const QString &out, const QString &err) {
            show->setEnabled(true);
            clearLayout(listBox->layout());
            const auto points = parseTimeshiftList(out);
            status->setText(code != 0 ? firstLine(err, "De lijst kon niet worden gelezen")
                            : points.isEmpty() ? QString("Er zijn nog geen herstelpunten") : QString("%1 herstelpunt(en)").arg(points.size()));
            for (const RestorePoint &p : points) {
                auto *restore = addButton(addCard(listBox, p.name, p.comment.isEmpty() ? QString("Automatisch gemaakt") : p.comment), "Terugzetten");
                QObject::connect(restore, &QPushButton::clicked, page, [page, name = p.name] {
                    if (QMessageBox::warning(page, "Systeemherstel",
                                             QString("Het systeem gaat terug naar %1. Programma's en updates van daarna verdwijnen en de pc start opnieuw op. "
                                                     "Sla eerst je werk op.").arg(name),
                                             QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes)
                        openTerminal({"sudo", "timeshift", "--restore", "--snapshot", name}); // Timeshift asks for the last details itself
                });
            }
        }, 60000);
    });
    return page;
}

QWidget *usbDevicesPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    addNote(page, "Een uitgeschakeld apparaat werkt weer na inschakelen, opnieuw aansluiten of herstarten.");
    const QDir devices("/sys/bus/usb/devices");
    const auto read = [&devices](const QString &file) {
        QFile f(devices.filePath(file));
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
    };
    int shown = 0;
    static const QRegularExpression device(QStringLiteral("^[0-9]+-[0-9]+(\\.[0-9]+)*$"));
    for (const QString &id : devices.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (!device.match(id).hasMatch() || read(id + "/bDeviceClass") == "09") // 09: a hub
            continue;
        const QString product = read(id + "/product"), maker = read(id + "/manufacturer");
        const bool on = read(id + "/authorized") != "0";
        bool input = false; // keyboard or mouse
        for (const QString &part : devices.entryList({id + ":*"}, QDir::Dirs))
            input = input || read(part + "/bInterfaceClass") == "03";
        QLabel *status = nullptr;
        auto *btn = addButton(addCard(page, product.isEmpty() ? QString("USB-apparaat %1").arg(read(id + "/idVendor") + ':' + read(id + "/idProduct")) : product,
                                      maker + (input ? " (toetsenbord of muis)" : ""), &status), on ? "Uitschakelen" : "Inschakelen");
        btn->setProperty("on", on);
        ++shown;
        QObject::connect(btn, &QPushButton::clicked, page, [page, btn, status, id, input] {
            const bool now = btn->property("on").toBool();
            if (now && input && QMessageBox::warning(page, "USB-apparaten", "Dit is een toetsenbord of muis. Zonder dit apparaat kun je de pc misschien niet meer bedienen. Toch uitschakelen?",
                                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                return;
            btn->setEnabled(false);
            AsyncProc::run("pkexec", {"sh", "-c", "echo \"$2\" > \"/sys/bus/usb/devices/$1/authorized\"", "sh", id, now ? "0" : "1"}, status,
                           [btn, status, now](int code, const QString &, const QString &err) {
                btn->setEnabled(true);
                if (code != 0) {
                    status->setText(firstLine(err, "Niet gewijzigd"));
                    return;
                }
                btn->setProperty("on", !now);
                btn->setText(now ? "Inschakelen" : "Uitschakelen");
                status->setText(now ? "Uitgeschakeld" : "Ingeschakeld");
            }, 60000);
        });
    }
    if (shown == 0)
        addCard(page, "Geen USB-apparaten", "Er is niets aangesloten");
    vl->addStretch();
    return page;
}

QWidget *privacyLogPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    addNote(page, "Welke apps de microfoon of camera hebben gebruikt. Arento kijkt elke paar seconden; heel kort gebruik kan ontbreken.");
    bool any = false;
    for (int back = 0; back < 7; ++back) {
        const QDate day = QDate::currentDate().addDays(-back);
        auto events = PowerSecurity::PrivacyAuditLog::eventsForDate(day);
        std::reverse(events.begin(), events.end());
        for (const auto &e : events) {
            addCard(page, e.appName.isEmpty() ? QString("Onbekende app") : e.appName,
                    (e.resource == "camera" ? QString("Camera") : QString("Microfoon")) + ", " + QLocale().toString(e.timestamp, QLocale::ShortFormat));
            any = true;
        }
    }
    if (!any)
        addCard(page, "Geen gebruik gezien", "In de afgelopen zeven dagen");
    vl->addStretch();
    return page;
}

// ---------------------------------------------------------------------------
// Cards
// ---------------------------------------------------------------------------
QWidget *updatePauseCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Updates pauzeren", "", &status);
    auto *weeks = addCombo(row, {"1 week", "2 weken", "3 weken", "4 weken", "5 weken"}, 0, "Updates pauzeren");
    auto *btn = addButton(row, "Pauzeren");
    const auto show = [status, btn, weeks] {
        const QDate until = settings().value("update/pausedUntil").toDate();
        const bool paused = until.isValid() && until > QDate::currentDate();
        status->setText(paused ? "Gepauzeerd tot " + QLocale().toString(until, QLocale::LongFormat)
                               : QString("Arento werkt apps vanzelf bij. Updates van het systeem starten alleen als jij dat kiest."));
        btn->setText(paused ? "Hervatten" : "Pauzeren");
        weeks->setVisible(!paused);
    };
    show();
    QObject::connect(btn, &QPushButton::clicked, box, [weeks, show] {
        const QDate until = settings().value("update/pausedUntil").toDate();
        if (until.isValid() && until > QDate::currentDate())
            settings().remove("update/pausedUntil");
        else
            settings().setValue("update/pausedUntil", QDate::currentDate().addDays(7 * (weeks->currentIndex() + 1)));
        show();
    });
    return box;
}

QWidget *fileHistoryCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Bestandsgeschiedenis", "", &status);
    auto *choose = addButton(row, "Station kiezen");
    auto *off = addButton(row, "Uitzetten");
    const auto show = [status, off] {
        const QSettings cfg = settings();
        const QString folder = cfg.value("history/folder").toString();
        const QDateTime last = cfg.value("history/last").toDateTime();
        off->setVisible(!folder.isEmpty());
        status->setText(folder.isEmpty() ? QString("Bewaart automatisch oudere versies van je bestanden op een ander station. Terugzetten kan via Eigenschappen, Vorige versies.")
                        : historyFolder().isEmpty() ? QString("Het station %1 is niet aangesloten").arg(folder)
                        : QString("Aan, op %1. Laatste keer: %2").arg(folder, last.isValid() ? QLocale().toString(last, QLocale::ShortFormat) : QString("nog niet")));
    };
    show();
    QObject::connect(choose, &QPushButton::clicked, box, [box, show] {
        const QString user = qEnvironmentVariable("USER");
        const QString start = QDir("/media/" + user).exists() ? "/media/" + user : QDir::homePath();
        const QString dir = QFileDialog::getExistingDirectory(box, "Station voor bestandsgeschiedenis", start);
        if (dir.isEmpty())
            return;
        const QString chosen = QFileInfo(dir).canonicalFilePath();
        for (const QString &source : historySources()) {
            const QString real = QFileInfo(source).canonicalFilePath();
            if (chosen == real || chosen.startsWith(real + '/')) {
                warn(box, "Bestandsgeschiedenis", "Kies een plaats buiten je eigen mappen, het liefst een ander station.");
                return;
            }
        }
        if (!QDir().mkpath(chosen + '/' + QLatin1String(kHistoryName))) {
            warn(box, "Bestandsgeschiedenis", "Op deze plaats kun je niet schrijven.");
            return;
        }
        settings().setValue("history/folder", chosen);
        settings().remove("history/last"); // the first copy starts within an hour
        show();
    });
    QObject::connect(off, &QPushButton::clicked, box, [show] {
        settings().remove("history/folder"); // the copies stay on the drive
        show();
    });
    const QList<int> hours{1, 3, 6, 12, 24};
    auto *every = addCombo(addCard(box, "Hoe vaak", "Alleen gewijzigde bestanden worden gekopieerd"), {"Elk uur", "Elke 3 uur", "Elke 6 uur", "Elke 12 uur", "Elke dag"},
                           int(hours.indexOf(settings().value("history/hours", 1).toInt())), "Hoe vaak bestandsgeschiedenis");
    QObject::connect(every, &QComboBox::currentIndexChanged, box, [hours](int i) { settings().setValue("history/hours", hours.value(i, 1)); });
    const QList<int> days{0, 30, 90, 365};
    auto *keep = addCombo(addCard(box, "Versies bewaren", "Oudere versies worden van het station verwijderd"), {"Altijd", "1 maand", "3 maanden", "1 jaar"},
                          int(days.indexOf(settings().value("history/keepDays", 0).toInt())), "Versies bewaren");
    QObject::connect(keep, &QComboBox::currentIndexChanged, box, [days](int i) { settings().setValue("history/keepDays", days.value(i)); });
    return box;
}

QWidget *transferCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Instellingen meenemen", "Thema, taakbalk, Verkenner en andere voorkeuren naar een andere pc. Zonder wachtwoorden of pincode.", &status);
    auto *save = addButton(row, "Opslaan");
    auto *load = addButton(row, "Openen");
    QObject::connect(save, &QPushButton::clicked, box, [box, status] {
        const QString path = QFileDialog::getSaveFileName(box, "Instellingen opslaan", QDir::homePath() + "/arento-instellingen.ini", "Instellingen (*.ini)");
        if (path.isEmpty())
            return;
        QFile::remove(path); // the dialog has asked; QSettings would add to the old file
        QSettings out(path, QSettings::IniFormat);
        const QSettings cfg = settings();
        for (const QString &key : cfg.allKeys()) {
            if (isPortableSetting(key))
                out.setValue(key, cfg.value(key));
        }
        out.sync();
        status->setText(out.status() == QSettings::NoError ? "Opgeslagen als " + QFileInfo(path).fileName() : QString("Opslaan is mislukt"));
    });
    QObject::connect(load, &QPushButton::clicked, box, [box, status] {
        const QString path = QFileDialog::getOpenFileName(box, "Instellingen openen", QDir::homePath(), "Instellingen (*.ini)");
        if (path.isEmpty())
            return;
        const QSettings in(path, QSettings::IniFormat);
        QSettings cfg = settings();
        int count = 0;
        for (const QString &key : in.allKeys()) {
            if (isPortableSetting(key)) { // a file from elsewhere cannot set anything else
                cfg.setValue(key, in.value(key));
                ++count;
            }
        }
        status->setText(count == 0 ? QString("In dit bestand staan geen instellingen van Arento")
                                   : QString("%1 instellingen overgenomen. Meld je opnieuw aan om alles te zien.").arg(count));
    });
    return box;
}

QWidget *advancedStartCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const bool uefi = QDir("/sys/firmware/efi").exists();
    QLabel *status = nullptr;
    auto *btn = addButton(addCard(box, "Geavanceerd opstarten", uefi ? "Opnieuw opstarten naar de firmware-instellingen (UEFI)" : "Deze pc heeft geen UEFI", &status), "Nu opnieuw opstarten");
    btn->setEnabled(uefi);
    QObject::connect(btn, &QPushButton::clicked, box, [box, status] {
        if (QMessageBox::warning(box, "Geavanceerd opstarten", "De pc start nu opnieuw op. Sla eerst je werk op.", QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Ok)
            return;
        AsyncProc::run("systemctl", {"reboot", "--firmware-setup"}, status, [status](int code, const QString &, const QString &err) {
            if (code != 0)
                status->setText(firstLine(err, "Deze pc ondersteunt dit niet"));
        }, 60000);
    });
    return box;
}

QWidget *batteryCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const QStringList batteries = QDir("/sys/class/power_supply").entryList({"BAT*"}, QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &battery : batteries) {
        const auto read = [&battery](const char *file) {
            QFile f("/sys/class/power_supply/" + battery + '/' + QLatin1String(file));
            return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
        };
        // In energy (µWh) or charge (µAh), depending on the driver
        const bool energy = !read("energy_full").isEmpty();
        const qint64 full = read(energy ? "energy_full" : "charge_full").toLongLong();
        const qint64 design = read(energy ? "energy_full_design" : "charge_full_design").toLongLong();
        const int cycles = read("cycle_count").toInt();
        if (full <= 0 || design <= 0)
            continue;
        const int health = qBound(0, qRound(100.0 * double(full) / double(design)), 100);
        addCard(box, batteries.size() > 1 ? "Accugezondheid (" + battery + ")" : QString("Accugezondheid"),
                QString("%1% van de oorspronkelijke capaciteit%2").arg(health).arg(cycles > 0 ? QString(", %1 keer opgeladen").arg(cycles) : QString()));
    }
    if (!batteries.isEmpty()) {
        const QList<int> limits{0, 10, 20, 30, 50};
        auto *cb = addCombo(addCard(box, "Energiebesparing vanzelf inschakelen", "Op accu, en weer uit zodra je oplaadt"),
                            {"Nooit", "Bij 10%", "Bij 20%", "Bij 30%", "Bij 50%"},
                            int(limits.indexOf(settings().value("power/autoSaverPercent", 0).toInt())), "Energiebesparing vanzelf inschakelen");
        QObject::connect(cb, &QComboBox::currentIndexChanged, box, [limits](int i) { settings().setValue("power/autoSaverPercent", limits.value(i)); });
    }
    return box;
}

QWidget *virusCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const bool scanner = !QStandardPaths::findExecutable("clamscan").isEmpty();
    const QString missing = QStringLiteral("Hiervoor is de virusscanner nodig: Systeem, Systeembeheer, Optionele onderdelen");
    auto *downloads = addCombo(addCard(box, "Nieuwe downloads controleren", scanner ? QString("Scant elk nieuw bestand in Downloads. Een bedreiging gaat naar quarantaine.") : missing),
                               {"Uit", "Aan"}, settings().value("security/watchDownloads", false).toBool() ? 1 : 0, "Nieuwe downloads controleren");
    downloads->setEnabled(scanner);
    QObject::connect(downloads, &QComboBox::currentIndexChanged, box, [](int i) { settings().setValue("security/watchDownloads", i == 1); });
    const QList<int> days{0, 1, 7, 30};
    auto *plan = addCombo(addCard(box, "Volledige scan plannen", scanner ? QString("Scant je hele persoonlijke map op de achtergrond") : missing),
                          {"Nooit", "Elke dag", "Elke week", "Elke maand"}, int(days.indexOf(settings().value("security/scanDays", 0).toInt())), "Volledige scan plannen");
    plan->setEnabled(scanner);
    QObject::connect(plan, &QComboBox::currentIndexChanged, box, [days](int i) { settings().setValue("security/scanDays", days.value(i)); });
    return box;
}

QWidget *cameraBlockCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const QString path = QStringLiteral("/etc/modprobe.d/arento-camera.conf");
    QLabel *status = nullptr;
    auto *btn = addButton(addCard(box, "Camera voor alle apps", "", &status), "");
    const auto show = [btn, status, path] {
        const bool blocked = QFile::exists(path);
        status->setText(blocked ? "Uitgeschakeld: geen enkel programma kan een USB-camera gebruiken" : "Aan. Uitschakelen geldt voor elk programma, niet alleen voor de Camera-app.");
        btn->setText(blocked ? "Inschakelen" : "Uitschakelen");
    };
    show();
    QObject::connect(btn, &QPushButton::clicked, box, [=] {
        const bool blocked = QFile::exists(path);
        btn->setEnabled(false);
        const QString script = blocked ? QStringLiteral("rm -f \"$1\" && modprobe uvcvideo")
            : QStringLiteral("printf 'install uvcvideo /bin/false\\n' > \"$1\" && chmod 644 \"$1\" && { ! lsmod | grep -q '^uvcvideo' || modprobe -r uvcvideo; }");
        AsyncProc::run("pkexec", {"sh", "-c", script, "sh", path}, status, [btn, status, show](int code, const QString &, const QString &err) {
            btn->setEnabled(true);
            show();
            if (code != 0) // the file is there, but a program still uses the camera
                status->setText(QFile::exists("/etc/modprobe.d/arento-camera.conf") ? QString("Een programma gebruikt de camera nog. Uitgeschakeld na opnieuw opstarten.")
                                                                                     : firstLine(err, "Niet gewijzigd"));
        }, 60000);
    });
    return box;
}

} // namespace SystemTools

// ---------------------------------------------------------------------------
// SystemGuard
// ---------------------------------------------------------------------------
SystemGuard::SystemGuard(QObject *parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
    , m_downloadTimer(new QTimer(this))
    , m_watchingSince(QDateTime::currentDateTime())
{
    connect(m_timer, &QTimer::timeout, this, &SystemGuard::check);
    m_timer->start(5 * 60 * 1000);
    QTimer::singleShot(2 * 60 * 1000, this, &SystemGuard::check); // not during sign-in
    m_downloadTimer->setSingleShot(true);
    m_downloadTimer->setInterval(4000);
    connect(m_downloadTimer, &QTimer::timeout, this, &SystemGuard::checkDownloads);
}

bool SystemGuard::isFinishedDownload(const QString &fileName)
{
    static const QStringList busy{"part", "crdownload", "tmp", "partial", "download", "!qb", "aria2"};
    return !fileName.startsWith('.') && !busy.contains(QFileInfo(fileName).suffix().toLower());
}

void SystemGuard::check()
{
    checkHistory();
    checkScan();
    const bool watch = QSettings("Arento", "ArentoOS").value("security/watchDownloads", false).toBool();
    if (watch && !m_watcher) {
        const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        m_watcher = new QFileSystemWatcher({downloads}, this);
        m_watchingSince = QDateTime::currentDateTime();
        connect(m_watcher, &QFileSystemWatcher::directoryChanged, m_downloadTimer, qOverload<>(&QTimer::start));
    } else if (!watch && m_watcher) {
        delete m_watcher;
        m_watcher = nullptr;
        m_scanned.clear();
    }
}

void SystemGuard::checkHistory()
{
    const QSettings cfg("Arento", "ArentoOS");
    const QDateTime last = cfg.value("history/last").toDateTime(), now = QDateTime::currentDateTime();
    const int hours = qMax(1, cfg.value("history/hours", 1).toInt());
    if (!m_historyQueue.isEmpty() || (last.isValid() && last <= now && last.secsTo(now) < hours * 3600))
        return;
    m_historyRoot = SystemTools::historyFolder();
    if (m_historyRoot.isEmpty() || QStandardPaths::findExecutable("rsync").isEmpty())
        return;
    m_historyStamp = now.toString(QLatin1String(SystemTools::kStampFormat));
    m_historyQueue = SystemTools::historySources();
    m_historyFailed = false;
    backUpNext();
}

void SystemGuard::backUpNext()
{
    if (m_historyQueue.isEmpty())
        return;
    const QStringList args = SystemTools::historyRsyncArgs(m_historyQueue.first(), m_historyRoot, m_historyStamp);
    // The last argument is <root>/huidig/<folder>/; rsync makes only the last folder of a path itself
    AsyncTask::run(this, [target = args.last()] { return QDir().mkpath(target); }, [this, args](bool ok) {
        AsyncProc::run(ok ? "rsync" : "false", ok ? args : QStringList(), this, [this](int code, const QString &, const QString &) {
            m_historyFailed = m_historyFailed || (code != 0 && code != 24); // 24: a file disappeared meanwhile
            m_historyQueue.removeFirst();
            if (!m_historyQueue.isEmpty()) {
                backUpNext();
                return;
            }
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("history/last", QDateTime::currentDateTime()); // also after a failure: not every five minutes
            if (m_historyFailed)
                emit toastRequested("Bestandsgeschiedenis", "Niet alle bestanden konden worden bewaard. Is het station vol of losgekoppeld?");
            const int days = cfg.value("history/keepDays", 0).toInt();
            AsyncTask::run(this, [folder = m_historyRoot + "/versies", days] {
                for (const QString &old : SystemTools::expiredVersions(QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot), QDateTime::currentDateTime(), days))
                    QDir(folder + '/' + old).removeRecursively();
                return true;
            }, [](bool) {});
        });
    });
}

void SystemGuard::checkScan()
{
    const QSettings cfg("Arento", "ArentoOS");
    const int days = cfg.value("security/scanDays", 0).toInt();
    const QDateTime last = cfg.value("security/lastScan").toDateTime(), now = QDateTime::currentDateTime();
    if (days <= 0 || m_scanning || (last.isValid() && last <= now && last.addDays(days) > now))
        return;
    scan(QDir::homePath(), true);
}

void SystemGuard::checkDownloads()
{
    if (!m_watcher)
        return;
    const QDateTime now = QDateTime::currentDateTime();
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    for (const QFileInfo &f : dir.entryInfoList(QDir::Files, QDir::Time)) {
        const QDateTime changed = qMax(f.lastModified(), f.metadataChangeTime()); // a moved file keeps its old time
        if (changed < m_watchingSince)
            continue;
        if (!isFinishedDownload(f.fileName()) || f.size() == 0 || m_scanned.value(f.filePath()) == f.lastModified())
            continue;
        if (m_scanning || changed.msecsTo(now) < 3000) { // still being written, or another scan is running
            m_downloadTimer->start();
            return;
        }
        m_scanned.insert(f.filePath(), f.lastModified());
        scan(f.filePath(), false);
        m_downloadTimer->start(); // look for the next one
        return;
    }
}

void SystemGuard::scan(const QString &path, bool folder)
{
    if (QStandardPaths::findExecutable("clamscan").isEmpty())
        return;
    m_scanning = true;
    if (folder)
        QSettings("Arento", "ArentoOS").setValue("security/lastScan", QDateTime::currentDateTime());
    AsyncProc::run("nice", {"-n", "19", "clamscan", "--no-summary", "--infected", "-r",
                            "--exclude-dir=^" + QRegularExpression::escape(PowerSecurity::QuarantineManager::quarantineDir()), "--", path},
                   this, [this](int code, const QString &out, const QString &) {
        const auto threats = PowerSecurity::parseClamscanThreats(out);
        if (code != 1 || threats.isEmpty()) {
            m_scanning = false;
            return;
        }
        AsyncTask::run(this, [threats] {
            int moved = 0;
            for (const auto &t : threats)
                moved += PowerSecurity::QuarantineManager::quarantineFile(t.path, t.name) ? 1 : 0;
            return moved;
        }, [this, threats](int moved) {
            m_scanning = false;
            emit toastRequested("Bedreiging gevonden", QString("%1 gevonden, %2 in quarantaine geplaatst. Bekijk ze bij Privacy en beveiliging, Malware-quarantaine.")
                                                           .arg(threats.size() == 1 ? threats.first().name : QString("%1 bedreigingen").arg(threats.size())).arg(moved));
        });
    });
}
