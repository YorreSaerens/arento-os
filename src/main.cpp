#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QIcon>
#include <QCommandLineParser>
#include <QSettings>
#include <QMessageBox>
#include <QTranslator>
#include "uitranslate.h"
#include <QLibraryInfo>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>
#include <QDir>
#include <iostream>
#include "accessibility.h"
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
#include "mailbox.h"
#include "theme.h"
#include "displaybackend.h"
#include "fluentchrome.h"
#include "apps.h"
#include "winapps.h"
#include "shellipc.h"
#include "appprocess.h"
#include "icons.h"
#include "fluentfont.h"
#include "taskmanager.h"
#include "winwindow.h"
#include "screencast.h"
#include "acrylic.h"
#include <QFile>
#include <functional>
#include <unistd.h>

#ifndef ARENTO_VERSION
#define ARENTO_VERSION "0.0.0-dev"
#endif

namespace {

// Sets the initial theme and remembers how to switch it later (live theme changes).
template <typename T>
T *themed(T *app, bool dark, std::function<void(bool)> &applyDark)
{
    app->setDarkTheme(dark);
    applyDark = [app](bool d) { app->setDarkTheme(d); };
    return app;
}

// Same wallpaper/colour as the shell, so Mica in a separate process matches the desktop.
void initStandaloneBackdrop()
{
    QSettings cfg("Arento", "ArentoOS");
    const QString color = cfg.value("desktop/color", "#0b5cad").toString();
    QPixmap wallpaper;
    const QString saved = cfg.value("desktop/wallpaper").toString();
    if (!saved.isEmpty() && QFile::exists(saved)) {
        wallpaper.load(saved);
    } else if (!cfg.contains("desktop/color")) {
        const QString appDir = QCoreApplication::applicationDirPath();
        for (const QString &def : {QString("/usr/local/share/arento/wallpaper.jpg"),
                                   appDir + "/../assets/wallpaper.jpg",
                                   appDir + "/assets/wallpaper.jpg"}) {
            if (QFile::exists(def) && wallpaper.load(def))
                break;
        }
    }
    QSize desk(1920, 1080);
    if (auto *scr = QGuiApplication::primaryScreen())
        desk = scr->geometry().size();
    Acrylic::updateBackdrop(wallpaper, QColor(color), desk);
}

QString boolArg(bool b) { return b ? QStringLiteral("1") : QStringLiteral("0"); }

} // namespace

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

    // Restore Wayland session variables forwarded across pkexec (allow_gui only preserves DISPLAY/XAUTHORITY)
    for (int i = 1; i < argc; ++i) {
        const QByteArray arg(argv[i]);
        if (arg.startsWith("--wayland-display=") && qgetenv("WAYLAND_DISPLAY").isEmpty())
            qputenv("WAYLAND_DISPLAY", arg.mid(18));
        else if (arg.startsWith("--xdg-runtime-dir=") && qgetenv("XDG_RUNTIME_DIR").isEmpty())
            qputenv("XDG_RUNTIME_DIR", arg.mid(18));
    }

    // arento-session exports QT_QPA_PLATFORMTHEME (qt5ct or gtk3) so external Qt apps follow
    // the Arento light/dark theme. The shell styles itself (ArentoTheme), so it starts without that
    // platform theme and restores the variable afterwards for the apps it launches.
    const QByteArray extPlatformTheme = qgetenv("QT_QPA_PLATFORMTHEME");
    if (!extPlatformTheme.isEmpty())
        qunsetenv("QT_QPA_PLATFORMTHEME");
    DisplayBackend::useOwnLayerSurfaces();
    QApplication app(argc, argv);
    if (!extPlatformTheme.isEmpty())
        qputenv("QT_QPA_PLATFORMTHEME", extPlatformTheme);
    app.setApplicationName("Arento OS");
    app.setOrganizationName("Arento");
    FluentFont::install();
    QIcon::setThemeName("Adwaita");
    QIcon::setFallbackThemeName("hicolor");

    // Internationalization: load arento_<locale>.qm if present
    QTranslator translator;
    const QString lang = QSettings("Arento", "ArentoOS").value("i18n/locale", QLocale::system().name()).toString();
    for (const QString &dir : Accessibility::translationSearchDirs(QCoreApplication::applicationDirPath())) {
        if (translator.load("arento_" + lang, dir)) {
            app.installTranslator(&translator);
            break;
        }
    }

    UiTranslate::install(lang);

    // Texts of Qt itself: Yes/No, the file window, the menu of a text field
    QTranslator qtTranslator;
    if (qtTranslator.load("qtbase_" + lang.section('_', 0, 0), QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&qtTranslator);

    const bool darkInit = QSettings("Arento", "ArentoOS").value("theme/dark", false).toBool();
    ArentoTheme::applyAppTheme(&app, darkInit);
    FluentChrome::install(&app);

    // Multi-process standalone app mode: `arento --app=explorer|settings|store|security|drivers|recovery|eventviewer|devicemanager|ai`
    QString standaloneApp;
    bool screencastPicker = false;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QLatin1String("--screencast-picker")) {
            screencastPicker = true;
            break;
        }
        if (arg.startsWith("--app=")) {
            standaloneApp = arg.mid(6).trimmed().toLower();
            break;
        }
    }

    if (screencastPicker) {
        QList<ScreenCastSource> sources;
        int idx = 1;
        for (QScreen *scr : QGuiApplication::screens()) {
            if (!scr) continue;
            ScreenCastSource s;
            s.id = scr->name();
            s.title = QString("Scherm %1 (%2)").arg(idx++).arg(scr->name());
            s.kind = ScreenCastSource::Kind::Screen;
            s.geometry = scr->geometry();
            sources << s;
        }
        ScreenCastPickerDialog dlg(sources, darkInit);
        if (dlg.exec() == QDialog::Accepted && !dlg.selectedSource().id.isEmpty()) {
            std::cout << dlg.selectedSource().id.toStdString() << std::endl;
            return 0;
        }
        return 1;
    }

    // Bestandsargumenten voor --app=notepad|photos|paint|mediaplayer (xdg-open / %F).
    QStringList fileArgs;
    bool forceStandalone = false;
    // Knipprogramma gets the saved knipsel as its file argument (from the shell, never forwarded)
    if (ShellIpc::isFileApp(standaloneApp) || standaloneApp == "snip") {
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
        std::function<void(bool)> applyDark;
        SettingsApp *settingsApp = nullptr;
        if (standaloneApp == "notepad") {
            auto *np = themed(new NotepadAppV2, darkInit, applyDark);
            for (const QString &f : fileArgs)
                np->openFile(f);
            w = np;
        } else if (standaloneApp == "photos") {
            auto *pv = themed(new PhotoViewer(fileArgs.value(0)), darkInit, applyDark);
            QObject::connect(pv, &PhotoViewer::wallpaperSelected, pv, [pv](const QString &wp) {
                ShellIpc::sendSetting("wallpaper", {wp}, pv, [](bool accepted) {
                    if (accepted)
                        ShellIpc::notify("Foto's", "Foto's", "Bureaubladachtergrond bijgewerkt.");
                });
            });
            // "Openen met > Paint" when separate app processes are off: the running shell opens
            // it, else Paint opens in this process (no extra process needed).
            QObject::connect(pv, &PhotoViewer::openWithRequested, pv, [pv](const QString &appId, const QStringList &files) {
                ShellIpc::forwardToRunningShellAsync(appId, files, pv, [pv, appId, files](bool forwarded) {
                    if (forwarded || appId != QLatin1String("paint"))
                        return;
                    auto *pa = new PaintApp;
                    pa->setAttribute(Qt::WA_DeleteOnClose);
                    pa->setDarkTheme(QSettings("Arento", "ArentoOS").value("theme/dark", false).toBool());
                    if (!files.isEmpty() && !pa->openImage(files.first())) {
                        delete pa; // never shown: no empty Paint document for a photo that did not open
                        pv->showInfo(QStringLiteral("Paint kan de foto niet openen."));
                        return;
                    }
                    pa->resize(980, 640);
                    pa->show();
                });
            });
            w = pv;
        } else if (standaloneApp == "paint") {
            auto *pa = themed(new PaintApp, darkInit, applyDark);
            if (!fileArgs.isEmpty() && !pa->openImage(fileArgs.first())) {
                delete pa; // no empty document for a file that did not open
                QMessageBox::warning(nullptr, QStringLiteral("Paint"),
                                     QStringLiteral("Paint kan de afbeelding niet openen."));
                return 1;
            }
            w = pa;
        } else if (standaloneApp == "explorer") {
            auto *ex = themed(new Explorer(startDir), darkInit, applyDark);
            QObject::connect(ex, &Explorer::openImageRequested, ex, [ex](const QString &path) {
                // Foto's lives in the shell: hand the file over, else open it on our own.
                ShellIpc::forwardToRunningShellAsync("photos", {path}, ex, [path](bool forwarded) {
                    if (!forwarded)
                        QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                                {"--app=photos", "--standalone", "--", path});
                });
            });
            QObject::connect(ex, &Explorer::detachTabRequested, ex, [](const QString &path) {
                QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                        AppProcess::arguments("explorer", {}, path));
            });
            w = ex;
        } else if (standaloneApp == "settings") {
            auto *st = themed(new SettingsApp, darkInit, applyDark);
            if (!startDir.isEmpty())
                st->openPage(startDir); // --dir=<page> picks the Settings page
            // Changes that the shell has to carry out go over org.arento.Shell.ApplySetting
            QObject::connect(st, &SettingsApp::themeChanged, st, [st, &applyDark](bool dark) {
                ShellIpc::sendSetting("theme", {boolArg(dark)}, st, [&applyDark, dark](bool accepted) {
                    if (!accepted && applyDark)
                        applyDark(dark); // no shell running: at least restyle this window
                });
            });
            QObject::connect(st, &SettingsApp::wallpaperChanged, st, [](const QString &p) {
                ShellIpc::sendSetting("wallpaper", {p});
            });
            QObject::connect(st, &SettingsApp::backgroundColorChanged, st, [](const QString &c) {
                ShellIpc::sendSetting("backgroundColor", {c});
            });
            QObject::connect(st, &SettingsApp::taskbarAlignmentChanged, st, [](bool centered) {
                ShellIpc::sendSetting("taskbarAlignment", {boolArg(centered)});
            });
            QObject::connect(st, &SettingsApp::taskbarItemsChanged, st, [](bool a, bool b, bool c) {
                ShellIpc::sendSetting("taskbarItems", {boolArg(a), boolArg(b), boolArg(c)});
            });
            QObject::connect(st, &SettingsApp::taskbarCombineModeChanged, st, [](int mode) {
                ShellIpc::sendSetting("taskbarCombine", {QString::number(mode)});
            });
            QObject::connect(st, &SettingsApp::taskbarMultiMonitorChanged, st, [](bool all, bool only) {
                ShellIpc::sendSetting("taskbarMultiMonitor", {boolArg(all), boolArg(only)});
            });
            QObject::connect(st, &SettingsApp::micaMaterialChanged, st, [](int mode) {
                ShellIpc::sendSetting("mica", {QString::number(mode)});
            });
            QObject::connect(st, &SettingsApp::lockRequested, st, [] { ShellIpc::sendSetting("lock"); });
            settingsApp = st;
            w = st;
        } else if (standaloneApp == "store") {
            auto *sr = themed(new StoreAppV2, darkInit, applyDark);
            QObject::connect(sr, &StoreAppV2::toastRequested, sr, [](const QString &title, const QString &msg) {
                ShellIpc::notify("Arento Store", title, msg);
            });
            w = sr;
        } else if (standaloneApp == "security") {
            auto *sc = themed(new SecurityCenterApp, darkInit, applyDark);
            w = sc;
        } else if (standaloneApp == "drivers") {
            auto *dr = themed(new DriverManagerApp, darkInit, applyDark);
            w = dr;
        } else if (standaloneApp == "recovery") {
            w = new RecoveryCenterWidget(darkInit);
            w->setWindowTitle("Arento Systeemherstel");
            w->resize(820, 560);
        } else if (standaloneApp == "eventviewer") {
            auto *ev = themed(new EventViewerApp, darkInit, applyDark);
            w = ev;
        } else if (standaloneApp == "devicemanager") {
            auto *dm = themed(new DeviceManagerApp, darkInit, applyDark);
            w = dm;
        } else if (standaloneApp == "ai") {
            auto *ai = themed(new ArentoAiApp, darkInit, applyDark);
            QObject::connect(ai, &ArentoAiApp::systemActionRequested, ai, [](const QString &act) {
                ShellIpc::sendSetting("systemAction", {act});
            });
            w = ai;
        } else if (standaloneApp == "mediaplayer") {
            auto *mp = themed(new MediaPlayerApp(fileArgs.value(0)), darkInit, applyDark);
            for (int i = 1; i < fileArgs.size(); ++i)
                mp->openMediaFile(fileArgs.at(i));
            w = mp;
        } else if (standaloneApp == "services") {
            auto *sv = themed(new ServicesApp, darkInit, applyDark);
            w = sv;
        } else if (standaloneApp == "rdp") {
            auto *rd = themed(new RdpClientApp, darkInit, applyDark);
            w = rd;
        } else if (standaloneApp == "phonelink") {
            auto *pl = themed(new PhoneLinkApp, darkInit, applyDark);
            w = pl;
        } else if (standaloneApp == "feedback") {
            auto *fb = themed(new FeedbackHubApp, darkInit, applyDark);
            w = fb;
        } else if (standaloneApp == "tips") {
            auto *tp = themed(new TipsApp, darkInit, applyDark);
            QObject::connect(tp, &TipsApp::actionRequested, tp, [](const QString &act) {
                ShellIpc::sendSetting("systemAction", {act});
            });
            w = tp;
        } else if (standaloneApp == "clock") {
            auto *ca = themed(new ClockApp, darkInit, applyDark);
            // Alarms and timers: a notification from the shell, like Windows
            QObject::connect(ca, &ClockApp::notificationRequested, ca, [](const QString &title, const QString &msg) {
                ShellIpc::notify("Klok", title, msg);
            });
            w = ca;
        } else if (standaloneApp == "mail") {
            w = themed(new MailApp, darkInit, applyDark);
        } else if (standaloneApp == "snip") {
            auto *sn = themed(new SnippingToolApp(QPixmap(fileArgs.value(0))), darkInit, applyDark);
            // The window hides itself for the grab and comes back when the shell reports
            // org.arento.Shell.SnipFinished (captured, cancelled or failed)
            auto *snipFollower = new SnipFollower(sn);
            QObject::connect(snipFollower, &SnipFollower::snipFinished, sn,
                             [sn](bool captured, const QString &error) { sn->snipRequestFinished(captured, error); });
            QObject::connect(sn, &SnippingToolApp::newSnipRequested, sn, [sn](bool fullScreen) {
                // true only means the shell received the request, not that a knipsel was made
                ShellIpc::sendSetting("systemAction", {fullScreen ? QStringLiteral("snip_full") : QStringLiteral("snip")},
                                      sn, [sn](bool accepted) {
                    if (!accepted)
                        sn->snipRequestFinished(false, QStringLiteral("De shell heeft de schermopname niet aangenomen. "
                                                                      "Mogelijk loopt er al een andere. Probeer het opnieuw."));
                });
            });
            QObject::connect(sn, &SnippingToolApp::snipRequestCancelled, sn, [] {
                ShellIpc::sendSetting("systemAction", {QStringLiteral("snip_cancel")});
            });
            QObject::connect(sn, &SnippingToolApp::toastRequested, sn, [](const QString &title, const QString &msg) {
                ShellIpc::notify("Knipprogramma", title, msg);
            });
            w = sn;
        } else if (standaloneApp == "weather") {
            auto *wt = themed(new WeatherApp, darkInit, applyDark);
            w = wt;
        } else if (standaloneApp == "contacts") {
            auto *ct = themed(new ContactsApp, darkInit, applyDark);
            w = ct;
        } else if (standaloneApp == "maps") {
            auto *mp = themed(new MapsApp, darkInit, applyDark);
            w = mp;
        } else if (standaloneApp == "crashes") {
            auto *cr = themed(new CrashReporterApp, darkInit, applyDark);
            w = cr;
        } else if (standaloneApp == "calculator") {
            auto *cc = themed(new CalculatorAppV2, darkInit, applyDark);
            w = cc;
        } else if (standaloneApp == "sticky") {
            auto *sn = themed(new StickyNotesApp, darkInit, applyDark);
            w = sn;
        } else if (standaloneApp == "recorder") {
            auto *sr = themed(new SoundRecorderApp, darkInit, applyDark);
            w = sr;
        } else if (standaloneApp == "camera") {
            auto *cam = themed(new CameraApp, darkInit, applyDark);
            w = cam;
        } else if (standaloneApp == "disks") {
            auto *dm = themed(new DiskManagerApp, darkInit, applyDark);
            w = dm;
        } else if (standaloneApp == "terminal") {
            auto *trm = themed(new ArentoTerminalApp(startDir), darkInit, applyDark);
            w = trm;
        } else if (standaloneApp == "taskmgr") {
            auto *tm = themed(new TaskManager, darkInit, applyDark);
            w = tm;
        }
        if (w) {
            const AppProcess::WindowInfo info = AppProcess::windowInfo(standaloneApp);
            if (w->windowTitle().isEmpty() && !info.title.isEmpty())
                w->setWindowTitle(info.title);
            const QSize size = info.size.isValid() ? info.size : w->size();
            QWidget *top = w;
            WinWindow *frame = nullptr;
            if (qEnvironmentVariableIntValue("ARENTO_WM_FRAMES") != 1) {
                // Same Windows 11 title bar as windows inside the shell, instead of Openbox's
                initStandaloneBackdrop();
                const QString title = w->windowTitle().isEmpty() ? info.title : w->windowTitle();
                frame = new WinWindow(0, title, w);
                frame->setStandalone(true);
                frame->setDarkTheme(darkInit);
                const int mica = QSettings("Arento", "ArentoOS").value("theme/micaMode", 0).toInt();
                if (mica == 2)
                    frame->setMaterial(Acrylic::Material::Solid);
                else if (mica == 1 || standaloneApp == "explorer" || standaloneApp == "settings")
                    frame->setMaterial(Acrylic::Material::MicaAlt);
                // Search box + back button in the title bar, like Settings inside the shell.
                // Only here: with the Openbox frame the header stays in Settings' own layout.
                if (settingsApp)
                    frame->setTitleBarContent(settingsApp->takeHeaderBar());
                top = frame;
            }
            top->resize(size);
            // Windows 11 opens a new app window centred in the work area; Openbox's smart placement
            // would otherwise drop it in the top-left corner as soon as another window is open.
            if (QScreen *scr = QGuiApplication::primaryScreen()) {
                const QRect work = scr->availableGeometry();
                const QSize fitted = size.boundedTo(work.size());
                top->resize(fitted);
                QRect placed(QPoint(0, 0), fitted);
                placed.moveCenter(work.center());
                top->move(placed.topLeft());
            }
            top->setAttribute(Qt::WA_DeleteOnClose);

            // Follow light/dark changes from the shell (Settings, Quick Settings, schedules)
            auto *follower = new ThemeFollower(top);
            QObject::connect(follower, &ThemeFollower::darkThemeChanged, top,
                             [&app, frame, applyDark](bool dark) {
                                 FluentChrome::setDarkTheme(dark);
                                 ArentoTheme::applyAppTheme(&app, dark);
                                 if (frame)
                                     frame->setDarkTheme(dark);
                                 if (applyDark)
                                     applyDark(dark);
                             });
            top->show();
            if (frame)
                frame->focusContent();
            return app.exec();
        }
        qWarning("Unknown --app target: %s", qPrintable(standaloneApp));
        return 1;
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
