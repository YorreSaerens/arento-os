#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QIcon>
#include <QCommandLineParser>
#include <QSettings>
#include <QTranslator>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>
#include <QDir>
#include <iostream>
#include "desktop.h"
#include "explorer.h"
#include "settings.h"
#include "store.h"
#include "security.h"
#include "hardware.h"
#include "recovery.h"
#include "sysapps.h"
#include "aiassistant.h"
#include "builtinapps.h"
#include "proapps.h"
#include "theme.h"
#include "displaybackend.h"
#include "fluentchrome.h"
#include "apps.h"
#include "winapps.h"
#include "shellipc.h"
#include "appprocess.h"
#include "icons.h"
#include "taskmanager.h"
#include <unistd.h>

#ifndef ARENTO_VERSION
#define ARENTO_VERSION "0.0.0-dev"
#endif

static int runCliSubcommand(int argc, char *argv[])
{
    if (argc < 2) return -1;
    const QString cmd = QString::fromLocal8Bit(argv[1]).toLower();
    if (cmd == "version" || cmd == "--version" || cmd == "-v") {
        std::cout << "Arento OS " ARENTO_VERSION " (GNU GPLv3)\n";
        return 0;
    }
    if (cmd == "install" || cmd == "remove" || cmd == "search" || cmd == "update") {
        const QString pkg = argc >= 3 ? QString::fromLocal8Bit(argv[2]) : QString();
        const bool hasFlatpak = !QStandardPaths::findExecutable("flatpak").isEmpty();
        QProcess p;
        p.setProcessChannelMode(QProcess::ForwardedChannels);
        if (cmd == "update") {
            if (hasFlatpak) {
                p.start("flatpak", {"update", "-y", "--user"});
                p.waitForFinished(-1);
                return p.exitCode();
            }
            std::cerr << "arento: flatpak niet gevonden.\n";
            return 1;
        }
        if (pkg.isEmpty()) {
            std::cerr << "Gebruik: arento " << cmd.toStdString() << " <pakketnaam>\n";
            return 2;
        }
        if (cmd == "search" && hasFlatpak) {
            p.start("flatpak", {"search", pkg});
            p.waitForFinished(-1);
            return p.exitCode();
        }
        if (cmd == "install" && hasFlatpak) {
            p.start("flatpak", {"install", "-y", "--user", "flathub", pkg});
            p.waitForFinished(-1);
            return p.exitCode();
        }
        if (cmd == "remove" && hasFlatpak) {
            p.start("flatpak", {"uninstall", "-y", "--user", pkg});
            p.waitForFinished(-1);
            return p.exitCode();
        }
        return 1;
    }
    return -1;
}

