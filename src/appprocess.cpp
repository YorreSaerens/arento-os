#include "appprocess.h"
#include <QCoreApplication>
#include <QProcess>
#include <QSettings>

namespace AppProcess {

namespace {
struct Entry
{
    const char *id;
    const char *title;
    int w;
    int h;
};

// Same titles and sizes as Desktop::open*(). Apps that need the shell talk to it over
// org.arento.Shell (ShellIpc::sendSetting) or org.freedesktop.Notifications.
const Entry kEntries[] = {
    {"explorer",      "Verkenner",           1040, 640},
    {"settings",      "Instellingen",        1040, 660},
    {"store",         "Arento Store",        1040, 680},
    {"photos",        "Foto's",              1120, 660},
    {"clock",         "Klok",                 780, 500},
    {"mail",          "Mail & Agenda",        680, 480},
    {"snip",          "Knipprogramma",        860, 580},
    {"tips",          "Aan de slag \u2014 Tips", 780, 520},
    {"ai",            "Arento AI",            560, 520},
    {"notepad",       "Kladblok",             840, 560},
    {"calculator",    "Rekenmachine",         390, 540},
    {"paint",         "Paint",                980, 640},
    {"mediaplayer",   "Mediaspeler",          860, 540},
    {"sticky",        "Plaknotities",         440, 540},
    {"recorder",      "Geluidsrecorder",      560, 440},
    {"camera",        "Camera",               640, 480},
    {"disks",         "Schijfbeheer",         780, 520},
    {"drivers",       "Stuurprogrammabeheer", 800, 560},
    {"security",      "Arento Beveiliging",   860, 580},
    {"recovery",      "Arento Systeemherstel", 820, 560},
    {"eventviewer",   "Logboeken",            880, 560},
    {"devicemanager", "Apparaatbeheer",       780, 540},
    {"services",      "Services",             880, 560},
    {"rdp",           "Verbinding met extern bureaublad", 720, 460},
    {"phonelink",     "Telefoonkoppeling",    680, 440},
    {"feedback",      "Feedback-hub",         660, 500},
    {"weather",       "Weer",                 620, 480},
    {"contacts",      "Contacten",            680, 460},
    {"maps",          "Kaarten",              680, 480},
    {"crashes",       "Crash-rapportage",     740, 480},
    {"terminal",      "Arento Terminal",      840, 520},
    {"taskmgr",       "Taakbeheer",          1000, 640},
};

const Entry *find(const QString &appId)
{
    for (const Entry &e : kEntries) {
        if (appId == QLatin1String(e.id))
            return &e;
    }
    return nullptr;
}
} // namespace

bool supportsSeparateProcess(const QString &appId)
{
    return find(appId) != nullptr;
}

bool enabled()
{
    if (qEnvironmentVariableIntValue("ARENTO_INPROCESS_APPS") == 1)
        return false;
    return QSettings("Arento", "ArentoOS").value("apps/separateProcesses", true).toBool();
}

QStringList arguments(const QString &appId, const QStringList &files, const QString &dir)
{
    QStringList args{QStringLiteral("--app=") + appId, QStringLiteral("--standalone")};
    if (!dir.isEmpty())
        args << QStringLiteral("--dir=") + dir;
    if (!files.isEmpty())
        args << QStringLiteral("--") << files;
    return args;
}

bool launch(const QString &appId, const QStringList &files, const QString &dir)
{
    if (!supportsSeparateProcess(appId) || !enabled())
        return false;
    const QString program = QCoreApplication::applicationFilePath();
    if (program.isEmpty())
        return false;
    return QProcess::startDetached(program, arguments(appId, files, dir));
}

bool isAppProcess()
{
    // main() sets applicationName to windowClassFor(id) for app processes only
    return QCoreApplication::applicationName().startsWith(QLatin1String("arento-"));
}

QString windowClassFor(const QString &appId)
{
    return QStringLiteral("arento-") + appId;
}

QString appIdFromWindowClass(const QString &wmClass)
{
    const QString cls = wmClass.toLower();
    if (!cls.startsWith(QLatin1String("arento-")))
        return QString();
    const QString id = cls.mid(7);
    return supportsSeparateProcess(id) ? id : QString();
}

WindowInfo windowInfo(const QString &appId)
{
    if (const Entry *e = find(appId))
        return {QString::fromUtf8(e->title), QSize(e->w, e->h)};
    return {};
}

} // namespace AppProcess