int main(int argc, char *argv[])
{
    // Winget-style package CLI (`arento install|remove|search|update|version`) works headless
    const int cliRc = runCliSubcommand(argc, argv);
    if (cliRc >= 0)
        return cliRc;

    QApplication app(argc, argv);
    app.setApplicationName("Arento OS");
    app.setOrganizationName("Arento");
    QIcon::setThemeName("Adwaita");
    QIcon::setFallbackThemeName("hicolor");

    // Internationalization (QTranslator loads /usr/share/arento/translations/arento_<locale>.qm if present)
    QTranslator translator;
    const QString lang = QSettings("Arento", "ArentoOS").value("i18n/locale", QLocale::system().name()).toString();
    if (translator.load("arento_" + lang, "/usr/share/arento/translations")
        || translator.load("arento_" + lang, QCoreApplication::applicationDirPath() + "/translations")) {
        app.installTranslator(&translator);
    }

    const bool darkInit = QSettings("Arento", "ArentoOS").value("theme/dark", false).toBool();
    ArentoTheme::applyAppTheme(&app, darkInit);
    FluentChrome::install(&app);

    // Multi-process standalone app mode: `arento --app=explorer|settings|store|security|drivers|recovery|eventviewer|devicemanager|ai`
    QString standaloneApp;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg.startsWith("--app=")) {
            standaloneApp = arg.mid(6).trimmed().toLower();
            break;
        }
    }

    // Bestandsargumenten voor --app=notepad|photos|paint|mediaplayer (xdg-open / %F).
    QStringList fileArgs;
    bool forceStandalone = false;
    if (ShellIpc::isFileApp(standaloneApp)) {
        bool endOfOptions = false;
        QStringList raw;
        for (int i = 1; i < argc; ++i) {
            const QString arg = QString::fromLocal8Bit(argv[i]);
            if (!endOfOptions && arg == "--") { endOfOptions = true; continue; }
            if (!endOfOptions && arg == "--standalone") { forceStandalone = true; continue; }
            if (!endOfOptions && arg.startsWith("-")) continue;
            raw << arg;
        }
        fileArgs = ShellIpc::normalizeFileArgs(raw, QDir::currentPath());
        // Draait de shell al (zelfde sessie)? Dan opent die het bestand in een eigen venster
        // en starten we geen tweede proces. Nooit doorsturen als root (pkexec).
        if (!forceStandalone && ::geteuid() != 0
            && ShellIpc::forwardToRunningShell(standaloneApp, fileArgs))
            return 0;
    }

    if (!standaloneApp.isEmpty()) {
        // Own WM_CLASS "arento-<id>" (Qt takes the class from applicationName) so the
        // shell's taskbar and Alt+Tab recognise this window as the built-in app.
        app.setApplicationName(AppProcess::windowClassFor(standaloneApp));
        QGuiApplication::setDesktopFileName(AppProcess::windowClassFor(standaloneApp));
        QApplication::setWindowIcon(WinIcons::forAppId(standaloneApp, 64));
        QString startDir;
        for (int i = 1; i < argc; ++i) {
            const QString arg = QString::fromLocal8Bit(argv[i]);
            if (arg == "--") break;
            if (arg.startsWith("--dir=")) startDir = arg.mid(6);
        }
        QWidget *w = nullptr;
        if (standaloneApp == "notepad") {
            auto *np = new NotepadAppV2;
            np->setDarkTheme(darkInit);
            for (const QString &f : fileArgs)
                np->openFile(f);
            w = np;
        } else if (standaloneApp == "photos") {
            auto *pv = new PhotoViewer(fileArgs.value(0));
            pv->setDarkTheme(darkInit);
            w = pv;
        } else if (standaloneApp == "paint") {
            auto *pa = new PaintApp;
            pa->setDarkTheme(darkInit);
            if (!fileArgs.isEmpty())
                pa->openImage(fileArgs.first());
            w = pa;
        } else if (standaloneApp == "explorer") {
            auto *ex = new Explorer;
            ex->setDarkTheme(darkInit);
            w = ex;
        } else if (standaloneApp == "settings") {
            auto *st = new SettingsApp;
            st->setDarkTheme(darkInit);
            w = st;
        } else if (standaloneApp == "store") {
            auto *sr = new StoreAppV2;
            sr->setDarkTheme(darkInit);
            w = sr;
        } else if (standaloneApp == "security") {
            auto *sc = new SecurityCenterApp;
            sc->setDarkTheme(darkInit);
            w = sc;
        } else if (standaloneApp == "drivers") {
            auto *dr = new DriverManagerApp;
            dr->setDarkTheme(darkInit);
            w = dr;
        } else if (standaloneApp == "recovery") {
            w = new RecoveryCenterWidget(darkInit);
            w->setWindowTitle("Arento Systeemherstel");
            w->resize(820, 560);
        } else if (standaloneApp == "eventviewer") {
            auto *ev = new EventViewerApp;
            ev->setDarkTheme(darkInit);
            w = ev;
        } else if (standaloneApp == "devicemanager") {
            auto *dm = new DeviceManagerApp;
            dm->setDarkTheme(darkInit);
            w = dm;
        } else if (standaloneApp == "ai") {
            auto *ai = new ArentoAiApp;
            ai->setDarkTheme(darkInit);
            w = ai;
        } else if (standaloneApp == "mediaplayer") {
            auto *mp = new MediaPlayerApp(fileArgs.value(0));
            mp->setDarkTheme(darkInit);
            for (int i = 1; i < fileArgs.size(); ++i)
                mp->openMediaFile(fileArgs.at(i));
            w = mp;
        } else if (standaloneApp == "services") {
            auto *sv = new ServicesApp;
            sv->setDarkTheme(darkInit);
            w = sv;
        } else if (standaloneApp == "rdp") {
            auto *rd = new RdpClientApp;
            rd->setDarkTheme(darkInit);
            w = rd;
        } else if (standaloneApp == "phonelink") {
            auto *pl = new PhoneLinkApp;
            pl->setDarkTheme(darkInit);
            w = pl;
        } else if (standaloneApp == "feedback") {
            auto *fb = new FeedbackHubApp;
            fb->setDarkTheme(darkInit);
            w = fb;
        } else if (standaloneApp == "tips") {
            auto *tp = new TipsApp;
            tp->setDarkTheme(darkInit);
            w = tp;
        } else if (standaloneApp == "weather") {
            auto *wt = new WeatherApp;
            wt->setDarkTheme(darkInit);
            w = wt;
        } else if (standaloneApp == "contacts") {
            auto *ct = new ContactsApp;
            ct->setDarkTheme(darkInit);
            w = ct;
        } else if (standaloneApp == "maps") {
            auto *mp = new MapsApp;
            mp->setDarkTheme(darkInit);
            w = mp;
        } else if (standaloneApp == "crashes") {
            auto *cr = new CrashReporterApp;
            cr->setDarkTheme(darkInit);
            w = cr;
        } else if (standaloneApp == "calculator") {
            auto *cc = new CalculatorAppV2;
            cc->setDarkTheme(darkInit);
            w = cc;
        } else if (standaloneApp == "sticky") {
            auto *sn = new StickyNotesApp;
            sn->setDarkTheme(darkInit);
            w = sn;
        } else if (standaloneApp == "recorder") {
            auto *sr = new SoundRecorderApp;
            sr->setDarkTheme(darkInit);
            w = sr;
        } else if (standaloneApp == "camera") {
            auto *cam = new CameraApp;
            cam->setDarkTheme(darkInit);
            w = cam;
        } else if (standaloneApp == "disks") {
            auto *dm = new DiskManagerApp;
            dm->setDarkTheme(darkInit);
            w = dm;
        } else if (standaloneApp == "terminal") {
            auto *trm = new ArentoTerminalApp(startDir);
            trm->setDarkTheme(darkInit);
            w = trm;
        } else if (standaloneApp == "taskmgr") {
            auto *tm = new TaskManager;
            tm->setDarkTheme(darkInit);
            w = tm;
        }
        if (w) {
            const AppProcess::WindowInfo info = AppProcess::windowInfo(standaloneApp);
            if (w->windowTitle().isEmpty() && !info.title.isEmpty())
                w->setWindowTitle(info.title);
            if (info.size.isValid())
                w->resize(info.size);
            w->setAttribute(Qt::WA_DeleteOnClose);
            w->show();
            return app.exec();
        }
    }

    Desktop desktop;
    DisplayBackend::LayerSurfaceConfig bgCfg;
    bgCfg.role = DisplayBackend::LayerRole::Background;
    bgCfg.anchors = DisplayBackend::AnchorTop | DisplayBackend::AnchorBottom
                  | DisplayBackend::AnchorLeft | DisplayBackend::AnchorRight;
    bgCfg.exclusiveZone = -1;
    bgCfg.scope = QStringLiteral("arento-desktop");
    bgCfg.screen = QGuiApplication::primaryScreen();
    DisplayBackend::configureLayerSurface(&desktop, bgCfg);
    if (auto *scr = QGuiApplication::primaryScreen()) {
        desktop.setGeometry(scr->geometry());
        QObject::connect(scr, &QScreen::geometryChanged, &desktop, [&desktop](const QRect &g) {
            desktop.setGeometry(g);
        });
    } else {
        desktop.showFullScreen();
    }
    desktop.show();
    return app.exec();
}
