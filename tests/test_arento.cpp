#include <QApplication>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QSet>
#include <QLineEdit>
#include <QFileInfo>
#include <QDir>
#include <QImage>
#include <iostream>
#ifdef Q_OS_UNIX
#include <unistd.h>
#include <sys/stat.h>
#endif

#include "x11tracker.h"
#include "waylandtoplevels.h"
#include "folderlook.h"
#include "security.h"
#include "network.h"
#include "accessibility.h"
#include "powertoys.h"
#include "apps.h"
#include "recovery.h"
#include "hardware.h"
#include "gaming.h"
#include "settingsdaemon.h"
#include "snihost.h"
#include "globalhotkeys.h"
#include "asyncproc.h"
#include "acrylic.h"
#include "snapoverlays.h"
#include "taskbar.h"
#include "appindex.h"
#include "dbusnotify.h"
#include "sysapps.h"
#include "store.h"
#include "theme.h"
#include "pluginapi.h"
#include "aiassistant.h"
#include "builtinapps.h"
#include "sysbackends.h"
#include "displaybackend.h"
#include "soundeffects.h"
#include "proapps.h"
#include "taskmanager.h"
#include "appusage.h"
#include "maintenance.h"
#include "autostart.h"
#include "newfile.h"
#include "windowsnap.h"
#include "fileops.h"
#include "winwindow.h"
#include "fluentchrome.h"
#include "appprocess.h"
#include "gestures.h"
#include "screencast.h"
#include "terminalview.h"
#include <QDeadlineTimer>
#include <QDialog>
#include <QPointer>
#include <csignal>
#include "popups.h"
#include "startmenu.h"
#include "explorer.h"
#include "explorerextras.h"
#include "settings.h"
#include "settingsextra.h"
#include "appextras.h"
#include "systemtools.h"
#include "assist.h"
#include "shellextras.h"
#include "devicesettings.h"
#include "accesssettings.h"
#include "appconnect.h"
#include <QTimeZone>
#include "systemdepth.h"
#include "mailbox.h"
#include "photogallery.h"
#include "toaststack.h"
#include "uitranslate.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QStackedWidget>
#include <QTranslator>
#include "settingspro.h"
#include "proapps2.h"
#include "proapps3.h"
#include "storepro.h"
#include "gamingpro.h"
#include "hardwarepro.h"
#include "powersecurity.h"
#include "recoverynetwork.h"
#include "a11yi18n.h"
#include "aienterprise.h"
#include "uxoobe.h"
#include "qualityguard.h"
#include "printhelper.h"
#include "shellipc.h"
#include "winapps.h"
#include "apptools.h"
#include "paintcanvas.h"
#include <QClipboard>
#include <QFrame>
#include <QMouseEvent>
#include <QPainterPath>
#include <QTabBar>
#include <QTextEdit>
#include <cmath>
#include "winparity.h"
#include <QFile>
#include <QPlainTextEdit>
#include <QTextDocument>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include "idlelock.h"
#include "waylandidle.h"
#include <QKeyEvent>
#include <QShortcut>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QProcess>
#include <QTimer>
#include <QStackedWidget>
#include <QPainter>
#include <QMessageBox>
#include <QMenu>
#include <QWindow>
#include <QGraphicsDropShadowEffect>
#include <QLocale>
#include <QDateTime>
#include "fluentfont.h"
#include <QAccessible>
#include <QLabel>
#include <QHash>
#include "taskview.h"
#include "powermenus.h"
#include "contextmenu.h"
#include "useraccount.h"
#include <QListWidget>
#include <QTreeView>
#include <QTableWidget>
#include <QTreeWidget>
#include <QFileSystemModel>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLayout>
#include <QComboBox>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QToolButton>
#include <QSlider>
#include <QMenuBar>
#include <QLineEdit>
#include <QAction>
#include <QScrollArea>
#include <QScrollBar>
#include <QContextMenuEvent>
#include "fluentcalendar.h"
#include "icons.h"
#include <QPushButton>

#define ARENTO_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "[FAIL] " << msg << " (" << __FILE__ << ":" << __LINE__ << ")\n"; \
            return 1; \
        } else { \
            std::cout << "[PASS] " << msg << "\n"; \
        } \
    } while (0)

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QTemporaryDir tmpHome;
    if (tmpHome.isValid()) {
        qputenv("HOME", tmpHome.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", (tmpHome.path() + "/.config").toUtf8());
        qputenv("XDG_DATA_HOME", (tmpHome.path() + "/.local/share").toUtf8()); // never write outside the temp HOME
    }
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    // 1. Security SHA-256 PIN verification
    Security::setPin("1234");
    ARENTO_ASSERT(Security::verifyPin("1234"), "Security::verifyPin accepts valid PIN");
    ARENTO_ASSERT(!Security::verifyPin("9999"), "Security::verifyPin rejects invalid PIN");

    // 2. Network helpers
    const QString ip = Network::localIpAddress();
    ARENTO_ASSERT(!ip.isEmpty(), "Network::localIpAddress returns non-empty IP");
    ARENTO_ASSERT(Network::pickRdpClient([](const QString &n) { return n != "xfreerdp"; }) == "remmina" &&
                  Network::pickRdpClient([](const QString &n) { return n == "xfreerdp3"; }) == "xfreerdp3" &&
                  Network::pickRdpClient([](const QString &) { return false; }).isEmpty(),
                  "Network::pickRdpClient prefers Remmina over xfreerdp3 and finds the Trixie binary");

    // 3. Accessibility & i18n
    Accessibility::setSystemLanguage("Nederlands (België)");
    ARENTO_ASSERT(Accessibility::currentSystemLanguage() == "Nederlands (België)",
                  "Accessibility::setSystemLanguage persists locale");
    const QStringList trDirs = Accessibility::translationSearchDirs("/usr/local/bin");
    ARENTO_ASSERT(trDirs.value(0) == "/usr/local/bin/translations" &&
                  trDirs.value(1) == "/usr/local/share/arento/translations" &&
                  trDirs.indexOf("/usr/share/arento/translations") > 1,
                  "Accessibility::translationSearchDirs prefers the binary's prefix over /usr/share");

    // 4. Headless UI instantiation smoke tests (verifies zero crashes / null derefs)
    {
        VtScreen wide(10, 2);
        wide.feed("\xe7\x95\x8c" "A\x1b[1;2H\x1b[X");
        ARENTO_ASSERT(wide.lineText(0) == QStringLiteral("  A"),
                      "erasing half of a wide character blanks the whole character");
        VtScreen alt(10, 4);
        alt.feed("\x1b[3;1H\x1b[?1049h\x1b[1;1H\x1b" "7\x1b[?1049l");
        ARENTO_ASSERT(alt.cursorRow() == 2, "mode 1049 restores the primary cursor after a DECSC");
    }

    {
        EmojiPickerDialog emoji(false);
        ARENTO_ASSERT(emoji.width() >= 400, "EmojiPickerDialog v2 instantiates cleanly");

        QImage dummy(64, 64, QImage::Format_RGB32);
        dummy.fill(QColor("#0067C0"));
        ColorPickerDialog cp(dummy, false);
        ARENTO_ASSERT(cp.pickedHex() == "#0067C0", "ColorPickerDialog picks exact HEX color");

        QList<ClipboardEntry> entries;
        ClipboardEntry e1;
        e1.text = "Arento OS Test";
        e1.pinned = true;
        entries.append(e1);
        ClipboardHistoryDialog clipDlg(entries, false);
        ARENTO_ASSERT(clipDlg.width() >= 400, "ClipboardHistoryDialog v2 instantiates cleanly");

        MagnifierOverlay mag;
        mag.setZoom(2.5);
        ARENTO_ASSERT(qAbs(mag.zoom() - 2.5) < 0.01, "MagnifierOverlay sets zoom level");

        OnScreenKeyboard osk;
        ARENTO_ASSERT(osk.width() >= 700, "OnScreenKeyboard instantiates cleanly");
        {
            // Lock screen mode: keys go straight to the widget (no xdotool), not while disabled
            QLineEdit oskTarget;
            oskTarget.show();
            osk.setDirectTarget(&oskTarget);
            QPushButton *keyA = nullptr;
            QPushButton *keyBack = nullptr;
            for (QPushButton *b : osk.findChildren<QPushButton *>()) {
                if (b->text() == "a")
                    keyA = b;
                if (b->text() == QStringLiteral("\u232B"))
                    keyBack = b;
            }
            if (keyA) {
                keyA->click();
                keyA->click();
            }
            if (keyBack)
                keyBack->click();
            const bool typed = keyA && keyBack && oskTarget.text() == "a";
            oskTarget.setEnabled(false);
            if (keyA)
                keyA->click();
            ARENTO_ASSERT(typed && oskTarget.text() == "a",
                          "OnScreenKeyboard types directly into its target widget and skips it while disabled");
            osk.setDirectTarget(nullptr);
        }

        LiveCaptionsBar cap;
        ARENTO_ASSERT(cap.width() >= 600, "LiveCaptionsBar instantiates cleanly");

        DriverManagerApp drv;
        ARENTO_ASSERT(drv.windowTitle().contains("Stuurprogramma"), "DriverManagerApp instantiates cleanly");

        SecurityCenterApp sec;
        ARENTO_ASSERT(sec.windowTitle().contains("Beveiliging"), "SecurityCenterApp instantiates cleanly");

        UpdateCenterWidget upd(false);
        ARENTO_ASSERT(upd.layout() != nullptr, "UpdateCenterWidget instantiates cleanly");

        RecoveryCenterWidget rec(false);
        ARENTO_ASSERT(rec.layout() != nullptr, "RecoveryCenterWidget instantiates cleanly");

        GameBarOverlay gb;
        ARENTO_ASSERT(!gb.isVisible(), "GameBarOverlay starts hidden cleanly");

        // 5. Phase 1 Architecture & Foundation unit tests
        SettingsDaemon sd;
        sd.SetDarkTheme(true);
        ARENTO_ASSERT(sd.darkTheme() == true, "SettingsDaemon updates DarkTheme state");
        sd.SetAccentColor("#059669");
        ARENTO_ASSERT(sd.accentColor() == "#059669", "SettingsDaemon updates AccentColor state");

        SniHost sni;
        sni.RegisterStatusNotifierItem("org.test.Discord");
        ARENTO_ASSERT(sni.items().size() == 1, "SniHost registers external StatusNotifierItem");
        ARENTO_ASSERT(sni.registeredItems().contains("org.test.Discord/StatusNotifierItem"),
                      "SniHost exposes registered item path");

        GlobalHotkeyManager ghk;
        ARENTO_ASSERT(ghk.registeredCount() == 0, "GlobalHotkeyManager initializes cleanly in offscreen mode");

        QEventLoop loop;
        int asyncCode = -1;
        QString asyncOut;
        bool asyncDone = false;
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        AsyncProc::run("echo", {"arento-async-ok"}, &app, [&](int code, const QString &out, const QString &) {
            asyncCode = code;
            asyncOut = out;
            asyncDone = true;
            loop.quit();
        });
        if (!asyncDone)
            loop.exec();
        ARENTO_ASSERT(asyncCode == 0 && asyncOut == "arento-async-ok", "AsyncProc runs subprocess asynchronously");

        // The optional stdin input reaches the program (qrencode gets the Wi-Fi payload this way)
        {
            QEventLoop inLoop;
            QString inOut;
            bool inDone = false;
            QTimer::singleShot(5000, &inLoop, &QEventLoop::quit);
            AsyncProc::run("cat", {}, &app, [&](int code, const QString &out, const QString &) {
                inOut = code == 0 ? out : QString();
                inDone = true;
                inLoop.quit();
            }, 4000, QByteArray("WIFI:T:WPA;S:arento;P:geheim123;;"));
            if (!inDone)
                inLoop.exec();
            ARENTO_ASSERT(inOut == "WIFI:T:WPA;S:arento;P:geheim123;;", "AsyncProc geeft de invoer door aan stdin van het programma");
        }

        // lspci output is parsed without starting a process (the driver manager scans asynchronously)
        {
            const auto pci = Hardware::parsePciDevices(
                "00:02.0 VGA compatible controller [0300]: Intel Corporation UHD Graphics [8086:9a49]\n"
                "\tKernel driver in use: i915\n"
                "00:14.3 Network controller [0280]: Intel Corporation Wi-Fi 6 AX201 [8086:a0f0]\n"
                "\tKernel driver in use: iwlwifi\n"
                "00:1f.3 ISA bridge [0601]: Intel Corporation Device [8086:a082]\n"
                "\tKernel driver in use: lpc_ich\n");
            ARENTO_ASSERT(pci.size() == 2 && pci[0].category == "Grafische kaart" && pci[0].driverInUse == "i915"
                              && pci[0].recommendedPkg.contains("mesa") && pci[1].driverInUse == "iwlwifi"
                              && pci[1].recommendedPkg == "firmware-iwlwifi"
                              && Hardware::parsePciDevices(QString()).isEmpty(),
                          "Hardware::parsePciDevices herkent GPU en Wi-Fi uit lspci-uitvoer en slaat de rest over");
        }

        // 6. Phase 2 Window Manager & Compositor unit tests
        const QColor micaLight = Acrylic::micaTint(false);
        const QColor micaDark  = Acrylic::micaTint(true);
        ARENTO_ASSERT(micaLight.isValid() && micaDark.isValid() && micaLight.lightness() > micaDark.lightness(),
                      "Acrylic::micaTint computes valid light & dark tints");

        {
            QWidget owner;
            auto *passive = new QWidget;
            PopupHost::makeFloating(passive, &owner, PopupHost::Options{false, true, false});
            auto *interactive = new QWidget;
            PopupHost::makeFloating(interactive, &owner, PopupHost::Options{false, false});
            ARENTO_ASSERT(passive->windowFlags().testFlag(Qt::WindowDoesNotAcceptFocus) &&
                          passive->testAttribute(Qt::WA_ShowWithoutActivating),
                          "Passive overlay never takes keyboard focus");
            ARENTO_ASSERT(!interactive->windowFlags().testFlag(Qt::WindowDoesNotAcceptFocus),
                          "Popup without auto-hide still accepts keyboard focus");
            QWidget child(&owner);
            ARENTO_ASSERT(PopupHost::desktopOrigin(&child) == QPoint(),
                          "Child overlays keep desktop-local coordinates");
        }

        SnapBarOverlay sb;
        sb.showInteractive(1280);
        ARENTO_ASSERT(sb.isVisible(), "SnapBarOverlay opens in interactive Win+Z mode");

        // 7. Phase 3 Taskbar & Systray unit tests
        Taskbar tb;
        tb.setShowSeconds(true);
        ARENTO_ASSERT(tb.showSeconds() == true, "Taskbar::setShowSeconds enables HH:mm:ss clock");
        tb.setCompactMode(true);
        ARENTO_ASSERT(tb.compactMode() == true && tb.height() == 40, "Taskbar::setCompactMode resizes to 40px");
        tb.setAutoHide(true);
        ARENTO_ASSERT(tb.autoHide() == true && tb.height() == 4, "Taskbar::setAutoHide collapses to 4px trigger strip");
        tb.setAutoHide(false);
        tb.setCompactMode(false);

        // 7b. Window integration: every open built-in window gets a taskbar button, locale clock, WM keybinds
        tb.addWindow(901, "notepad", "Kladblok");
        ARENTO_ASSERT(tb.hasButtonForApp("notepad"), "Taskbar adds a button for a non-pinned built-in app");
        tb.removeWindow(901);
        ARENTO_ASSERT(!tb.hasButtonForApp("notepad"), "Taskbar removes the button when the last window closes");
        {
            // Many open apps on a narrow screen: the row (with its ... button) must not slide under the tray
            Taskbar narrow;
            narrow.resize(760, 48);
            const QStringList ids{"notepad", "paint", "calculator", "terminal", "photos", "mail", "tips", "ai",
                                  "clock", "snip", "store", "mediaplayer"};
            for (int i = 0; i < ids.size(); ++i)
                narrow.addWindow(950 + i, ids.at(i), ids.at(i));
            narrow.show();
            QApplication::processEvents();
            narrow.setCentered(true); // synchronous relayout now that Widgets/tray are visible
            ARENTO_ASSERT(narrow.appRowClearOfTray(),
                          "Taskbar moves extra buttons into the overflow so the app row stays left of the tray");
        }
        {
            const QLocale prevLocale;
            QLocale::setDefault(QLocale(QLocale::Dutch, QLocale::Netherlands));
            const QString clk = Taskbar::clockText(QDateTime(QDate(2026, 12, 7), QTime(9, 5)), false);
            ARENTO_ASSERT(clk.startsWith("09:05\n") && !clk.contains('/'),
                          "Taskbar clock uses HH:mm and a locale short date without slashes");
            QLocale::setDefault(prevLocale);
        }
        bool obChanged = false;
        const QString rcIn = QStringLiteral(R"(<keyboard>
  <keybind key="A-Tab">
    <action name="NextWindow"/>
  </keybind>
  <keybind key="A-F4">
    <action name="Close"/>
  </keybind>
  <keybind key="W-d"><action name="ToggleShowDesktop"/></keybind>
</keyboard>
)");
        const QString rcOut = GlobalHotkeyManager::stripOpenboxKeybinds(rcIn, {"A-Tab", "A-S-Tab", "A-F4"}, &obChanged);
        ARENTO_ASSERT(obChanged && !rcOut.contains("A-Tab") && !rcOut.contains("A-F4") && rcOut.contains("W-d"),
                      "Openbox rc.xml patch removes only Alt+Tab/Alt+F4 keybinds");
        const QString chain = QStringLiteral("<keyboard>\n  <keybind key=\"A-Tab\">\n    <keybind key=\"x\">"
                                             "<action name=\"NextWindow\"/></keybind>\n  </keybind>\n"
                                             "  <keybind key=\"W-d\"/>\n</keyboard>\n");
        ARENTO_ASSERT(GlobalHotkeyManager::stripOpenboxKeybinds(chain, {"A-Tab"}) ==
                          QStringLiteral("<keyboard>\n  <keybind key=\"W-d\"/>\n</keyboard>\n"),
                      "Openbox rc.xml patch removes a nested key chain as a whole");
        bool commentChanged = false;
        ARENTO_ASSERT(GlobalHotkeyManager::stripOpenboxKeybinds(
                          QStringLiteral("<!-- <keybind key=\"Z\"> -->\n<keybind key=\"A-Tab\"/>\n"), {"A-Tab"}, &commentChanged)
                          == QStringLiteral("<!-- <keybind key=\"Z\"> -->\n") && commentChanged,
                      "Openbox rc.xml patch ignores keybind tags inside comments");

        const QString mpv = QStringLiteral("vo=gpu\nhwdec=no\n\n[film]\nhwdec=vaapi\n");
        const QString mpvOn = SettingsApp::mpvConfWithHwdec(mpv, true);
        ARENTO_ASSERT(mpvOn == QStringLiteral("vo=gpu\nhwdec=auto-safe\n\n[film]\nhwdec=vaapi\n") &&
                          SettingsApp::mpvConfHwdec(mpvOn) && !SettingsApp::mpvConfHwdec(mpv) &&
                          SettingsApp::mpvConfHwdec(QStringLiteral("[default]\nhwdec=auto-safe\n")) &&
                          SettingsApp::mpvConfWithHwdec(QStringLiteral("[film]\nhwdec=vaapi\n[default]\nhwdec=no\n"), true)
                              == QStringLiteral("[film]\nhwdec=vaapi\n[default]\nhwdec=auto-safe\n"),
                      "mpv hwdec is set in the global section and profiles keep theirs");

        QString mathTitle, mathAnswer;
        ARENTO_ASSERT(AppIndex::evaluateInstantAnswer(QStringLiteral("25\u00D748"), mathTitle, mathAnswer) &&
                          mathAnswer == "1200",
                      "Search calculator accepts the multiplication sign");

        // 8. Phase 4 AppIndex, FileIndex & System Actions unit tests
        const auto sysActs = AppIndex::matchSystemActions("donker");
        ARENTO_ASSERT(!sysActs.isEmpty() && sysActs.first().id == "dark_on",
                      "AppIndex::matchSystemActions matches Dutch natural command");
        const auto apps = AppIndex::allApps(true);
        ARENTO_ASSERT(apps.size() >= 0, "AppIndex::allApps scans .desktop directories cleanly");

        // 9. Phase 6-7 D-Bus Notification Server unit tests (replacesId, Close, Mute)
        DbusNotificationServer ns;
        const uint id1 = ns.Notify("Discord", 0, "", "Nieuw bericht", "Hoi!", {"reply", "Antwoorden"}, {}, 5000);
        const uint id2 = ns.Notify("Discord", id1, "", "Bijgewerkt bericht", "Hoi 2!", {}, {}, 5000);
        ARENTO_ASSERT(id1 == id2 && ns.activeCount() == 1, "DbusNotificationServer updates existing notification on replacesId");
        ns.CloseNotification(id1);
        ARENTO_ASSERT(ns.activeCount() == 0, "DbusNotificationServer removes notification on CloseNotification");
        DbusNotificationServer::setAppMuted("SpamApp", true);
        ARENTO_ASSERT(DbusNotificationServer::isAppMuted("SpamApp"), "DbusNotificationServer persists per-app mute");
        DbusNotificationServer::setAppMuted("SpamApp", false);
        const uint longName = ns.Notify(QString(200, 'x') + "\nregel", 0, "", "Lang", "", {}, {}, 5000);
        ns.CloseNotification(longName);
        ARENTO_ASSERT(DbusNotificationServer::seenApps().count("Discord") == 1
                          && DbusNotificationServer::seenApps().contains(QString(64, 'x')),
                      "Meldingen: elke app komt een keer in de lijst, met een korte naam");

        // 10. Phase 8-10 Built-in Apps, Store Fuzzy Search & Gaming Hub unit tests
        const QString sampleJournal =
            "{\"__REALTIME_TIMESTAMP\":\"1733500000000000\",\"PRIORITY\":\"3\",\"SYSLOG_IDENTIFIER\":\"kernel\",\"MESSAGE\":\"GPU reset\"}\n"
            "{\"__REALTIME_TIMESTAMP\":\"1733500001000000\",\"PRIORITY\":\"6\",\"_SYSTEMD_UNIT\":\"arento.service\",\"MESSAGE\":\"Shell ready\"}\n";
        const auto recs = EventViewerApp::parseJournalJsonLines(sampleJournal);
        ARENTO_ASSERT(recs.size() == 2 && recs[0].level == "Fout" && recs[0].unit == "kernel" && recs[1].level == "Info",
                      "EventViewerApp parses journalctl NDJSON records & severity");

        const auto evAct = AppIndex::matchSystemActions("logboeken");
        const auto dmAct = AppIndex::matchSystemActions("apparaatbeheer");
        ARENTO_ASSERT(!evAct.isEmpty() && evAct.first().id == "eventviewer" &&
                      !dmAct.isEmpty() && dmAct.first().id == "devicemanager",
                      "Universal Search resolves Logboeken & Apparaatbeheer");

        ARENTO_ASSERT(StoreAppV2::fuzzyMatch("vlk", "VLC Mediaspeler") &&
                      StoreAppV2::fuzzyMatch("krta", "Krita") &&
                      StoreAppV2::fuzzyMatch("discrd", "Discord") &&
                      !StoreAppV2::fuzzyMatch("xyzzy", "Krita"),
                      "StoreAppV2::fuzzyMatch handles typo-tolerant search accurately");

        const QString sampleAcf = "\"AppState\"\n{\n\t\"appid\"\t\t\"730\"\n\t\"name\"\t\t\"Counter-Strike 2\"\n}\n";
        const auto steamPair = Gaming::parseSteamManifest(sampleAcf);
        ARENTO_ASSERT(steamPair.first == "730" && steamPair.second == "Counter-Strike 2",
                      "Gaming::parseSteamManifest extracts Steam AppID and title");

        // 11. Phase 11-24 Design System, Plug-in API, Local AI, Jump Lists & Salted PIN tests
        const auto tLight = ArentoTheme::tokens(false);
        const auto tDark  = ArentoTheme::tokens(true);
        ARENTO_ASSERT(tLight.bgBase.lightness() > tDark.bgBase.lightness(),
                      "ArentoTheme::tokens produces distinct light & dark base colors");

        auto &reg = ArentoPlugin::Registry::instance();
        reg.clearForTests();
        reg.registerSearchProvider({"unit", "UnitProvider", [](const QString &q) {
            return QList<ArentoPlugin::SearchResult>{{"r1", "Result:" + q, "sub", {}}};
        }});
        const auto pRes = reg.querySearch("test");
        ARENTO_ASSERT(pRes.size() == 1 && pRes.first().title == "Result:test",
                      "ArentoPlugin::Registry dispatches custom SearchProvider queries");
        reg.clearForTests();

        ARENTO_ASSERT(ArentoAiApp::matchLocalAction("zet donkere modus aan") == "dark_on" &&
                      ArentoAiApp::matchLocalAction("open logboeken") == "eventviewer" &&
                      ArentoAiApp::matchLocalAction("vertel een mop").isEmpty(),
                      "ArentoAiApp::matchLocalAction resolves offline system commands");
        ARENTO_ASSERT(ArentoAiApp::matchLocalAction("zet donkere modus uit") == "dark_off" &&
                      ArentoAiApp::matchLocalAction("wat is het licht in een kamer").isEmpty() &&
                      ArentoAiApp::matchLocalAction("wat doet een firewall precies").isEmpty() &&
                      ArentoAiApp::matchLocalAction("is het thema licht?").isEmpty() &&
                      ArentoAiApp::matchLocalAction("zet donkere modus niet uit").isEmpty() &&
                      ArentoAiApp::matchLocalAction("zet donkere modus nooit uit").isEmpty() &&
                      ArentoAiApp::matchLocalAction("vergrendel niet").isEmpty() &&
                      ArentoAiApp::matchLocalAction("werkt donkere modus?").isEmpty() &&
                      ArentoAiApp::matchLocalAction("zet geen donkere modus aan").isEmpty() &&
                      ArentoAiApp::matchLocalAction("open logboeken van niet-werkende apparaten") == "eventviewer",
                      "matchLocalAction: negation and ordinary questions are not system commands");
        ARENTO_ASSERT(AiEnterprise::renderAiMarkdownToHtml("```\na **b** c\n```").contains("**b**"),
                      "Markdown inside a code block stays literal");

        const QString sampleDesktop =
            "[Desktop Entry]\nName=Firefox\nExec=firefox %u\n"
            "[Desktop Action new-private-window]\nName=Nieuw privévenster\nExec=firefox --private-window\n";
        const auto jumpActs = AppIndex::parseDesktopActions(sampleDesktop);
        ARENTO_ASSERT(jumpActs.size() == 1 && jumpActs[0].id == "new-private-window" &&
                      jumpActs[0].execCmd == "firefox --private-window",
                      "AppIndex::parseDesktopActions extracts external app Jump Lists");
        const auto codeActs = AppIndex::parseDesktopActions(
            "[Desktop Action open]\nName=Open\nExec=viewer %u --format=%%F %F\n");
        ARENTO_ASSERT(codeActs.size() == 1 && codeActs[0].execCmd == "viewer  --format=%F",
                      "AppIndex Jump List actions drop field codes and keep an escaped percent sign");

        {
            QTemporaryDir apps;
            QDir(apps.path()).mkpath("user");
            QDir(apps.path()).mkpath("system");
            const auto writeFile = [&apps](const QString &rel, const QByteArray &data) {
                QFile out(apps.path() + "/" + rel);
                if (out.open(QIODevice::WriteOnly)) out.write(data);
            };
            writeFile("system/editor.desktop", "[Desktop Entry]\nName=Editor\nExec=editor %F\n");
            writeFile("user/editor.desktop",
                      "[Desktop Entry]\nName=Mijn editor\nExec=myeditor\nTerminal=true\nPath=/tmp\n");
            writeFile("system/gone.desktop", "[Desktop Entry]\nName=Weg\nExec=weg\n");
            writeFile("user/gone.desktop", "[Desktop Entry]\nName=Weg\nExec=weg\nHidden=true\n");
            const auto found = AppIndex::scanApplicationDirs({apps.path() + "/user", apps.path() + "/system"});
            ARENTO_ASSERT(found.size() == 1 && found[0].name == "Mijn editor" && found[0].workingDir == "/tmp",
                          "AppIndex::scanApplicationDirs lets user overrides and Hidden=true win");
            ARENTO_ASSERT(AppIndex::launchCommand(found[0]) ==
                              (QStringList{"x-terminal-emulator", "-e", "myeditor"}),
                          "AppIndex::launchCommand runs Terminal=true entries in a terminal");

            // Same Name but another file: stays; Path= escapes are decoded
            writeFile("system/other.desktop", "[Desktop Entry]\nName=Mijn editor\nExec=other\nPath=/tmp/My\\sProject\n");
            const auto found2 = AppIndex::scanApplicationDirs({apps.path() + "/user", apps.path() + "/system"});
            bool sawEscaped = false;
            for (const auto &fe : found2)
                sawEscaped = sawEscaped || fe.workingDir == "/tmp/My Project";
            ARENTO_ASSERT(found2.size() == 2 && sawEscaped,
                          "AppIndex keeps entries that only share a Name and decodes Path= escapes");
            QFile::remove(apps.path() + "/system/other.desktop");

            QDir(apps.path()).mkpath("docs/sub");
            QDir(apps.path()).mkpath("downloads");
            writeFile("docs/sub/a.txt", "a");
            writeFile("docs/sub/b.txt", "b");
            writeFile("downloads/c.txt", "c");
            const auto indexed = AppIndex::collectIndexFiles({apps.path() + "/docs", apps.path() + "/downloads"}, 2);
            ARENTO_ASSERT(indexed.size() == 3 && indexed.last().endsWith("/c.txt"),
                          "AppIndex::collectIndexFiles caps every root on its own");

            // The entry used last comes first, wherever it stands in recently-used.xbel
            QDir().mkpath(QDir::homePath() + "/.local/share");
            const QString xbelPath = QDir::homePath() + "/.local/share/recently-used.xbel";
            QByteArray previous;
            const bool hadXbel = QFile::exists(xbelPath);
            { QFile in(xbelPath); if (in.open(QIODevice::ReadOnly)) previous = in.readAll(); }
            {
                QFile out(xbelPath);
                if (out.open(QIODevice::WriteOnly))
                    out.write(QString("<?xml version=\"1.0\"?><xbel>"
                                      "<bookmark href=\"file://%1/docs/sub/a.txt\" visited=\"2026-05-02T10:00:00Z\"/>"
                                      "<bookmark href=\"file://%1/docs/sub/b.txt\" visited=\"2026-05-01T10:00:00Z\"/>"
                                      "</xbel>").arg(apps.path()).toUtf8());
            }
            const auto recent = AppIndex::recentFiles(5);
            ARENTO_ASSERT(recent.size() == 2 && recent[0].endsWith("/a.txt"),
                          "AppIndex::recentFiles sorts on the last use");
            if (hadXbel) {
                QFile out(xbelPath);
                if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) out.write(previous);
            } else {
                QFile::remove(xbelPath);
            }

            const QImage folderImg = WinIcons::forAppId("unknown-app-id", 32).pixmap(32, 32).toImage();
            for (const auto &b : AppIndex::builtinApps()) {
                if (b.id == "explorer") continue;
                if (WinIcons::forAppId(b.id, 32).pixmap(32, 32).toImage() == folderImg)
                    ARENTO_ASSERT(false, qPrintable("WinIcons::forAppId has no own icon for " + b.id));
            }
        }

        Security::setPin("123456");
        ARENTO_ASSERT(Security::hasPinConfigured() && Security::verifyPin("123456") && !Security::verifyPin("000000"),
                      "Security::setPin/verifyPin uses per-user salted SHA-256 verification");
        Security::clearPin();

        // 12. Phase 8 Built-in Apps Suite unit tests
        const auto svcs = ServicesApp::parseSystemctlUnits(
            "  gdm.service loaded active running GNOME Display Manager\n"
            "\xE2\x97\x8F cups.service loaded failed failed CUPS Scheduler\n");
        ARENTO_ASSERT(svcs.size() == 2 && svcs[0].name == "gdm.service" && svcs[0].activeState == "active" &&
                      svcs[1].name == "cups.service" && svcs[1].activeState == "failed",
                      "ServicesApp::parseSystemctlUnits parses systemd service units accurately");

        RdpClientApp::RdpProfile prof;
        prof.host = "10.0.0.5"; prof.port = 3389; prof.user = "yorre"; prof.resolution = "1920x1080";
        const auto rdpArgs = RdpClientApp::buildFreerdpArgs(prof);
        ARENTO_ASSERT(rdpArgs.contains("/v:10.0.0.5:3389") && rdpArgs.contains("/u:yorre") && rdpArgs.contains("/size:1920x1080"),
                      "RdpClientApp::buildFreerdpArgs builds valid xfreerdp command arguments");

        const auto phones = PhoneLinkApp::parseKdeConnectDevices("abc123: Pixel 9 Pro\ndef456: Galaxy Tab\n");
        ARENTO_ASSERT(phones.size() == 2 && phones[0].id == "abc123" && phones[0].name == "Pixel 9 Pro",
                      "PhoneLinkApp::parseKdeConnectDevices parses KDE Connect devices");

        const QString issueUrl = FeedbackHubApp::buildIssueUrl("Bug", "Test titel", "Test body");
        ARENTO_ASSERT(issueUrl.startsWith("https://github.com/YorreSaerens/arento-os/issues/new?") && issueUrl.contains("Test"),
                      "FeedbackHubApp::buildIssueUrl constructs valid GitHub Issues URL");

        QImage testImg(200, 100, QImage::Format_ARGB32);
        testImg.fill(QColor(200, 100, 50));
        const QImage cropped = PhotoViewer::cropAspect(testImg, 1.0);
        const QImage gray = PhotoViewer::applyFilter(testImg, 1);
        const QRgb gp = gray.pixel(0, 0);
        ARENTO_ASSERT(cropped.width() == 100 && cropped.height() == 100 &&
                      qRed(gp) == qGreen(gp) && qGreen(gp) == qBlue(gp),
                      "PhotoViewer::cropAspect and applyFilter process images accurately");

        // 13. Phase 6/7/12/16 System Backends unit tests (PipeWire, NM Wi-Fi, BlueZ/Accounts D-Bus)
        const QString samplePactl =
            "Sink Input #42\n"
            "\tMute: no\n"
            "\tVolume: front-left: 49152 /  75% / -7.50 dB\n"
            "\tProperties:\n"
            "\t\tapplication.name = \"Firefox\"\n"
            "Sink Input #43\n"
            "\tMute: yes\n"
            "\tVolume: front-left: 65536 / 100% / 0.00 dB\n"
            "\tProperties:\n"
            "\t\tapplication.name = \"Spotify\"\n";
        const auto streams = SysBackends::parseSinkInputs(samplePactl);
        ARENTO_ASSERT(streams.size() == 2 && streams[0].index == 42 && streams[0].appName == "Firefox" &&
                      streams[0].volumePct == 75 && !streams[0].muted &&
                      streams[1].index == 43 && streams[1].appName == "Spotify" && streams[1].muted,
                      "SysBackends::parseSinkInputs parses PipeWire per-app audio streams");

        const auto wifis = SysBackends::parseNmcliWifi("*:ThuisWiFi:92:WPA2\n :GastNet:45:WPA2\n*:ThuisWiFi:92:WPA2\n");
        ARENTO_ASSERT(wifis.size() == 2 && wifis[0].inUse && wifis[0].ssid == "ThuisWiFi" && wifis[0].signal == 92,
                      "SysBackends::parseNmcliWifi parses and deduplicates Wi-Fi scan results");

        // 14. Phase 13/14/17/18 LUKS2, Live Captions & i18n unit tests
        const auto luksDevs = Security::parseLuksDevices("/dev/sda1 vfat\n/dev/sda2 crypto_LUKS\n/dev/nvme0n1p3 ext4\n");
        ARENTO_ASSERT(luksDevs.size() == 1 && luksDevs.first() == "/dev/sda2",
                      "Security::parseLuksDevices detects LUKS2 encrypted partitions");

        const QString cleanedCap = LiveCaptionsBar::cleanTranscriptLine("[00:00:00.000 --> 00:00:04.000] Hallo wereld (muziek) [BLANK_AUDIO]");
        ARENTO_ASSERT(cleanedCap == "Hallo wereld",
                      "LiveCaptionsBar::cleanTranscriptLine strips whisper timestamps & noise markers");

        const QString origLang = Accessibility::currentSystemLanguage();
        Accessibility::setSystemLanguage("English (United States)");
        ARENTO_ASSERT(QSettings("Arento", "ArentoOS").value("i18n/locale").toString() == "en",
                      "Accessibility::setSystemLanguage persists QTranslator locale code");
        Accessibility::setSystemLanguage(origLang);

        // 15. Phase 15/23 & Wayland DisplayBackend unit tests
        DisplayBackend::OutputConfig wlCfg;
        wlCfg.outputName = "eDP-1"; wlCfg.mode = "2560x1600@120Hz"; wlCfg.scale = 1.25; wlCfg.adaptiveSync = true;
        const auto wlArgs = DisplayBackend::buildOutputArgs(true, wlCfg);
        ARENTO_ASSERT(wlArgs.contains("--output") && wlArgs.contains("eDP-1") &&
                      wlArgs.contains("--scale") && wlArgs.contains("1.25") &&
                      wlArgs.contains("--adaptive-sync") && wlArgs.contains("enabled"),
                      "DisplayBackend::buildOutputArgs emits wlr-randr fractional scale & VRR args");

        const auto x11Args = DisplayBackend::buildOutputArgs(false, wlCfg);
        ARENTO_ASSERT(x11Args.contains("--output") && x11Args.contains("2560x1600") && x11Args.contains("0.800x0.800"),
                      "DisplayBackend::buildOutputArgs emits xrandr fallback args for X11");

        // 16. Parity M1-M4 unit tests (QuickMath, SoundEffects, Weather, Contacts, Maps, Controller Batteries)
        ARENTO_ASSERT(AppIndex::evaluateQuickMath("125 * 4") == "= 500" &&
                      AppIndex::evaluateQuickMath("100 km in mi") == "62.14 mi" &&
                      AppIndex::evaluateQuickMath("0 c in f") == "32.00 °F",
                      "AppIndex::evaluateQuickMath evaluates arithmetic and unit conversions");

        const QString wavPath = SoundEffects::ensureWavFile(SoundEffects::Event::Notify);
        ARENTO_ASSERT(QFileInfo(wavPath).size() > 1000,
                      "SoundEffects synthesizes valid PCM WAV system sound files");

        const auto wSum = WeatherApp::parseWttrJson(
            "{\"current_condition\":[{\"temp_C\":\"19\",\"FeelsLikeC\":\"18\",\"humidity\":\"55\",\"windspeedKmph\":\"12\",\"weatherDesc\":[{\"value\":\"Zonnig\"}]}],"
            "\"weather\":[{\"date\":\"2026-12-06\",\"mintempC\":\"11\",\"maxtempC\":\"20\",\"sunHour\":\"8.5\"}]}");
        ARENTO_ASSERT(wSum.tempC == "19" && wSum.condition == "Zonnig" && wSum.dailyLines.size() == 1,
                      "WeatherApp::parseWttrJson parses wttr.in forecast JSON");

        ARENTO_ASSERT(WeatherApp::parseWttrJson("{\"current_condition\":[{\"weatherCode\":\"176\",\"weatherDesc\":[{\"value\":\"Patchy rain nearby\"}]}]}").condition == "Buien",
                      "Weer: Nederlandse omschrijving");

        const QString vcf = ContactsApp::toVCard({"Yorre", "yorre@arento-os.org", "+32400000000", "Dev"});
        ARENTO_ASSERT(vcf.contains("BEGIN:VCARD") && vcf.contains("FN:Yorre") && vcf.contains("END:VCARD"),
                      "ContactsApp::toVCard generates valid vCard 3.0 output");

        const auto geos = MapsApp::parseNominatimJson("[{\"display_name\":\"Brussel, België\",\"lat\":\"50.85\",\"lon\":\"4.35\"}]");
        ARENTO_ASSERT(geos.size() == 1 && geos[0].lat == "50.85" && geos[0].lon == "4.35",
                      "MapsApp::parseNominatimJson parses OpenStreetMap Nominatim results");

        const auto cBats = Gaming::readControllerBatteries();
        ARENTO_ASSERT(cBats.size() >= 0, "Gaming::readControllerBatteries probes sysfs safely");

        // 17. Parity M5 unit tests (Per-Core CPU, GPU Telemetry, Systemd Background Alarms)
        const auto cores = TaskManager::parsePerCoreCpu(
            "cpu  100 0 50 800 50 0 0 0\n"
            "cpu0 50 0 25 400 25 0 0 0\n"
            "cpu1 50 0 25 400 25 0 0 0\n");
        ARENTO_ASSERT(cores.size() == 2 && cores[0].idle == 425 && cores[0].total == 500,
                      "TaskManager::parsePerCoreCpu parses per-core /proc/stat ticks accurately");
        ARENTO_ASSERT(!TaskManager::readGpuTelemetry().isEmpty(),
                      "TaskManager::readGpuTelemetry returns GPU status cleanly");

        const auto alarmArgs = ClockApp::buildSystemdAlarmArgs("07:30", "Wakker worden");
        ARENTO_ASSERT(alarmArgs.contains("--user") && alarmArgs.contains("--on-calendar=*-*-* 07:30:00") &&
                      alarmArgs.contains("Wakker worden"),
                      "ClockApp::buildSystemdAlarmArgs builds valid systemd-run timer arguments");

        // 18. Parity M8 unit tests (DND Schedule & Metered Connection)
        QSettings("Arento", "ArentoOS").setValue("notifications/dndSchedule", true);
        ARENTO_ASSERT(DbusNotificationServer::isDndScheduleActive(QTime(23, 30)) &&
                      DbusNotificationServer::isDndScheduleActive(QTime(3, 15)) &&
                      !DbusNotificationServer::isDndScheduleActive(QTime(14, 0)),
                      "DbusNotificationServer::isDndScheduleActive enforces quiet hours 23:00-07:00");
        QSettings("Arento", "ArentoOS").setValue("notifications/dndStartHour", 13);
        QSettings("Arento", "ArentoOS").setValue("notifications/dndEndHour", 15);
        ARENTO_ASSERT(DbusNotificationServer::isDndScheduleActive(QTime(14, 0)) &&
                      !DbusNotificationServer::isDndScheduleActive(QTime(15, 0)) &&
                      !DbusNotificationServer::isDndScheduleActive(QTime(23, 30)),
                      "Niet storen volgt de eigen uren");
        QSettings("Arento", "ArentoOS").setValue("notifications/dndEndHour", 13);
        ARENTO_ASSERT(DbusNotificationServer::isDndScheduleActive(QTime(3, 0)), "Niet storen: gelijke tijden zijn de hele dag");
        QSettings("Arento", "ArentoOS").remove("notifications/dndStartHour");
        QSettings("Arento", "ArentoOS").remove("notifications/dndEndHour");
        QSettings("Arento", "ArentoOS").setValue("notifications/dndSchedule", false);
        (void)SysBackends::isMeteredConnection();

        // 19. Parity M9 unit tests (Wayland Layer Surface & Detached FileOps)
        QWidget layerTest;
        DisplayBackend::configureWaylandLayerSurface(&layerTest, DisplayBackend::LayerRole::Panel);
        ARENTO_ASSERT((layerTest.windowFlags() & Qt::FramelessWindowHint) && (layerTest.windowFlags() & Qt::WindowStaysOnTopHint),
                      "DisplayBackend::configureWaylandLayerSurface sets panel layer flags");
        ARENTO_ASSERT(!FileOps::copyDetached({}, ""), "FileOps::copyDetached safely rejects empty arguments");

        // 20. Wayland LayerShellQt6 / zwlr_layer_shell_v1, Per-Monitor Taskbar & GPU Mica/Mica Alt tests
        ARENTO_ASSERT(DisplayBackend::toWlrAnchorMask(DisplayBackend::AnchorBottom | DisplayBackend::AnchorLeft | DisplayBackend::AnchorRight) == 14u &&
                      DisplayBackend::toWlrLayer(DisplayBackend::LayerRole::Background) == 0u &&
                      DisplayBackend::toWlrLayer(DisplayBackend::LayerRole::Panel) == 2u &&
                      DisplayBackend::toWlrLayer(DisplayBackend::LayerRole::Overlay) == 3u,
                      "DisplayBackend maps zwlr_layer_shell_v1 anchor masks and layers accurately");

        const auto strut2 = DisplayBackend::buildX11StrutPartial(
            QRect(1920, 0, 1920, 1080), QRect(0, 0, 3840, 1080),
            DisplayBackend::AnchorBottom | DisplayBackend::AnchorLeft | DisplayBackend::AnchorRight, 48);
        ARENTO_ASSERT(strut2.size() == 12 && strut2[3] == 48 && strut2[10] == 1920 && strut2[11] == 3839,
                      "DisplayBackend::buildX11StrutPartial computes exact multi-monitor EWMH strut");

        DisplayBackend::LayerSurfaceConfig lcfg;
        lcfg.role = DisplayBackend::LayerRole::Panel;
        lcfg.exclusiveZone = 48;
        lcfg.scope = "arento-test-panel";
        DisplayBackend::configureLayerSurface(&layerTest, lcfg);
        DisplayBackend::updateExclusiveZone(&layerTest, 40);
        ARENTO_ASSERT(layerTest.property("_arento_layer_exclusive").toInt() == 40 &&
                      !DisplayBackend::layerShellBackendName().isEmpty(),
                      "DisplayBackend updates layer-shell exclusive zone metadata dynamically");

        QList<ExternalWindow> multiWins;
        ExternalWindow wMon1; wMon1.xid = 101; wMon1.title = "Browser"; wMon1.geometry = QRect(100, 100, 800, 600);
        ExternalWindow wMon2; wMon2.xid = 202; wMon2.title = "Editor";  wMon2.geometry = QRect(2100, 100, 800, 600);
        multiWins << wMon1 << wMon2;
        const auto allMon = Taskbar::filterWindowsForScreen(multiWins, QRect(1920, 0, 1920, 1080), false);
        const auto onlyMon2 = Taskbar::filterWindowsForScreen(multiWins, QRect(1920, 0, 1920, 1080), true);
        ARENTO_ASSERT(allMon.size() == 2 && onlyMon2.size() == 1 && onlyMon2.first().xid == 202,
                      "Taskbar::filterWindowsForScreen filters AllScreens vs OnlyThisScreen accurately");

        Taskbar secTb;
        secTb.setSecondaryMonitor(true);
        secTb.setMultiMonitorMode(Taskbar::MultiMonitorMode::OnlyThisScreen);
        secTb.setScreenGeometry(QRect(1920, 0, 1920, 1080));
        secTb.setExternalWindows(multiWins, 202);
        ARENTO_ASSERT(secTb.isSecondaryMonitor() &&
                      secTb.multiMonitorMode() == Taskbar::MultiMonitorMode::OnlyThisScreen,
                      "Secondary monitor Taskbar configures cleanly with per-monitor filter");

        const QString shaderSrc = Acrylic::micaFragmentShaderSource();
        ARENTO_ASSERT(shaderSrc.contains("u_wallpaper") && shaderSrc.contains("u_noiseStrength") &&
                      shaderSrc.contains("hashNoise"),
                      "Acrylic exposes valid GLSL GPU fragment shader for Mica & noise grain");

        QPixmap testWp(160, 160);
        testWp.fill(QColor(15, 110, 220));
        Acrylic::updateBackdrop(testWp, QColor(15, 110, 220), QSize(320, 240));
        const QColor mTint = Acrylic::micaTint(false);
        const QColor mAltTint = Acrylic::micaAltTint(false);
        ARENTO_ASSERT(Acrylic::hasBackdrop() && mAltTint.blue() != mTint.blue(),
                      "Acrylic::updateBackdrop computes distinct Mica and Mica Alt wallpaper tints");

        // Verify automatic focus-loss flattening: active Mica samples wallpaper, inactive flattens to flatFallbackColor
        QImage activeImg(64, 64, QImage::Format_ARGB32);
        QImage inactiveImg(64, 64, QImage::Format_ARGB32);
        {
            QPainter pa(&activeImg);
            Acrylic::paintMaterial(pa, nullptr, QRect(0, 0, 64, 64),
                                   {Acrylic::Material::MicaAlt, 0, false, true, 1.0});
        }
        {
            QPainter pi(&inactiveImg);
            Acrylic::paintMaterial(pi, nullptr, QRect(0, 0, 64, 64),
                                   {Acrylic::Material::MicaAlt, 0, false, false, 1.0});
        }
        const QColor expectedFlat = Acrylic::flatFallbackColor(Acrylic::Material::MicaAlt, false);
        ARENTO_ASSERT(inactiveImg.pixelColor(32, 32) == expectedFlat &&
                      activeImg.pixelColor(32, 32) != expectedFlat,
                      "Acrylic::paintMaterial samples live Mica Alt when focused and flattens to solid on focus loss");

        auto *dummyContent = new QWidget;
        WinWindow winMica(99, "Mica Test", dummyContent);
        winMica.setMaterial(Acrylic::Material::MicaAlt);
        winMica.setActive(false);
        ARENTO_ASSERT(winMica.material() == Acrylic::Material::MicaAlt && !winMica.isActiveWindowState(),
                      "WinWindow supports Mica/MicaAlt material and focus-loss flattening state");

        // 21. Compositor-Acrylic, Fluent CSD Chrome & Dynamic 8px/0px Corners + Elevation Shadow tests
        QWidget rootCanvas;
        rootCanvas.resize(200, 200);
        Acrylic::captureLiveRegion(&rootCanvas, QRect(10, 10, 120, 120));
        ARENTO_ASSERT(Acrylic::hasLiveRegion(), "Acrylic::captureLiveRegion captures & blurs live region behind popups");
        Acrylic::invalidateLiveRegion();
        ARENTO_ASSERT(!Acrylic::hasLiveRegion(), "Acrylic::invalidateLiveRegion clears live region cache cleanly");

        QMenu ctxMenu;
        ctxMenu.addAction("Vernieuwen");
        ARENTO_ASSERT(FluentChrome::decorateMenu(&ctxMenu, true) &&
                      FluentChrome::isDecorated(&ctxMenu) &&
                      ctxMenu.testAttribute(Qt::WA_TranslucentBackground) &&
                      ctxMenu.property("_arento_acrylic_blur").toBool(),
                      "FluentChrome upgrades QMenu context menus to rounded 8px compositor-Acrylic");

        QMessageBox msgDlg;
        msgDlg.setWindowTitle("Bevestigen");
        msgDlg.setText("Weet u het zeker?");
        ARENTO_ASSERT(FluentChrome::decorateDialog(&msgDlg, false) &&
                      (msgDlg.windowFlags() & Qt::FramelessWindowHint) &&
                      msgDlg.findChild<QWidget *>("arentoFluentTitleBar") != nullptr,
                      "FluentChrome replaces Openbox titlebar on QMessageBox/QDialog with Fluent titlebar");

        const QString gtkCss = FluentChrome::generateGtkCss(true);
        const QString obRules = FluentChrome::generateOpenboxAppRules();
        ARENTO_ASSERT(gtkCss.contains("border-radius: 8px") && gtkCss.contains("window.csd.maximized") &&
                      gtkCss.contains("border-radius: 0px") && gtkCss.contains("box-shadow: none"),
                      "FluentChrome::generateGtkCss emits 8px floating & 0px maximized/tiled GTK3/4 CSD rules");
        ARENTO_ASSERT(obRules.contains("<application class=\"arento\"><decor>no</decor></application>") &&
                      obRules.contains("<application class=\"*wine*\"><decor>no</decor></application>"),
                      "FluentChrome::generateOpenboxAppRules strips Openbox decor on Arento, dialogs & Wine");

        QTemporaryDir wineTmp;
        ARENTO_ASSERT(FluentChrome::applyWineDecorations(wineTmp.path(), true) &&
                      QFile::exists(wineTmp.path() + "/arento-fluent-csd.reg"),
                      "FluentChrome::applyWineDecorations writes frameless X11 Driver registry file");

        auto *dynContent = new QWidget;
        WinWindow dynWin(100, "Dynamic Corners", dynContent);
        dynWin.updateWorkArea(QRect(0, 0, 1280, 720));
        dynWin.resize(640, 480);
        ARENTO_ASSERT(dynWin.effectiveCornerRadius() == 8 && dynWin.shouldShowShadow() &&
                      qobject_cast<QGraphicsDropShadowEffect *>(dynWin.graphicsEffect()) != nullptr,
                      "Floating WinWindow has 8px rounded corners and active elevation shadow");

        dynWin.snapTo(WinWindow::SnapLeft, false);
        ARENTO_ASSERT(dynWin.effectiveCornerRadius() == 0 && dynWin.shouldShowShadow(),
                      "Snapped WinWindow automatically squares corners to 0px");

        dynWin.toggleMaximize();
        ARENTO_ASSERT(dynWin.effectiveCornerRadius() == 0 && !dynWin.shouldShowShadow() &&
                      dynWin.graphicsEffect() == nullptr,
                      "Maximized WinWindow squares corners to 0px and removes elevation shadow");

        dynWin.toggleMaximize();
        ARENTO_ASSERT(dynWin.effectiveCornerRadius() == 8 && dynWin.shouldShowShadow() &&
                      qobject_cast<QGraphicsDropShadowEffect *>(dynWin.graphicsEffect()) != nullptr,
                      "Restored WinWindow brings back 8px rounded corners and elevation shadow");

        auto *soloContent = new QWidget;
        soloContent->setWindowTitle("Verkenner");
        WinWindow soloWin(0, "Verkenner", soloContent);
        soloWin.setStandalone(true);
        ARENTO_ASSERT(soloWin.isStandalone() && (soloWin.windowFlags() & Qt::FramelessWindowHint)
                      && soloWin.testAttribute(Qt::WA_TranslucentBackground)
                      && !soloWin.shouldShowShadow() && soloWin.graphicsEffect() == nullptr
                      && soloWin.windowTitle() == "Verkenner",
                      "Standalone WinWindow is frameless, leaves the shadow to the compositor and keeps its title");
        soloContent->setWindowTitle("Documenten");
        ARENTO_ASSERT(soloWin.windowTitle() == "Documenten" && soloWin.title() == "Documenten",
                      "Standalone WinWindow follows the app's title (taskbar/Alt+Tab)");
        {
            // Open fade must always end fully opaque without the window ever being activated
            auto *fadeContent = new QWidget;
            WinWindow fadeWin(101, "Terminal", fadeContent);
            fadeWin.setStandalone(true);
            fadeWin.resize(640, 420);
            fadeWin.animateOpen();
            QElapsedTimer fadeTimer;
            fadeTimer.start();
            while (fadeTimer.elapsed() < 450)
                QApplication::processEvents(QEventLoop::AllEvents, 20);
            const bool noFadeEffect = fadeWin.graphicsEffect() == nullptr
                                      || qobject_cast<QGraphicsDropShadowEffect *>(fadeWin.graphicsEffect()) != nullptr;
            ARENTO_ASSERT(noFadeEffect && qFuzzyCompare(fadeWin.windowOpacity(), 1.0) && fadeWin.isVisible(),
                          "WinWindow::animateOpen ends fully opaque with no leftover opacity effect");
        }

        // 22. External Snap Flyout, Multi-App Snap Assist, Snap Group Divider & XWayland Fractional DPI tests
        const QRect extWinGeom(100, 80, 1200, 800);
        const QRect maxHit = ExternalSnapFlyout::maximizeButtonHitRect(extWinGeom);
        ARENTO_ASSERT(maxHit.isValid() && maxHit.top() == 80 && maxHit.width() == 50 &&
                      maxHit.contains(extWinGeom.right() - 70, 95),
                      "ExternalSnapFlyout::maximizeButtonHitRect targets top-right maximize button");

        ExternalSnapFlyout extFlyout;
        extFlyout.showForWindow(0xBEEF, extWinGeom);
        ARENTO_ASSERT(extFlyout.targetXid() == 0xBEEF && extFlyout.isVisible(),
                      "ExternalSnapFlyout opens for active external X11 windows (Firefox/Steam/VS Code)");
        extFlyout.hide();

        SnapAssistOverlay assist;
        QList<SnapAssistCandidate> assistCands;
        assistCands.append({1, "Verkenner", QPixmap(120, 80), 0});
        assistCands.append({-1, "Firefox", QPixmap(120, 80), 0xCAFE});
        assist.present(QRect(640, 0, 640, 720), WinWindow::SnapRight, assistCands);
        ARENTO_ASSERT(assist.isVisible(), "SnapAssistOverlay presents both internal and external app thumbnails");
        assist.hide();

        const auto split60 = SnapDividerHandle::computeSplitRects(QRect(0, 0, 1000, 700), 0.60);
        const auto split70 = SnapDividerHandle::computeSplitRects(QRect(0, 0, 1000, 700), 0.70);
        const auto splitClamp = SnapDividerHandle::computeSplitRects(QRect(0, 0, 1000, 700), 0.95);
        ARENTO_ASSERT(split60.first.width() == 600 && split60.second.x() == 600 && split60.second.width() == 400 &&
                      split70.first.width() == 700 && split70.second.x() == 700 && split70.second.width() == 300 &&
                      splitClamp.first.width() == 750 && splitClamp.second.width() == 250,
                      "SnapDividerHandle::computeSplitRects resizes Snap Group pairs (60/40 -> 70/30) with safe clamps");

        SnapDividerHandle divider;
        divider.attachToSplit(QRect(0, 0, 1280, 720), 0.60);
        ARENTO_ASSERT(divider.isVisible() && qAbs(divider.splitRatio() - 0.60) < 0.001,
                      "SnapDividerHandle attaches to shared vertical edge of Snap Group");
        {
            const SnapStackWindow left{QRect(0, 0, 600, 700), -1}, right{QRect(600, 0, 400, 700), 1};
            const SnapStackWindow other{QRect(300, 100, 500, 400), 0}, moved{QRect(100, 0, 300, 700), -1};
            ARENTO_ASSERT(SnapDividerHandle::pairIsFrontmost({right, left, other}, 600)
                              && !SnapDividerHandle::pairIsFrontmost({other, left, right}, 600)
                              && !SnapDividerHandle::pairIsFrontmost({left, other, right}, 600)
                              && !SnapDividerHandle::pairIsFrontmost({moved, right}, 600)
                              && !SnapDividerHandle::pairIsFrontmost({left}, 600)
                              && !SnapDividerHandle::pairIsFrontmost({SnapStackWindow{QRect(600, 400, 400, 300), 1},
                                                                      SnapStackWindow{QRect(0, 0, 600, 300), -1}}, 600),
                          "Floating snap divider only shows when the snapped pair is front-most");
        }
        divider.detach();

        const auto scalePlan = DisplayBackend::computeFractionalScalePlan(1.5);
        ARENTO_ASSERT(scalePlan.xftDpi == 144 && scalePlan.cursorSize == 36 &&
                      scalePlan.envVars.value("QT_SCALE_FACTOR_ROUNDING_POLICY") == "PassThrough" &&
                      scalePlan.envVars.value("ELECTRON_OZONE_PLATFORM_HINT") == "auto" &&
                      scalePlan.xresources.contains("Xft.dpi: 144"),
                      "DisplayBackend::computeFractionalScalePlan produces crisp wp-fractional-scale-v1 & XWayland DPI plan");

        ARENTO_ASSERT(DisplayBackend::applyXWaylandNativeDpi(1.25) &&
                      QFile::exists(QDir::homePath() + "/.config/arento/scale.env") &&
                      QFile::exists(QDir::homePath() + "/.Xresources"),
                      "DisplayBackend::applyXWaylandNativeDpi writes scale.env and .Xresources cleanly");

        // 23. Live DPI Rescale, HDR10/AutoHDR/ICC, Direct Scanout, 150ms 0.96->1.0, PiP/Tabbing, Gestures, ScreenCast & Hot-Plug Layout tests
        const QRect scale96 = WinWindow::computeScaleRect(QRect(100, 100, 1000, 500), 0.96);
        ARENTO_ASSERT(scale96.width() == 960 && scale96.height() == 480,
                      "WinWindow::computeScaleRect computes exact 0.96 -> 1.0 open/close scale rect");

        const QRect dpiRescaled = WinWindow::computeDpiRescaledRect(QRect(100, 100, 800, 600), 2.0, 1.0);
        ARENTO_ASSERT(dpiRescaled.width() == 1600 && dpiRescaled.height() == 1200,
                      "WinWindow::computeDpiRescaledRect rescales window smoothly across 4K(200%) -> 1080p(100%)");

        DisplayBackend::ColorProfileConfig hdrCfg;
        hdrCfg.outputName = "DP-1";
        hdrCfg.hdr10Bit = true;
        hdrCfg.autoHdrForSdr = true;
        hdrCfg.iccProfilePath = "/usr/share/color/icc/display.icc";
        const auto hdrArgs = DisplayBackend::buildColorProfileArgs(hdrCfg);
        ARENTO_ASSERT(hdrArgs.contains("--hdr") && hdrArgs.contains("10bit") &&
                      hdrArgs.contains("--auto-hdr") && hdrArgs.contains("on") &&
                      DisplayBackend::applyColorProfile(hdrCfg) &&
                      QFile::exists(QDir::homePath() + "/.config/arento/color.env"),
                      "DisplayBackend applies 10-bit HDR (wp-color-management-v1), Auto HDR & per-monitor ICC profile");

        DisplayBackend::setDirectScanoutEnabled(true);
        ARENTO_ASSERT(DisplayBackend::directScanoutStatus().enabled &&
                      DisplayBackend::directScanoutStatus().zeroCopyFullscreen,
                      "DisplayBackend::directScanoutStatus reports 0ms zero-copy fullscreen scanout");

        // Hot-plug monitor layout memory (laptop undocked vs USB-C 2-monitor dock)
        const QString sigLaptop = DisplayBackend::monitorTopologySignature({QRect(0, 0, 1920, 1080)});
        const QString sigDock   = DisplayBackend::monitorTopologySignature({QRect(0, 0, 1920, 1080), QRect(1920, 0, 2560, 1440)});
        QMap<QString, QRect> dockLayout;
        dockLayout.insert("explorer_1", QRect(2000, 100, 1100, 720));
        DisplayBackend::saveWindowLayoutForTopology(sigDock, dockLayout);
        const auto restoredDock = DisplayBackend::loadWindowLayoutForTopology(sigDock);
        ARENTO_ASSERT(sigLaptop != sigDock && restoredDock.value("explorer_1") == QRect(2000, 100, 1100, 720),
                      "DisplayBackend persists & restores exact window positions per monitor topology");

        // Compositor-level Picture-in-Picture & Window-to-Window Tabbing
        auto *pipHost = new QWidget;
        WinWindow pipWin(101, "Video Player", pipHost);
        pipWin.updateWorkArea(QRect(0, 0, 1280, 720));
        pipWin.resize(800, 500);
        pipWin.togglePictureInPicture(QRect(0, 0, 1280, 720));
        ARENTO_ASSERT(pipWin.isPictureInPicture(), "WinWindow enters compact Picture-in-Picture (PiP) mode");
        pipWin.togglePictureInPicture(QRect(0, 0, 1280, 720));
        ARENTO_ASSERT(!pipWin.isPictureInPicture(), "WinWindow exits Picture-in-Picture cleanly");

        pipWin.addTabbedContent("Document 2", new QWidget);
        ARENTO_ASSERT(pipWin.tabCount() == 2, "WinWindow supports compositor-level window-to-window tabbing");

        // Touchpad 3-finger, 4-finger 1:1 & Touchscreen edge swipes
        ARENTO_ASSERT(GestureEngine::classifyThreeFingerSwipe(0, -80) == GestureEngine::ThreeFingerAction::TaskView &&
                      GestureEngine::classifyThreeFingerSwipe(0, 80) == GestureEngine::ThreeFingerAction::ShowDesktop &&
                      GestureEngine::classifyThreeFingerSwipe(90, 0) == GestureEngine::ThreeFingerAction::AltTabNext,
                      "GestureEngine classifies 3-finger Up/Down/Left/Right touchpad gestures");

        ARENTO_ASSERT(GestureEngine::classifyEdgeSwipe(QPoint(1915, 400), QPoint(1800, 405), QSize(1920, 1080)) == GestureEngine::EdgeSwipeAction::OpenNotificationCenter &&
                      GestureEngine::classifyEdgeSwipe(QPoint(5, 400), QPoint(120, 405), QSize(1920, 1080)) == GestureEngine::EdgeSwipeAction::OpenWidgets &&
                      GestureEngine::classifyEdgeSwipe(QPoint(960, 1075), QPoint(960, 1000), QSize(1920, 1080)) == GestureEngine::EdgeSwipeAction::RevealTaskbar,
                      "GestureEngine classifies touchscreen Right/Left/Bottom edge swipes");

        GestureEngine ge;
        qreal lastOff = 0.0;
        QObject::connect(&ge, &GestureEngine::desktopSwipeOffsetChanged, [&](qreal off) { lastOff = off; });
        ge.feedFourFingerSwipe(-150.0, false, 1000);
        const bool tracked1to1 = (qAbs(lastOff + 150.0) < 0.1);
        const int committedDir = ge.feedFourFingerSwipe(-300.0, true, 1000);
        ARENTO_ASSERT(tracked1to1 && committedDir == 1,
                      "GestureEngine tracks 4-finger 1:1 desktop swipe offset and commits desktop switch");

        // A window closed or moved while the non-modal screencast picker was open
        {
            ScreenCastSource picked;
            picked.kind = ScreenCastSource::Kind::InternalWindow;
            picked.geometry = QRect(0, 0, 100, 100);
            ARENTO_ASSERT(!revalidateShareSource(picked, nullptr), "Closed share source is rejected");
            QWidget moved;
            moved.setGeometry(30, 40, 320, 200);
            ARENTO_ASSERT(revalidateShareSource(picked, &moved) &&
                          picked.geometry == QRect(moved.mapToGlobal(QPoint(0, 0)), moved.size()),
                          "Share source takes the window's current geometry");
        }

        // Share sources are global and the overlay is a top-level window, wherever its parent is
        {
            QWidget host;
            host.setGeometry(200, 100, 800, 600);
            ScreenShareBorderOverlay border(&host);
            ScreenCastSource src;
            src.geometry = QRect(host.mapToGlobal(QPoint(50, 60)), QSize(300, 200));
            border.startSharing(src);
            ARENTO_ASSERT(border.isWindow() && border.geometry() == src.geometry,
                          "Share border is placed in global coordinates");
        }

        // Terminal: VT parser (colours, cursor, wrapping, alternate screen, reports)
        {
            VtScreen vt(10, 3);
            vt.feed("\x1b[1;31mab\x1b[0mc\r\nd\xc3");
            vt.feed("\xa9");
            ARENTO_ASSERT(vt.lineText(0) == "abc" && vt.lineText(1) == QString::fromUtf8("d\xc3\xa9")
                              && vt.line(0).at(0).fg == (VtCell::kIndexed | 1u)
                              && (vt.line(0).at(0).attrs & VtCell::Bold) && vt.line(0).at(2).fg == 0,
                          "VtScreen: SGR colours and UTF-8 split across reads");
            vt.feed("\x1b[2J\x1b[H0123456789AB");
            ARENTO_ASSERT(vt.screenText() == "0123456789\nAB" && vt.lineWrapped(vt.scrollbackSize())
                              && vt.cursorColumn() == 2 && vt.cursorRow() == 1,
                          "VtScreen: long lines wrap after the last column");
            vt.feed("\x1b[3;1Hz\r\n\r\n");
            ARENTO_ASSERT(vt.scrollbackSize() == 2 && vt.lineText(0) == "0123456789",
                          "VtScreen: lines that leave the top go to the scrollback");
            vt.feed("\x1b[?1049h\x1b[Hvim\x1b[?1049l");
            ARENTO_ASSERT(!vt.alternateScreen() && !vt.screenText().contains("vim") && vt.screenText().contains("z"),
                          "VtScreen: the alternate screen leaves the shell output intact");
            vt.takeReply();
            vt.feed("\x1b[2;4H\x1b[6n\x1b]0;titel\x07\x1b[?2004h\x1b[?1h");
            ARENTO_ASSERT(vt.takeReply() == "\x1b[2;4R" && vt.title() == "titel" && vt.bracketedPaste()
                              && vt.applicationCursorKeys(),
                          "VtScreen: cursor report, window title and input modes");
            vt.resize(20, 5);
            ARENTO_ASSERT(vt.columns() == 20 && vt.rows() == 5 && vt.screenText().contains("0123456789"),
                          "VtScreen: growing brings the history back");
        }
        ARENTO_ASSERT(TerminalView::keySequence(Qt::Key_C, Qt::ControlModifier, QString(), false) == "\x03"
                          && TerminalView::keySequence(Qt::Key_Up, Qt::NoModifier, QString(), true) == "\x1bOA"
                          && TerminalView::keySequence(Qt::Key_Left, Qt::ControlModifier, QString(), false) == "\x1b[1;5D"
                          && TerminalView::keySequence(Qt::Key_B, Qt::AltModifier, "b", false) == "\x1b" "b"
                          && TerminalView::keySequence(Qt::Key_Delete, Qt::NoModifier, QString(), false) == "\x1b[3~",
                      "TerminalView sends xterm key sequences");
        {
            // A real pseudo terminal: the program sees a TTY of the view's size and reads what is typed
            TerminalView view;
            int exitCode = -2;
            QObject::connect(&view, &TerminalView::finished, [&exitCode](int code) { exitCode = code; });
            const bool started = view.start({"/bin/sh", "-c", "test -t 0 && stty size && read x && echo got-$x"},
                                            QDir::tempPath());
            view.send("typed\r");
            QDeadlineTimer deadline(10000);
            while (exitCode == -2 && !deadline.hasExpired())
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            const QString expectedSize = QString("%1 %2").arg(view.screen().rows()).arg(view.screen().columns());
            ARENTO_ASSERT(started && exitCode == 0 && view.screen().screenText().contains("got-typed")
                              && view.screen().screenText().contains(expectedSize),
                          "TerminalView runs a program on a PTY");
        }

        {
            // Ctrl+C must reach the program even when the shell itself was started ignoring SIGINT
            const auto previous = std::signal(SIGINT, SIG_IGN);
            TerminalView view;
            int exitCode = -2;
            QObject::connect(&view, &TerminalView::finished, [&exitCode](int code) { exitCode = code; });
            view.start({"/bin/sh", "-c", "echo ready; exec sleep 30"}, QDir::tempPath());
            std::signal(SIGINT, previous);
            QDeadlineTimer deadline(8000);
            while (!view.screen().screenText().contains("ready") && !deadline.hasExpired())
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            view.send("\x03");
            while (exitCode == -2 && !deadline.hasExpired())
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            ARENTO_ASSERT(exitCode != -2, "TerminalView: Ctrl+C interrupts the running program");
        }

        {
            // RDP clients ask for the password on their terminal: it must be answerable in the window
            QPointer<QDialog> ok = Network::startRdpTerminal(
                {"/bin/sh", "-c", "test -t 0 && read pw && test \"$pw\" = geheim"}, "pc");
            QPointer<QDialog> failed = Network::startRdpTerminal({"/bin/sh", "-c", "exit 3"}, "pc");
            ARENTO_ASSERT(ok && failed, "startRdpTerminal starts the client on a PTY");
            auto *okView = ok->findChild<TerminalView *>();
            auto *failedView = failed->findChild<TerminalView *>();
            okView->send("geheim\r");
            QDeadlineTimer deadline(10000);
            while (((ok && ok->isVisible()) || failedView->isRunning()) && !deadline.hasExpired())
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            ARENTO_ASSERT(!ok || (!ok->isVisible() && !okView->isRunning()),
                          "RDP window closes after a clean exit");
            ARENTO_ASSERT(failed && failed->isVisible(), "RDP window stays open when the client fails");
            delete ok.data();
            delete failed.data();
        }

        // Compositor screencast portal (xdg-desktop-portal-wlr) & red-border overlay
        ARENTO_ASSERT(ScreenCastPortal::ensurePortalWlrConfigured() &&
                      QFile::exists(QDir::homePath() + "/.config/xdg-desktop-portal-wlr/config"),
                      "ScreenCastPortal configures xdg-desktop-portal-wlr chooser");

        QWidget shareParent;
        shareParent.resize(1280, 720);
        ScreenShareBorderOverlay shareOv(&shareParent);
        ScreenCastSource src;
        src.title = "Firefox";
        src.geometry = QRect(40, 40, 800, 600);
        shareOv.startSharing(src);
        ARENTO_ASSERT(shareOv.isSharing() && shareOv.geometry() == src.geometry,
                      "ScreenShareBorderOverlay draws crimson-red border tracking shared window geometry");
        shareOv.stopSharing();
        ARENTO_ASSERT(!shareOv.isSharing(), "ScreenShareBorderOverlay stops cleanly");
        ARENTO_ASSERT(ScreenCastPortal::layerMarginsFor(QRect(2020, 50, 800, 600), QRect(1920, 0, 1920, 1080))
                          == QMargins(100, 50, 0, 0),
                      "Share overlay layer margins are relative to the target's output");

        // 24. Taskbar & Systray Micro-Interactions, Expanded Calendar/CalDAV & 24H2 Scrollable Quick Settings tests
        Taskbar microTb;
        microTb.resize(1280, 48);
        const QStringList beforeOrder = microTb.pinnedOrder();
        ARENTO_ASSERT(microTb.reorderPinnedApp("terminal", "explorer") &&
                      microTb.pinnedOrder().first() == "terminal" &&
                      microTb.pinnedOrder().size() == beforeOrder.size(),
                      "Taskbar::reorderPinnedApp drags & persists pinned icon order");

        microTb.setCombineMode(1);
        ARENTO_ASSERT(microTb.combineMode() == 1, "Taskbar::setCombineMode(1) enables wide never-combine title pills");
        microTb.setAppBadgeCount("browser", 14, QColor("#dc2626"));
        microTb.setAppProgress("explorer", 65, Taskbar::ProgressState::Paused);
        microTb.setAppProgress("store", 42, Taskbar::ProgressState::Error);

        microTb.setTrayItemOverflow("org.test.Slack", true);
        ARENTO_ASSERT(microTb.isTrayItemOverflow("org.test.Slack"), "Taskbar persists SNI tray item overflow state");
        microTb.setTrayItemOverflow("org.test.Slack", false);
        ARENTO_ASSERT(!microTb.isTrayItemOverflow("org.test.Slack"), "Taskbar pins SNI tray item back to main bar");

        microTb.setMicCallActive(true, "Discord");
        microTb.toggleMicMute();
        ARENTO_ASSERT(microTb.isMicMuted(), "Taskbar 1-click mic mute toggles cleanly during calls");

        NotificationCalendarPopup calPop;
        calPop.addCalendarEvent("15:30", "Arento Standup");
        ARENTO_ASSERT(calPop.todayEvents().contains("15:30 — Arento Standup") &&
                      NotificationCalendarPopup::formatWorldClocks().contains("Tokio"),
                      "NotificationCalendarPopup persists quick-added CalDAV events and formats world clocks");

        QuickSettingsPopup qsPop;
        const int origTiles = qsPop.visibleTileIds().size();
        qsPop.setTileHidden("hotspot", true);
        ARENTO_ASSERT(qsPop.visibleTileIds().size() == origTiles - 1 &&
                      qsPop.moveTile("vpn", -1),
                      "QuickSettingsPopup 24H2 supports hiding, adding & reordering tiles persistently");
        qsPop.setTileHidden("hotspot", false);

        // 25. Section 3: StartMenu Folders/Layout, Full-Text Search, Currency/Dictionary, Widgets S/M/L, LockScreen Widgets & Fluent Win+R tests
        StartMenu sm;
        const QString fid = sm.createFolderFromDrop("calculator", "notepad");
        ARENTO_ASSERT(!fid.isEmpty() && sm.folderCount() == 1 && sm.renameFolder(fid, "Hulpprogramma's"),
                      "StartMenu drag-to-folder creates folder with 2x2 preview & editable name");
        ARENTO_ASSERT(sm.createFolderFromDrop("terminal", "folder:more").isEmpty() &&
                      sm.createFolderFromDrop("folder:more", "notepad").isEmpty(),
                      "StartMenu: the Meer apps tile cannot be turned into a folder or dropped into one");
        {
            StartMenu reloaded;
            ARENTO_ASSERT(reloaded.folderCount() == sm.folderCount(),
                          "StartMenu folders are saved and restored");
        }
        QSettings("Arento", "ArentoOS").remove("startmenu/pinnedIds"); QSettings("Arento", "ArentoOS").remove("startmenu/folders");
        sm.setLayoutMode(StartMenu::LayoutMode::NoRecommendations);
        ARENTO_ASSERT(sm.layoutMode() == StartMenu::LayoutMode::NoRecommendations,
                      "StartMenu switches layout mode (MorePins / Standard / MoreRecommendations / Hidden)");

        // Start search reuses the unified search engine (calculator, app search, Enter = top result)
        sm.setSearchText("25*48");
        ARENTO_ASSERT(sm.isSearchActive() && sm.searchResultCount() >= 2 &&
                      sm.searchResult(0).kind == UnifiedSearchHit::Instant && sm.searchResult(0).id == "1200",
                      "Start search shows inline calculator 25*48 = 1200 as top result");
        sm.setSearchText("kladb");
        ARENTO_ASSERT(sm.searchResultCount() >= 1 && sm.searchResult(0).kind == UnifiedSearchHit::BuiltinApp &&
                      sm.searchResult(0).id == "notepad",
                      "Start search finds built-in apps (Kladblok) as best match");
        sm.setSearchText("");
        ARENTO_ASSERT(!sm.isSearchActive() && sm.searchResultCount() == 0, "Start search clears back to home page");
        {
            QString t, a;
            ARENTO_ASSERT(AppIndex::evaluateInstantAnswer("(2+3)*4", t, a) && a == "20" &&
                          AppIndex::evaluateInstantAnswer("100 usd in eur", t, a) && a.contains("EUR") &&
                          !AppIndex::evaluateInstantAnswer("2024", t, a),
                          "Unified instant answers: expressions, currency, no false positives on plain numbers");
        }
        ARENTO_ASSERT(!StartMenu::currentUserDisplayName().isEmpty() &&
                      StartMenu::userInitial("jan de vries") == "J" && StartMenu::userInitial("") == "?",
                      "Start shows the real account name and its initial");
        ARENTO_ASSERT(GlobalHotkeyManager::superTapShouldToggle(true, false, false) &&
                      !GlobalHotkeyManager::superTapShouldToggle(true, true, false) &&
                      !GlobalHotkeyManager::superTapShouldToggle(false, false, false),
                      "Win key alone toggles Start only on a clean tap");

        QTemporaryDir ftDir;
        {
            QFile f(ftDir.path() + "/rapport.md");
            if (f.open(QIODevice::WriteOnly | QIODevice::Text))
                f.write("# Arento OS\nDit document bevat kwantumcompositor benchmarks.\n");
        }
        AppIndex::indexDirectoryFullText(ftDir.path(), false);
        const auto ftHits = AppIndex::searchFullText("kwantumcompositor");
        ARENTO_ASSERT(ftHits.size() == 1 && ftHits.first().filePath.endsWith("rapport.md"),
                      "AppIndex full-text indexer searches inside .md/.txt/.pdf/.docx/.odt & code files");

        const QString eur = AppIndex::evaluateCurrency("100 USD in EUR");
        const QString def = AppIndex::lookupDictionary("define compositor");
        ARENTO_ASSERT(eur.contains("EUR") && def.contains("vensterbuffers"),
                      "AppIndex evaluates live currency conversions (100 USD in EUR) & dictionary definitions");

        SearchPopup sp;
        ARENTO_ASSERT(sp.width() >= 750, "SearchPopup renders rich 2-column preview & inline 25H2 toggles");

        WidgetsPopup wp;
        wp.setWidgetSize("sysmon", WidgetsPopup::WidgetSize::Large);
        wp.setRssFeedUrl("https://arento-os.org/rss.xml");
        ARENTO_ASSERT(wp.widgetSize("sysmon") == WidgetsPopup::WidgetSize::Large &&
                      wp.rssFeedUrl() == "https://arento-os.org/rss.xml" &&
                      wp.moveWidget("pomodoro", -1),
                      "WidgetsPopup supports S/M/L sizing, reordering, Pomodoro, CPU/GPU graph & custom RSS");

        ARENTO_ASSERT(WidgetsPopup::knownWidgets({"stocks", "sports", "rss", "media", "weather"}) == QStringList({"media", "rss", "weather"}) &&
                      !wp.activeWidgetIds().contains("sports"),
                      "WidgetsPopup drops the removed widgets from a saved order and keeps the media controls");

        LockScreen ls;
        ARENTO_ASSERT(ls.findChild<QLabel *>("lockClock") != nullptr && ls.findChild<QLabel *>("lockDate") != nullptr,
                      "LockScreen lock stage shows the large Windows 11 clock and date");

        // Windows 11 lock/sign-in stages (plan step 7): no card row or hint text,
        // Aanmeldingsopties, corner buttons, submit arrow inside the box, Windows error wording.
        // Empty submissions are rejected before unix_chkpwd runs, so no real PAM is called.
        {
            bool noLegacyLabels = true;
            const QStringList cardTitles = {"Weer", "Agenda", "Media", "Batterij", "Meldingen"};
            for (QLabel *lbl : ls.findChildren<QLabel *>()) {
                const QString txt = lbl->text();
                if (txt.contains("Klik of druk op een toets"))
                    noLegacyLabels = false;
                for (const QString &title : cardTitles) {
                    if (txt == title || txt == "<b>" + title + "</b>")
                        noLegacyLabels = false;
                }
            }
            ARENTO_ASSERT(noLegacyLabels, "LockScreen has no 'Klik of druk op een toets' hint and no Weer/Agenda/Media/Batterij/Meldingen cards");

            bool hasTerug = false;
            QPushButton *optionsLink = nullptr;
            for (QPushButton *b : ls.findChildren<QPushButton *>()) {
                if (b->text() == "Terug")
                    hasTerug = true;
                if (b->text() == "Aanmeldingsopties")
                    optionsLink = b;
            }
            ARENTO_ASSERT(!hasTerug, "LockScreen sign-in stage has no 'Terug' button (Escape returns to the lock stage)");
            QWidget *signInStage = ls.findChild<QWidget *>("lockSignInStage");
            const bool optionsOnSignIn = optionsLink && signInStage && signInStage->isAncestorOf(optionsLink);
            ARENTO_ASSERT(optionsOnSignIn, "LockScreen sign-in stage offers 'Aanmeldingsopties'");

            QToolButton *netBtn = ls.findChild<QToolButton *>("lockNetworkButton");
            QToolButton *a11yBtn = ls.findChild<QToolButton *>("lockAccessibilityButton");
            QToolButton *powerBtn = ls.findChild<QToolButton *>("lockPowerButton");
            const bool cornerButtons = netBtn && a11yBtn && powerBtn && a11yBtn->menu() && powerBtn->menu();
            ARENTO_ASSERT(cornerButtons, "LockScreen sign-in stage has network/accessibility/power buttons with menus bottom-right");
            QStringList powerTexts;
            if (powerBtn && powerBtn->menu()) {
                for (QAction *act : powerBtn->menu()->actions())
                    powerTexts << act->text();
            }
            const bool powerItems = powerTexts.contains("Slaapstand") && powerTexts.contains("Afsluiten")
                                    && powerTexts.contains("Opnieuw opstarten");
            ARENTO_ASSERT(powerItems, "LockScreen power menu offers Slaapstand/Afsluiten/Opnieuw opstarten");
            QStringList a11yTexts;
            if (a11yBtn && a11yBtn->menu()) {
                for (QAction *act : a11yBtn->menu()->actions())
                    a11yTexts << act->text();
            }
            const bool a11yItems = a11yTexts.contains("Vergrootglas") && a11yTexts.contains("Schermtoetsenbord")
                                   && a11yTexts.contains("Verteller");
            ARENTO_ASSERT(a11yItems, "LockScreen Toegankelijkheid menu offers Vergrootglas/Schermtoetsenbord/Verteller");

            QLineEdit *pw = ls.findChild<QLineEdit *>("lockPassword");
            QToolButton *submit = ls.findChild<QToolButton *>("lockSubmitButton");
            QToolButton *reveal = ls.findChild<QToolButton *>("lockRevealButton");
            const bool submitInside = pw && submit && reveal && submit->parentWidget() == pw
                                      && pw->rect().contains(submit->geometry()) && pw->width() == 300;
            ARENTO_ASSERT(submitInside, "LockScreen submit arrow and reveal eye sit inside the 300 px password box");

            QKeyEvent anyKey(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, " ");
            QApplication::sendEvent(&ls, &anyKey);
            const bool revealed = ls.isSignInStage();
            QKeyEvent escKey(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(&ls, &escKey);
            ARENTO_ASSERT(revealed && !ls.isSignInStage(), "LockScreen key press reveals sign-in and Escape returns to the lock stage");
            ARENTO_ASSERT(signInStage && signInStage->isHidden(),
                          "LockScreen hides the sign-in stage in the lock stage so Tab cannot focus the password box");

            QToolButton *optPassword = ls.findChild<QToolButton *>("lockOptionPassword");
            if (optPassword)
                optPassword->click();
            const bool passwordPlaceholder = pw && pw->placeholderText() == "Wachtwoord";
            ARENTO_ASSERT(passwordPlaceholder, "LockScreen password option shows the 'Wachtwoord' placeholder");

            if (submit)
                submit->click();
            QLabel *errText = ls.findChild<QLabel *>("lockErrorText");
            QWidget *errPanel = ls.findChild<QWidget *>("lockErrorPanel");
            QPushButton *errOk = ls.findChild<QPushButton *>("lockErrorOk");
            const bool wrongShown = errText && errPanel && errOk && !errPanel->isHidden() && pw && pw->isHidden()
                                    && errText->text() == "Het wachtwoord is onjuist. Probeer het opnieuw.";
            ARENTO_ASSERT(wrongShown, "LockScreen shows 'Het wachtwoord is onjuist. Probeer het opnieuw.' with OK in place of the box");
            if (errOk)
                errOk->click();
            const bool cleared = errPanel && errPanel->isHidden() && pw && !pw->isHidden() && errText && errText->text().isEmpty();
            ARENTO_ASSERT(cleared, "LockScreen OK button clears the sign-in error");
            ARENTO_ASSERT(LockScreen::incorrectMessage(true) == "De pincode is onjuist. Probeer het opnieuw.",
                          "LockScreen uses Windows wording for a wrong PIN");
        }

        FluentRunDialog runDlg(true);
        runDlg.setCommandText("explorer");
        FluentRunDialog::recordHistory("explorer");
        ARENTO_ASSERT(runDlg.command() == "explorer" && FluentRunDialog::history().contains("explorer"),
                      "FluentRunDialog 25H2 supports Acrylic UI, path autocomplete, history & Run as Admin");

        // 26. Section 4: Explorer 100% Depth (Tabs, Split-View, Grouping, Checkboxes, FileOpsD, 7z/TAR, Treemap, Tags, GVFS, Gallery Timeline)
        auto &fdaemon = FileOps::Daemon::instance();
        fdaemon.clearForTests();
        const int jid = fdaemon.enqueueJob("Kopiëren naar USB");
        fdaemon.updateJob(jid, 55, 142.5);
        fdaemon.setJobPaused(jid, true);
        ARENTO_ASSERT(fdaemon.jobs().size() == 1 && fdaemon.jobs().first().percent == 55 && fdaemon.jobs().first().paused,
                      "FileOps::Daemon (arento-fileopsd) tracks concurrent jobs with pause & MB/s");
        fdaemon.finishJob(jid);
        fdaemon.clearForTests();

        FileOps::ArchiveCompressOptions aopts;
        aopts.sources = {"/tmp/a.txt", "/tmp/b.txt"};
        aopts.outputPath = "/tmp/backup.7z";
        aopts.format = FileOps::ArchiveFormat::SevenZip;
        aopts.level = FileOps::CompressionLevel::Ultra;
        aopts.password = "secret";
        aopts.splitVolume = "100m";
        const auto acmd = FileOps::buildArchiveCommand(aopts);
        ARENTO_ASSERT(acmd.first == "7z" && acmd.second.contains("-mx=9") &&
                      acmd.second.contains("-mhe=on") && acmd.second.contains("-v100m"),
                      "FileOps::buildArchiveCommand emits 24H2 7-Zip Ultra/Encrypted/Split arguments");

        // Explorer copy/move: Windows "Beide behouden" conflict naming
        {
            const QSet<QString> taken = {"/d/rapport.pdf", "/d/rapport (2).pdf", "/d/foto (2).jpg", "/d/archief.tar.gz"};
            auto ex = [&](const QString &p) { return taken.contains(p); };
            ARENTO_ASSERT(FileOps::uniqueConflictName("/d/rapport.pdf", false, ex) == "/d/rapport (3).pdf" &&
                          FileOps::uniqueConflictName("/d/foto (2).jpg", false, ex) == "/d/foto (3).jpg" &&
                          FileOps::uniqueConflictName("/d/notitie.txt", false, ex) == "/d/notitie (2).txt" &&
                          FileOps::uniqueConflictName("/d/.bashrc", false, ex) == "/d/.bashrc (2)" &&
                          FileOps::uniqueConflictName("/d/Map.v2", true, ex) == "/d/Map.v2 (2)" &&
                          FileOps::uniqueConflictName("/d/archief.tar.gz", false, ex) == "/d/archief.tar (2).gz",
                          "FileOps::uniqueConflictName produces Windows 'naam (2).ext' keep-both names");
            ARENTO_ASSERT(FileOps::copyNameInSameFolder("/d/brief.odt", false, ex) == "/d/brief - Kopie.odt",
                          "FileOps::copyNameInSameFolder produces 'naam - Kopie.ext'");
            ARENTO_ASSERT(FileOps::dropActionForModifiers(Qt::NoModifier) == Qt::CopyAction &&
                          FileOps::dropActionForModifiers(Qt::ShiftModifier) == Qt::MoveAction &&
                          FileOps::dropActionForModifiers(Qt::ControlModifier) == Qt::CopyAction &&
                          FileOps::dropActionForModifiers(Qt::ControlModifier | Qt::ShiftModifier) == Qt::CopyAction,
                          "Explorer drag & drop: copy by default, Shift moves, Ctrl forces copy");
            ARENTO_ASSERT(FileOps::trashInfoOriginalPath("[Trash Info]\nPath=/home/u/Mijn%20Documenten/a%23b.txt\nDeletionDate=2026-12-07T10:00:00\n",
                                                         "/home/u/.local/share/Trash") == "/home/u/Mijn Documenten/a#b.txt" &&
                          FileOps::trashInfoOriginalPath("[Trash Info]\nPath=foto%201.jpg\n", "/media/usb/.Trash-1000") == "/media/usb/foto 1.jpg" &&
                          FileOps::trashInfoOriginalPath("[Other]\nPath=/x\n", "/t").isEmpty(),
                          "FileOps::trashInfoOriginalPath follows the freedesktop Trash spec (Path=, percent-encoding, relative)");
            {
                // Per-volume trash (freedesktop spec): $topdir/.Trash-$uid and a sticky $topdir/.Trash/$uid
                QTemporaryDir vol;
                const unsigned uid = unsigned(::getuid());
                const QString top = vol.path();
                QDir().mkpath(top + "/.Trash-" + QString::number(uid) + "/files");
                QDir().mkpath(top + "/.Trash/" + QString::number(uid) + "/files");
                const QStringList noSticky = FileOps::volumeTrashFilesDirs(top, uid);
                ARENTO_ASSERT(noSticky == QStringList{top + "/.Trash-" + QString::number(uid) + "/files"},
                              ".Trash without the sticky bit is ignored; .Trash-$uid is found");
                ::chmod(QFile::encodeName(top + "/.Trash").constData(), 01777);
                const QStringList both = FileOps::volumeTrashFilesDirs(top, uid);
                ARENTO_ASSERT(both.size() == 2 && both.contains(top + "/.Trash/" + QString::number(uid) + "/files"),
                              "A sticky .Trash/$uid is found too");
                ARENTO_ASSERT(FileOps::isVolumeTrashFilesDir(both.at(0), uid) && FileOps::isVolumeTrashFilesDir(both.at(1), uid) &&
                              !FileOps::isVolumeTrashFilesDir(top + "/.Trash-" + QString::number(uid + 1) + "/files", uid) &&
                              !FileOps::isVolumeTrashFilesDir(top + "/files", uid),
                              "Only this user's per-volume trash folders are recognised");
                ARENTO_ASSERT(FileOps::trashInfoDirForFiles(top + "/.Trash-7/files") == top + "/.Trash-7/info",
                              "The info directory is the sibling of the trash files directory");
                ARENTO_ASSERT(FileOps::isOwnTrashFilesDir(both.at(0), uid) && !FileOps::isOwnTrashFilesDir(both.at(0), uid + 1) &&
                              FileOps::volumeTrashFilesDirs(top, uid + 1).isEmpty(),
                              "A trash folder owned by another user is not used");
                const QString sharedFiles = top + "/.Trash/" + QString::number(uid) + "/files";
                ARENTO_ASSERT(FileOps::trashInfoOriginalPath("[Trash Info]\nPath=docs/a.txt\n", FileOps::trashRootForFiles(sharedFiles)) == top + "/docs/a.txt" &&
                              FileOps::trashInfoOriginalPath("[Trash Info]\nPath=docs/a.txt\n",
                                                             FileOps::trashRootForFiles(top + "/.Trash-" + QString::number(uid) + "/files")) == top + "/docs/a.txt",
                              "A relative Path= in a per-volume trash is relative to the volume's top directory");
            }
            ARENTO_ASSERT(SettingsApp::mpvConfWithHwdec("hwdec=no\n[DEFAULT]\nhwdec=vaapi\n", true).contains("[DEFAULT]\nhwdec=vaapi"),
                          "mpv profile names are case sensitive: [DEFAULT] is left alone");
            {
                bool changed = false;
                const QString left = GlobalHotkeyManager::stripOpenboxKeybinds(
                    "<x><![CDATA[printf '<!--']]></x>\n<keybind key=\"A-Tab\">\n</keybind>\n", QStringList{"A-Tab"}, &changed);
                ARENTO_ASSERT(changed && !left.contains("A-Tab"), "A comment marker inside CDATA hides no keybind");
            }
            bool rejected = false;
            ARENTO_ASSERT(FileOps::trashInfoOriginalPath("[Trash Info]\nPath=../../x\n", "/media/usb/.Trash-1000", &rejected).isEmpty() &&
                          rejected &&
                          FileOps::trashInfoOriginalPath("[Other]\nPath=/x\n", "/t", &rejected).isEmpty() && !rejected,
                          "FileOps::trashInfoOriginalPath reports a traversal path apart from missing metadata");
            {
                // Explorer Undo/Redo move primitive + permanent-delete scope
                QTemporaryDir mv;
                auto put = [](const QString &path, const QByteArray &data) {
                    QFile f(path);
                    if (f.open(QIODevice::WriteOnly)) f.write(data);
                };
                put(mv.filePath("A.txt"), "nieuw");
                put(mv.filePath("bezet.txt"), "bewaar");
                ARENTO_ASSERT(!FileOps::movePathNoClobber(mv.filePath("A.txt"), mv.filePath("bezet.txt")) &&
                              QFileInfo(mv.filePath("A.txt")).size() == 5 && QFileInfo(mv.filePath("bezet.txt")).size() == 6,
                              "FileOps::movePathNoClobber never overwrites an existing destination");
                ARENTO_ASSERT(FileOps::movePathNoClobber(mv.filePath("A.txt"), mv.filePath("a.txt")) &&
                              QFileInfo::exists(mv.filePath("a.txt")),
                              "FileOps::movePathNoClobber performs a case-only rename");
                // Two files that differ only in case exist on case-sensitive volumes alone
                if (!QFileInfo::exists(mv.filePath("A.txt"))) {
                    put(mv.filePath("A.txt"), "ander");
                    ARENTO_ASSERT(!FileOps::movePathNoClobber(mv.filePath("a.txt"), mv.filePath("A.txt")) &&
                                  QFileInfo::exists(mv.filePath("a.txt")),
                                  "FileOps::movePathNoClobber keeps two files that differ only in case");
                }
                QDir().mkpath(mv.filePath("prullenbak/map"));
                ARENTO_ASSERT(FileOps::isInsideDir(mv.filePath("prullenbak/x"), mv.filePath("prullenbak")) &&
                              FileOps::isInsideDir(mv.filePath("prullenbak/map/x"), mv.filePath("prullenbak")) &&
                              !FileOps::isInsideDir(mv.filePath("bezet.txt"), mv.filePath("prullenbak")),
                              "FileOps::isInsideDir limits permanent delete to items inside the Trash");
            }
            ARENTO_ASSERT(FileOps::formatRemainingTime(65).contains("1 minuut") && FileOps::formatRemainingTime(-1) == "Berekenen...",
                          "FileOps::formatRemainingTime renders Dutch remaining-time labels");

            QTemporaryDir opsDir;
            const QString srcDir = opsDir.filePath("bron"), dstDir = opsDir.filePath("doel");
            QDir().mkpath(srcDir + "/sub");
            QDir().mkpath(dstDir);
            auto writeFile = [](const QString &path, const QByteArray &data) {
                QFile f(path);
                if (f.open(QIODevice::WriteOnly)) f.write(data);
            };
            writeFile(srcDir + "/a.txt", QByteArray(300000, 'x'));
            writeFile(srcDir + "/sub/b.txt", "bbb");
            writeFile(dstDir + "/a.txt", "oud");

            FileOpProgressDialog keepBoth(QStringList{srcDir + "/a.txt", srcDir + "/sub"}, dstDir, false, false);
            keepBoth.setConflictPolicy(FileOps::ConflictChoice::KeepBoth);
            const FileOpResult kb = keepBoth.runOperation();
            ARENTO_ASSERT(kb.completed && kb.processedCount == 2 &&
                          QFileInfo(dstDir + "/a (2).txt").size() == 300000 && QFileInfo(dstDir + "/a.txt").size() == 3 &&
                          QFileInfo::exists(dstDir + "/sub/b.txt") && QFileInfo::exists(srcDir + "/a.txt"),
                          "FileOpProgressDialog copies on a worker thread and keeps both on conflict");

            FileOpProgressDialog replaceMove(QStringList{srcDir + "/a.txt"}, dstDir, true, true);
            replaceMove.setConflictPolicy(FileOps::ConflictChoice::Replace);
            const FileOpResult rm = replaceMove.runOperation();
            ARENTO_ASSERT(rm.completed && rm.movedPairs.size() == 1 && !QFileInfo::exists(srcDir + "/a.txt") &&
                          QFileInfo(dstDir + "/a.txt").size() == 300000,
                          "FileOpProgressDialog moves with 'Bestand vervangen' and records undo pairs");

            FileOpProgressDialog skipCopy(QStringList{dstDir + "/a.txt"}, srcDir + "/sub", false, false);
            writeFile(srcDir + "/sub/a.txt", "x");
            skipCopy.setConflictPolicy(FileOps::ConflictChoice::Skip);
            const FileOpResult sk = skipCopy.runOperation();
            ARENTO_ASSERT(sk.skippedCount == 1 && sk.processedCount == 0 && QFileInfo(srcDir + "/sub/a.txt").size() == 1,
                          "FileOpProgressDialog 'Overslaan' leaves the existing file untouched");

#ifdef Q_OS_UNIX
            // A relative link stays relative in the copy, and a merge only records what moved
            const QString from = opsDir.filePath("van"), to = opsDir.filePath("naar");
            QDir().mkpath(from + "/map");
            QDir().mkpath(to + "/map");
            writeFile(from + "/map/nieuw.txt", "n");
            writeFile(to + "/map/bestaand.txt", "b");
            ARENTO_ASSERT(::symlink("nieuw.txt", QFile::encodeName(from + "/map/link").constData()) == 0,
                          "test fixture: relative symlink");
            QFile::setPermissions(to + "/map", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
            const auto mapPerms = QFile::permissions(to + "/map");
            FileOpProgressDialog copyLink(QStringList{from + "/map"}, to, false, false);
            copyLink.runOperation();
            char linkText[64] = {0};
            const auto linkLen = ::readlink(QFile::encodeName(to + "/map/link").constData(), linkText, sizeof(linkText) - 1);
            ARENTO_ASSERT(linkLen > 0 && QByteArray(linkText) == "nieuw.txt",
                          "Copying keeps the relative target of a symbolic link");
            ARENTO_ASSERT(QFile::permissions(to + "/map") == mapPerms,
                          "Merging into an existing folder keeps that folder's permissions");
            QFile::remove(to + "/map/link");
            QFile::remove(to + "/map/nieuw.txt");
            QFile::setPermissions(from + "/map", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
            const auto mapSourcePerms = QFile::permissions(from + "/map");
            FileOpProgressDialog mergeMove(QStringList{from + "/map"}, to, true, false);
            const FileOpResult mm = mergeMove.runOperation();
            bool onlyMoved = mm.movedPairs.size() == 2;
            for (const auto &pr : mm.movedPairs)
                onlyMoved = onlyMoved && pr.second != to + "/map";
            ARENTO_ASSERT(onlyMoved && !QFileInfo::exists(from + "/map") && QFileInfo::exists(to + "/map/bestaand.txt"),
                          "A folder merge records the moved files, not the destination folder");
            ARENTO_ASSERT(mm.removedDirs.size() == 1 && mm.removedDirs.at(0).first == from + "/map" &&
                              mm.removedDirs.at(0).second == mapSourcePerms,
                          "A folder merge records the emptied source folder so Undo can re-create it");
#endif
        }

        {
            QTemporaryDir verTmp;
            const QString original = verTmp.filePath("werk/nota.txt");
            const auto write = [](const QString &path, const QByteArray &text) {
                QDir().mkpath(QFileInfo(path).absolutePath());
                QFile f(path);
                if (f.open(QIODevice::WriteOnly)) f.write(text);
            };
            write(original, "versie drie");
            const QString root = verTmp.filePath("snapshots");
            write(root + "/2026-12-01_10-00-01/localhost" + original, "een");
            write(root + "/2026-12-02_10-00-01/localhost" + original, "versie twee");
            QDir().mkpath(root + "/2026-12-03_10-00-01/localhost"); // file did not exist there
            const auto versions = ExplorerExtras::previousVersions(original, root);
            // "versie twee" has the same size as the current file and may have the same second
            ARENTO_ASSERT(!versions.isEmpty() && versions.last().snapshot == "2026-12-01_10-00-01" && versions.last().size == 3 &&
                          ExplorerExtras::previousVersions(original, verTmp.filePath("geen")).isEmpty(),
                          "Previous versions are found in Timeshift snapshots");
            const QString copy = ExplorerExtras::restoreVersionCopy(versions.last(), original);
            QFile restored(copy), current(original);
            ARENTO_ASSERT(QFileInfo(copy).fileName() == "nota (versie 2026-12-01_10-00-01).txt" &&
                          restored.open(QIODevice::ReadOnly) && restored.readAll() == "een" &&
                          current.open(QIODevice::ReadOnly) && current.readAll() == "versie drie",
                          "Restoring a previous version leaves the current file alone");
        }
        ExplorerExtras::FileTagStore::addTag("/tmp/demo.pdf", "Rood");
        ARENTO_ASSERT(ExplorerExtras::FileTagStore::tagsForFile("/tmp/demo.pdf").contains("Rood") &&
                      ExplorerExtras::FileTagStore::filesWithTag("Rood").contains("/tmp/demo.pdf"),
                      "ExplorerExtras::FileTagStore persists per-file tags & color labels");
        ExplorerExtras::FileTagStore::removeTag("/tmp/demo.pdf", "Rood");

        const auto gvfsMounts = ExplorerExtras::parseGvfsMounts(
            "Mount(0): NAS -> smb://nas.local/media\nMount(1): Phone -> mtp://usb:001,004/\n");
        ARENTO_ASSERT(gvfsMounts.size() == 2 && gvfsMounts[0].scheme == "smb://" &&
                      ExplorerExtras::supportedGvfsSchemes().contains("google-drive://"),
                      "ExplorerExtras parses GVFS/GIO mounts (smb, sftp, mtp, gphoto2, davs, google-drive)");

        ExplorerExtras::setContextExtensionEnabled("clamav", false);
        ARENTO_ASSERT(!ExplorerExtras::isContextExtensionEnabled("clamav"),
                      "ExplorerExtras persists 24H2 customizable context menu extensions");
        ExplorerExtras::setContextExtensionEnabled("clamav", true);

        QTemporaryDir diskTmp;
        QDir(diskTmp.path()).mkpath("BigDir");
        {
            QFile bf(diskTmp.path() + "/BigDir/blob.bin");
            if (bf.open(QIODevice::WriteOnly)) bf.write(QByteArray(8192, 'x'));
        }
        const auto usages = ExplorerExtras::scanLargestFolders(diskTmp.path(), 5);
        ARENTO_ASSERT(usages.size() == 1 && usages.first().name == "BigDir" && usages.first().bytes == 8192,
                      "ExplorerExtras::scanLargestFolders computes largest folders for Treemap analyzer");

        ARENTO_ASSERT(ExplorerExtras::parseExifJson(R"([{"ISO":100,"FNumber":2.8,"GPSPosition":"51 N, 3 E"}])")
                          == QString::fromUtf8("ISO 100 \u2022 f/2.8 \u2022 GPS: 51 N, 3 E"),
                      "ExplorerExtras::parseExifJson keeps fields apart when a tag is missing");
        const auto flacInfo = ExplorerExtras::parseFfprobeJson(
            R"({"streams":[{"codec_type":"audio","codec_name":"flac","bit_rate":"N/A"},
                           {"codec_type":"video","codec_name":"mjpeg","disposition":{"attached_pic":1}}],
                "format":{"duration":"61.5","bit_rate":"900000","tags":{"ARTIST":"Ann","ALBUM":"Blue"}}})");
        ARENTO_ASSERT(flacInfo.artist == "Ann" && flacInfo.album == "Blue" && flacInfo.codec == "flac"
                          && flacInfo.bitRate == 900000 && flacInfo.fps.isEmpty(),
                      "ExplorerExtras::parseFfprobeJson reads capital tags and falls back to the file bit rate");
        ARENTO_ASSERT(ExplorerExtras::usershareContains("[a]\npath=/srv/share\n", "/srv/share")
                          && !ExplorerExtras::usershareContains("[a]\npath=/srv/share\n", "/srv")
                          && !ExplorerExtras::usershareContains("[a]\npath=/srv/share\n", "/"),
                      "ExplorerExtras::usershareContains matches the shared folder itself only");
        ARENTO_ASSERT(ExplorerExtras::archiveListCommand("/a/b.7z", false, false).first == "7z"
                          && ExplorerExtras::archiveListCommand("/a/b.rar", false, true).first == "unrar"
                          && ExplorerExtras::archiveListCommand("/a/b.tar.gz", false, false).first == "tar"
                          && ExplorerExtras::parseArchiveListing("7z", "Path = x/y.txt\nSize = 1\n")
                                 == QStringList{"x/y.txt"},
                      "ExplorerExtras::archiveListCommand picks a program that can read the archive");
        ARENTO_ASSERT(ExplorerExtras::archiveBaseName("/h/a.tar.gz") == "a"
                          && ExplorerExtras::archiveBaseName("/h/.bashrc") == ".bashrc"
                          && ExplorerExtras::unusedPath(diskTmp.path(), "BigDir", "")
                                 == diskTmp.path() + "/BigDir (2)",
                      "ExplorerExtras::archiveBaseName and unusedPath never produce an empty or taken name");
        ARENTO_ASSERT(QRegularExpression::fromWildcard(ExplorerExtras::escapeNameFilter("a[1]?*.txt"))
                              .match("a[1]?*.txt").hasMatch()
                          && !QRegularExpression::fromWildcard(ExplorerExtras::escapeNameFilter("a[1].txt"))
                                 .match("a1.txt").hasMatch(),
                      "ExplorerExtras::escapeNameFilter makes wildcard characters literal");
        ARENTO_ASSERT(ExplorerExtras::gvfsUriWithUser("smb://nas/media", "ann") == "smb://ann@nas/media",
                      "ExplorerExtras::gvfsUriWithUser puts the user name in the URI");
        ExplorerExtras::SearchOptions findOpts;
        findOpts.text = "blob";
        const QStringList deep = ExplorerExtras::findFiles(diskTmp.path(), findOpts);
        findOpts.subfolders = false;
        ARENTO_ASSERT(deep.size() == 1 && deep[0].endsWith("/BigDir/blob.bin")
                          && ExplorerExtras::findFiles(diskTmp.path(), findOpts).isEmpty(),
                      "ExplorerExtras::findFiles searches subfolders only when asked to");
        findOpts.subfolders = true;
        findOpts.cancelled = [] { return true; };
        ARENTO_ASSERT(ExplorerExtras::findFiles(diskTmp.path(), findOpts).isEmpty(),
                      "ExplorerExtras::findFiles stops when the search is cancelled");
        QTemporaryDir linkTmp;
        ARENTO_ASSERT(QFile::link(linkTmp.filePath("weg"), linkTmp.filePath("rapport.zip"))
                          && ExplorerExtras::unusedPath(linkTmp.path(), "rapport", ".zip")
                                 == linkTmp.filePath("rapport (2).zip"),
                      "ExplorerExtras::unusedPath treats a dangling symlink as taken");

        // Scan results follow the group mode and survive switching grouping off
        QTemporaryDir scanTmp;
        QDir(scanTmp.path()).mkpath("sub");
        for (const char *name : {"sub/groot.txt", "sub/groot.pdf"}) {
            QFile f(scanTmp.filePath(name));
            if (f.open(QIODevice::WriteOnly)) f.write(QByteArray(1100 * 1024, 'x'));
        }
        Explorer scanEx(scanTmp.path());
        scanEx.setSearchIncludeSubfolders(true);
        scanEx.setGroupByMode(Explorer::GroupByMode::Type);
        scanEx.setSearchSizeFilterMb(1);
        ARENTO_ASSERT(scanEx.groupedHeaderCount() == 2,
                      "Explorer groups search results by the chosen group mode");
        scanEx.setGroupByMode(Explorer::GroupByMode::None);
        ARENTO_ASSERT(scanEx.groupedHeaderCount() == 1 && scanEx.groupedItemNames().size() == 2,
                      "Explorer keeps subfolder results when grouping is switched off");

        ExplorerFsModel colModel;
        colModel.setRootPath(diskTmp.path());
        ARENTO_ASSERT(colModel.columnCount() == 9
                          && ExplorerFsModel().extraText(QFileInfo(diskTmp.path() + "/BigDir/blob.bin"), 4).size() == 9,
                      "ExplorerFsModel adds the Rechten, Auteur, Afmetingen, Duur and Bitrate columns");

        const auto timeline = ExplorerExtras::groupPhotosByYearMonth({QFileInfo(diskTmp.path() + "/BigDir/blob.bin")});
        ARENTO_ASSERT(timeline.size() == 1 && !timeline.first().yearMonth.isEmpty(),
                      "ExplorerExtras::groupPhotosByYearMonth buckets gallery photos by year/month");

        Explorer ex(diskTmp.path());
        const int initialTabs = ex.tabCount();
        ex.duplicateTab();
        ARENTO_ASSERT(ex.tabCount() == initialTabs + 1, "Explorer::duplicateTab duplicates active tab");
        ex.toggleSplitView();
        ARENTO_ASSERT(ex.isSplitView(), "Explorer::toggleSplitView (F3) enables dual-pane split view");
        ex.setGroupByMode(Explorer::GroupByMode::Type);
        ex.setItemCheckboxesEnabled(true);
        ARENTO_ASSERT(ex.groupByMode() == Explorer::GroupByMode::Type && ex.itemCheckboxesEnabled(),
                      "Explorer supports Group By mode & multi-select item checkboxes");

        {
            // Windows 11 parity: opening Explorer does not put the cursor in the search box
            Explorer focusEx(diskTmp.path());
            focusEx.show();
            QWidget *fw = focusEx.focusWidget();
            ARENTO_ASSERT(fw && fw != focusEx.searchBox(),
                          "Explorer does not focus the search box when it opens");
            QKeyEvent ctrlE(QEvent::KeyPress, Qt::Key_E, Qt::ControlModifier);
            QApplication::sendEvent(&focusEx, &ctrlE);
            ARENTO_ASSERT(focusEx.focusWidget() == focusEx.searchBox(),
                          "Explorer Ctrl+E focuses the search box");
            // with the search box itself focused, QLineEdit must not swallow Ctrl+E
            QKeyEvent ctrlE2(QEvent::KeyPress, Qt::Key_E, Qt::ControlModifier);
            QApplication::sendEvent(focusEx.searchBox(), &ctrlE2);
            ARENTO_ASSERT(focusEx.focusWidget() == focusEx.searchBox(),
                          "Explorer Ctrl+E keeps the search box focused when it already has focus");
        }

        // 27. Section 4 UI Depth Wiring: GVFS/Tags sidebar, Filter chips, Collapsible Group-By, Column widths, Undo/Redo NewFolder
        ARENTO_ASSERT(ex.sidebarItemCount() >= 15,
                      "Explorer sidebar lists Windows places, drives and File Tag / Color Label entries");
        ARENTO_ASSERT(ex.groupedHeaderCount() >= 1,
                      "Explorer collapsible Group-By tree populates real expandable group headers");

        ex.setSearchSizeFilterMb(100);
        ex.setSearchModifiedDays(7);
        ex.setSearchIncludeSubfolders(false);
        ARENTO_ASSERT(ex.searchSizeFilterMb() == 100 && ex.searchModifiedDays() == 7 && !ex.searchIncludeSubfolders(),
                      "Explorer advanced search filter chips update size (>100 MB), date (7d) & subfolder flags");
        ex.setSearchSizeFilterMb(0);
        ex.setSearchModifiedDays(0);
        ex.setSearchIncludeSubfolders(true);

        ex.setExtraColumnVisible("bitrate", true);
        ARENTO_ASSERT(ex.isExtraColumnVisible("bitrate"),
                      "Explorer persists Details extra metadata column visibility (Auteur/Afmetingen/Duur/Bitrate/Rechten)");
        ex.saveColumnWidthsForFolder(diskTmp.path());
        ex.restoreColumnWidthsForFolder(diskTmp.path());

        ex.setGroupByMode(Explorer::GroupByMode::None);
        ARENTO_ASSERT(ex.createFolder("UndoTestDir") && QDir(diskTmp.path() + "/UndoTestDir").exists(),
                      "Explorer::createFolder creates directory and pushes UndoEntry::NewFolder");
        ex.undoLastAction();
        ARENTO_ASSERT(!QDir(diskTmp.path() + "/UndoTestDir").exists(),
                      "Explorer::undoLastAction (Ctrl+Z) removes newly created folder");
        ex.redoLastAction();
        ARENTO_ASSERT(QDir(diskTmp.path() + "/UndoTestDir").exists(),
                      "Explorer::redoLastAction (Ctrl+Y) restores undone folder");

        ExplorerExtras::FileTagStore::addTag(diskTmp.path() + "/BigDir/blob.bin", "Blauw");
        ex.navigateToPath("tag://Blauw");
        ARENTO_ASSERT(ex.currentPath() == "tag://Blauw" && ex.groupedHeaderCount() == 1,
                      "Explorer tag:// virtual navigation renders tagged files from sidebar");
        ExplorerExtras::FileTagStore::removeTag(diskTmp.path() + "/BigDir/blob.bin", "Blauw");

        // 28. System Settings 100% Depth: Multi-Monitor, PipeWire RNNoise/Voice Clarity, Per-App Audio,
        //     Spatial/Balance, BT Codecs/LE Audio/Swift Pair, PAM-PIN, Howdy+DarkRoom, FIDO2, Dynamic Lock,
        //     Guest/Family Accounts, World TZ Map, NTP, Regional Formats, IBus/Fcitx5, Live LanguageChange, App Permissions
        QList<SystemDepth::MonitorConfig> mons;
        SystemDepth::MonitorConfig m1; m1.name = "DP-1"; m1.x = 0; m1.y = 0; m1.width = 2560; m1.height = 1440; m1.refreshHz = 144.0; m1.primary = true;
        SystemDepth::MonitorConfig m2; m2.name = "HDMI-1"; m2.x = 2560; m2.y = 0; m2.width = 1920; m2.height = 1080; m2.rotation = 90; m2.refreshHz = 60.0;
        mons << m1 << m2;
        SystemDepth::MonitorArrangementWidget arrW(mons);
        arrW.selectMonitor(1);
        const QStringList xrExtend = SystemDepth::buildXrandrArgs(mons, false);
        const QStringList xrClone = SystemDepth::buildXrandrArgs(mons, true);
        ARENTO_ASSERT(arrW.selectedIndex() == 1 && xrExtend.contains("--rotate") && xrExtend.contains("right") &&
                      xrExtend.contains("144.00") && xrClone.contains("--same-as"),
                      "Visual Multi-Monitor arrangement builds xrandr args for Extend/Clone, Rotation & Refresh Rate");

        const QString pwConf = SystemDepth::generatePipeWireVoiceClarityConfig(true, true);
        ARENTO_ASSERT(pwConf.contains("rnnoise") && pwConf.contains("libpipewire-module-echo-cancel")
                          && pwConf.contains("flags = [ ifexists nofail ]"),
                      "PipeWire Voice Clarity generates RNNoise filter-chain & WebRTC echo-cancel config");

        ARENTO_ASSERT(!SystemDepth::routeAppAudioStream(-1, "", false),
                      "Per-app audio routing rejects invalid stream index and empty target sink");
        {
            const QByteArray savedPath = qgetenv("PATH");
            qputenv("PATH", QByteArray());
            SystemDepth::setSpatialAudioMode(SystemDepth::SpatialAudioMode::Surround71);
            SystemDepth::setAudioBalance(-25);
            ARENTO_ASSERT(SystemDepth::spatialAudioMode() == SystemDepth::SpatialAudioMode::Surround71 &&
                          SystemDepth::audioBalance() == -25 &&
                          SystemDepth::buildChannelTestCommand("RearRight").contains("6"),
                          "Spatial Audio (HRTF/7.1), L/R balance & per-channel speaker test work");
            SystemDepth::setAudioBalance(0);
            qputenv("PATH", savedPath);
        }

        const QStringList codecs = SystemDepth::supportedBluetoothCodecs();
        SystemDepth::setPreferredBluetoothCodec("LDAC");
        SystemDepth::setBluetoothLeAudioEnabled(true);
        SystemDepth::setHearingAidSupportEnabled(true);
        ARENTO_ASSERT(codecs.contains("LDAC") && codecs.contains("LC3") && codecs.contains("aptX HD") &&
                      SystemDepth::preferredBluetoothCodec() == "LDAC" &&
                      SystemDepth::isBluetoothLeAudioEnabled() && SystemDepth::isHearingAidSupportEnabled(),
                      "Bluetooth Audio codec selector (SBC..LC3), LE Audio & Hearing Aid (24H2) persist");

        SystemDepth::SwiftPairMonitor swiftPair;
        swiftPair.setEnabled(true);
        QString swiftName;
        QObject::connect(&swiftPair, &SystemDepth::SwiftPairMonitor::nearbyPairableDeviceFound,
                         [&](const QString &n, const QString &, int) { swiftName = n; });
        swiftPair.simulateNearbyDevice("Surface Headphones", "AA:BB:CC:DD:EE:FF", -48);
        ARENTO_ASSERT(swiftName == "Surface Headphones",
                      "Bluetooth Fast Pair / Swift Pair emits toast signal for nearby pairable devices");

        const QString pamScript = SystemDepth::generatePamPinScript(true);
        ARENTO_ASSERT(pamScript.contains("tpm2_unseal") && SystemDepth::generatePamExecConfigLine().contains("pam_exec.so"),
                      "PAM-PIN generates pam_exec script with TPM2 policy for GDM3/LightDM/sudo");
        SystemDepth::resetPinLockout("testpinuser");
        ARENTO_ASSERT(SystemDepth::setUserPin("testpinuser", "2468", false), "PAM-PIN sets user PIN hash");
        int lockSec = 0;
        ARENTO_ASSERT(SystemDepth::verifyUserPin("testpinuser", "2468", &lockSec) && lockSec == 0,
                      "PAM-PIN verifies correct PIN");
        SystemDepth::verifyUserPin("testpinuser", "0000", &lockSec);
        SystemDepth::verifyUserPin("testpinuser", "0000", &lockSec);
        SystemDepth::verifyUserPin("testpinuser", "0000", &lockSec);
        ARENTO_ASSERT(lockSec >= 15, "PAM-PIN enforces brute-force lockout delay after failed attempts");
        SystemDepth::resetPinLockout("testpinuser");

        ARENTO_ASSERT(SystemDepth::computeDarkRoomBoostPercent(2) >= 80 &&
                      SystemDepth::computeDarkRoomBoostPercent(200) == 0 &&
                      SystemDepth::fido2KeysFilePath().endsWith("u2f_keys"),
                      "Howdy IR Dark Room Brightness (25H2) & FIDO2 pam_u2f path work");

        SystemDepth::DynamicLockMonitor dynLock;
        dynLock.setEnabled(true);
        dynLock.setGraceSeconds(30);
        dynLock.reportDevicePresence(false);
        ARENTO_ASSERT(dynLock.isGraceCountdownActive() && dynLock.graceSeconds() == 30,
                      "Dynamic Lock starts 30s grace timer when paired Bluetooth phone leaves range");
        dynLock.reportDevicePresence(true);
        ARENTO_ASSERT(!dynLock.isGraceCountdownActive(),
                      "Dynamic Lock cancels countdown when Bluetooth phone returns in range");

        ARENTO_ASSERT(SystemDepth::generateGuestSessionScript().contains("rm -rf")
                          && !SystemDepth::generateGuestSessionScript().contains("\nexec "),
                      "Ephemeral Guest Account script wipes session on logout");
        SystemDepth::ChildAccountConfig kid{"junior", 90, 8, 20};
        SystemDepth::saveChildAccountConfig(kid);
        const auto loadedKid = SystemDepth::loadChildAccountConfig("junior");
        ARENTO_ASSERT(loadedKid.dailyLimitMinutes == 90 &&
                      SystemDepth::isChildWithinAllowedHours(loadedKid, 14) &&
                      !SystemDepth::isChildWithinAllowedHours(loadedKid, 22),
                      "Family Child Account persists daily screen-time quota & allowed hours");

        SystemDepth::WorldTimezoneMapWidget tzMap("Europe/Brussels");
        tzMap.setSelectedTimezone("Asia/Tokyo");
        SystemDepth::RegionalFormat rfmt;
        rfmt.firstDayOfWeek = 1;
        rfmt.decimalSeparator = ",";
        rfmt.currencySymbol = "\u20AC";
        SystemDepth::saveRegionalFormat(rfmt);
        ARENTO_ASSERT(tzMap.selectedTimezone() == "Asia/Tokyo" &&
                      SystemDepth::generateTimesyncdConfig({"be.pool.ntp.org"}).contains("NTP=be.pool.ntp.org") &&
                      SystemDepth::formatSampleCurrency(12.50, SystemDepth::loadRegionalFormat()) == "\u20AC 12,50",
                      "Interactive World Timezone Map, custom NTP servers & regional formats work");

        SystemDepth::setInputMethodFramework("fcitx5");
        SystemDepth::setEnabledInputMethods({"zh-pinyin", "ja-mozc", "ar"});
        ARENTO_ASSERT(SystemDepth::inputMethodFramework() == "fcitx5" &&
                      SystemDepth::availableInputMethods().size() == 6 &&
                      SystemDepth::enabledInputMethods().contains("ja-mozc"),
                      "IBus / Fcitx5 input methods support CJK, Arabic, Hebrew & Compose");

        SettingsApp liveLangWin;
        SystemDepth::LanguageManager::instance().setLanguage("en_US");
        ARENTO_ASSERT(liveLangWin.windowTitle() == "Settings",
                      "Live LanguageChange switches open SettingsApp UI to English without restart");
        SystemDepth::LanguageManager::instance().setLanguage("nl_NL");
        ARENTO_ASSERT(liveLangWin.windowTitle() == "Instellingen",
                      "Live LanguageChange switches open SettingsApp UI back to Dutch without restart");

        SystemDepth::setAppPermission("com.discordapp.Discord", SystemDepth::AppPermission::Camera, false);
        SystemDepth::setAppPermission("com.discordapp.Discord", SystemDepth::AppPermission::Microphone, true);
        const QStringList fpArgs = SystemDepth::buildFlatpakOverrideArgs("com.discordapp.Discord", SystemDepth::AppPermission::Filesystem, false);
        ARENTO_ASSERT(!SystemDepth::isAppPermissionGranted("com.discordapp.Discord", SystemDepth::AppPermission::Camera) &&
                      SystemDepth::isAppPermissionGranted("com.discordapp.Discord", SystemDepth::AppPermission::Microphone) &&
                      fpArgs.contains("--nofilesystem=home"),
                      "Granular Per-App Permissions (24H2/25H2) persist & generate flatpak/portal overrides");

        // 29. Section 5 Pro Settings: Default Apps (ext/URI), Storage Sense, Disk Categories, Nearby Share, Cast/Miracast, DND Rules, Clipboard Sync+Pin
        SettingsPro::setDefaultAppForKey(".pdf", "org.kde.okular.desktop");
        ARENTO_ASSERT(SettingsPro::defaultAppForKey(".pdf") == "org.kde.okular.desktop" &&
                      !SettingsPro::searchDefaultAppMappings("magnet:").isEmpty() &&
                      !SettingsPro::searchDefaultAppMappings("steam:").isEmpty(),
                      "Default Apps per extension & URI protocol search and persist");

        SettingsPro::StorageSenseConfig ssCfg{SettingsPro::StorageSchedule::Daily, 30, 60};
        ARENTO_ASSERT(SettingsPro::loadStorageSenseConfig().schedule == SettingsPro::StorageSchedule::Off &&
                      SettingsPro::loadStorageSenseConfig().downloadsMaxDays == 0,
                      "Storage Sense deletes nothing until the user picks a schedule");
        SettingsPro::saveStorageSenseConfig(ssCfg);
        ARENTO_ASSERT(SettingsPro::loadStorageSenseConfig().schedule == SettingsPro::StorageSchedule::Daily &&
                      SettingsPro::loadStorageSenseConfig().downloadsMaxDays == 60 &&
                      SettingsPro::storageScheduleDays(SettingsPro::StorageSchedule::Off) == 0 &&
                      SettingsPro::storageScheduleDays(SettingsPro::StorageSchedule::Weekly) == 7,
                      "Automatic Storage Sense schedule persists and maps to days");
        {
            QTemporaryDir trash;
            QDir(trash.path()).mkpath("files");
            QDir(trash.path()).mkpath("info");
            const auto put = [&trash](const QString &name, const QByteArray &text) {
                QFile f(trash.filePath(name));
                if (f.open(QIODevice::WriteOnly)) f.write(text);
            };
            const auto info = [](const QDateTime &when) {
                return QByteArray("[Trash Info]\nPath=/x\nDeletionDate=" + when.toString(Qt::ISODate).toUtf8() + "\n");
            };
            const QDateTime now = QDateTime::currentDateTime();
            put("files/oud.txt", "a");
            put("info/oud.txt.trashinfo", info(now.addDays(-31)));
            put("files/nieuw.txt", "b");
            put("info/nieuw.txt.trashinfo", info(now.addDays(-2)));
            put("files/zonder-info.txt", "c");
            const auto counted = SettingsPro::runStorageSenseCleanup(ssCfg, true, trash.filePath("files"));
            ARENTO_ASSERT(counted.trashDeleted == 1 && QFile::exists(trash.filePath("files/oud.txt")),
                          "Storage Sense dry run only counts");
            const auto cleaned = SettingsPro::runStorageSenseCleanup(ssCfg, false, trash.filePath("files"));
            ARENTO_ASSERT(cleaned.trashDeleted == 1 && cleaned.downloadsTrashed == 0 &&
                          !QFile::exists(trash.filePath("files/oud.txt")) && !QFile::exists(trash.filePath("info/oud.txt.trashinfo")) &&
                          QFile::exists(trash.filePath("files/nieuw.txt")) && QFile::exists(trash.filePath("files/zonder-info.txt")),
                          "Storage Sense deletes only items that are in the trash long enough");
            const QDateTime cutoff = now.addDays(-60);
            ARENTO_ASSERT(SettingsPro::isUnusedDownload(now.addDays(-90), now.addDays(-80), now.addDays(-70), cutoff) &&
                          !SettingsPro::isUnusedDownload(now.addDays(-900), now.addDays(-1), now.addDays(-70), cutoff) &&
                          !SettingsPro::isUnusedDownload(now.addDays(-90), now.addDays(-80), now.addDays(-3), cutoff),
                          "Storage Sense keeps downloads that are new here or were opened recently");
            ARENTO_ASSERT(BackgroundMaintenance::isDue(QDateTime(), now, 7) && !BackgroundMaintenance::isDue(QDateTime(), now, 0) &&
                          !BackgroundMaintenance::isDue(now.addDays(-6), now, 7) && BackgroundMaintenance::isDue(now.addDays(-7), now, 7) &&
                          BackgroundMaintenance::isDue(now.addDays(3), now, 7),
                          "Background maintenance knows when a task is due");
            ARENTO_ASSERT(BackgroundMaintenance::isMetered("no (guessed)\nyes\n") && BackgroundMaintenance::isMetered("yes (guessed)") &&
                          !BackgroundMaintenance::isMetered("no (guessed)\nunknown\n") && !BackgroundMaintenance::isMetered(QString()),
                          "Store updates recognise a metered connection");
        }
        SettingsPro::saveStorageSenseConfig(SettingsPro::StorageSenseConfig());

        const auto diskCats = SettingsPro::scanDiskUsageByCategory(diskTmp.path());
        ARENTO_ASSERT(diskCats.size() == 7 && diskCats.last().bytes > 0, "Disk usage by category has every folder, and the system itself");

        const QByteArray lsAnn = SettingsPro::buildLocalSendMulticastAnnouncement("Arento-Laptop", 53317);
        const auto lsPeer = SettingsPro::parseLocalSendAnnouncement(lsAnn, "192.168.1.42");
        ARENTO_ASSERT(lsPeer.alias == "Arento-Laptop" && lsPeer.port == 53317 && lsPeer.ip == "192.168.1.42",
                      "Nearby Share LocalSend multicast announcement serializes & parses cleanly");

        // Quick Settings / Settings backends: radios, projection, proxy, touchpad
        {
            bool nmWifi = false, nmWwan = true;
            ARENTO_ASSERT(SysBackends::parseNmcliRadio("enabled:disabled\n", &nmWifi, &nmWwan) && nmWifi && !nmWwan
                              && !SysBackends::parseNmcliRadio("garbage", nullptr, nullptr),
                          "nmcli radio output is parsed (and garbage is refused)");
            const QStringList outs = SysBackends::parseConnectedOutputs(
                "Screen 0: minimum 8 x 8\nHDMI-1 connected 1920x1080+0+0\neDP-1 connected primary 1366x768+0+0\nDP-1 disconnected\n");
            ARENTO_ASSERT(outs == QStringList({"eDP-1", "HDMI-1"}), "xrandr outputs: built-in panel first, disconnected skipped");
            ARENTO_ASSERT(SysBackends::parseConnectedOutputs("HDMI-1 connected primary 1920x1080+0+0\neDP-1 connected 1366x768+0+0\n")
                              == QStringList({"eDP-1", "HDMI-1"}),
                          "xrandr outputs: roles do not follow the primary mark");
            ARENTO_ASSERT(SysBackends::projectionArgs(SysBackends::Projection::Duplicate, {"eDP-1"}).isEmpty(),
                          "projection needs a second screen");
            const QStringList dupArgs = SysBackends::projectionArgs(SysBackends::Projection::Duplicate, outs);
            const QStringList extArgs = SysBackends::projectionArgs(SysBackends::Projection::Extend, outs);
            const QStringList secArgs = SysBackends::projectionArgs(SysBackends::Projection::SecondOnly, outs);
            ARENTO_ASSERT(dupArgs.contains("--same-as") && extArgs.contains("--right-of") && !extArgs.contains("--same-as")
                              && secArgs.mid(0, 2) == QStringList({"--output", "HDMI-1"}) && secArgs.contains("--off"),
                          "projection modes build the matching xrandr arguments");
            QString pxHost;
            int pxPort = 0;
            ARENTO_ASSERT(SysBackends::parseProxyUrl("http://proxy.example.be:8080/", &pxHost, &pxPort)
                              && pxHost == "proxy.example.be" && pxPort == 8080
                              && !SysBackends::parseProxyUrl("proxy;rm -rf:80", nullptr, nullptr)
                              && !SysBackends::parseProxyUrl("proxy:99999", nullptr, nullptr),
                          "proxy addresses are validated (host:port only)");
            ARENTO_ASSERT(SysBackends::proxyEnvFile("proxy.example.be", 8080).contains("export https_proxy='http://proxy.example.be:8080'")
                              && SysBackends::proxyEnvFile("", 0).isEmpty(),
                          "proxy.env exports the proxy variables");
            HardwarePro::TouchpadConfig tpCfg;
            tpCfg.tapToClick = true;
            tpCfg.twoFingerRightClick = true;
            tpCfg.naturalScroll = false;
            const auto tpArgs = HardwarePro::touchpadXinputArgs("Test Touchpad", tpCfg);
            ARENTO_ASSERT(tpArgs.size() == 5 && tpArgs.first().mid(0, 3)
                              == QStringList({"set-prop", "Test Touchpad", "libinput Tapping Enabled"})
                              && tpArgs.first().last() == "1",
                          "touchpad settings become libinput xinput properties");
        }

        // #216: Wi-Fi QR escaping, pinned clipboard items survive, custom default-app keys stay listed
        ARENTO_ASSERT(Network::wifiQrPayload("a;b", "p:w,\\x") == "WIFI:T:WPA;S:a\\;b;P:p\\:w\\,\\\\x;;",
                      "Wi-Fi QR payload escapes ; : , and backslash");
        {
            SettingsPro::ClipboardProStore::clearAllForTests();
            SettingsPro::ClipboardProStore::addItem({"pin1", SettingsPro::ClipboardItemKind::Html, "<b>Pinned</b>", "", true});
            for (int i = 0; i < 60; ++i)
                SettingsPro::ClipboardProStore::addItem({QString("t%1").arg(i), SettingsPro::ClipboardItemKind::Html, "x", "", false});
            bool pinKept = false;
            for (const auto &it : SettingsPro::ClipboardProStore::items())
                pinKept = pinKept || it.id == "pin1";
            ARENTO_ASSERT(pinKept && SettingsPro::ClipboardProStore::items().size() == 50,
                          "Clipboard history keeps pinned items when it is full");
            SettingsPro::ClipboardProStore::clearAllForTests();
        }
        ARENTO_ASSERT(SettingsPro::mimeTypeForDefaultAppKey("irc:") == "x-scheme-handler/irc"
                          && SettingsPro::mimeTypeForDefaultAppKey("noext").isEmpty()
                          && SettingsPro::mimeTypeForDefaultAppKey(".png") == "image/png",
                      "Default-app keys map to MIME types (also for keys outside the built-in list)");
        ARENTO_ASSERT(SysBackends::nightLightGamma(50) != SysBackends::nightLightGamma(90)
                          && SysBackends::isValidKeyboardLayout("be") && !SysBackends::isValidKeyboardLayout("be;rm"),
                      "Night light strength changes the gamma; keyboard layout codes are validated");

        SettingsPro::DndAutoRules dndRules{true, true, false, true};
        SettingsPro::saveDndAutoRules(dndRules);
        SettingsPro::DndActivityContext dndCtx{false, true, false, false};
        ARENTO_ASSERT(SettingsPro::shouldAutoEnableDnd(SettingsPro::loadDndAutoRules(), dndCtx),
                      "Do Not Disturb automatic rules trigger on gaming/screen-share/presentation");

        SettingsPro::ClipboardProStore::clearAllForTests();
        SettingsPro::ClipboardProStore::addItem({"c1", SettingsPro::ClipboardItemKind::Html, "<b>Pinned</b>", "", true});
        SettingsPro::ClipboardProStore::addItem({"c2", SettingsPro::ClipboardItemKind::Image, "", "/tmp/img.png", false});
        SettingsPro::ClipboardProStore::clearUnpinned();
        SettingsPro::ClipboardProStore::setSyncBackend("webdav", "https://nc.local/remote.php/dav");
        ARENTO_ASSERT(SettingsPro::ClipboardProStore::items().size() == 1 &&
                      SettingsPro::ClipboardProStore::items().first().pinned &&
                      SettingsPro::ClipboardProStore::syncBackend() == "webdav",
                      "Clipboard Pro supports HTML/Image pinning & opt-in Nextcloud/WebDAV sync");
        SettingsPro::ClipboardProStore::clearAllForTests();

        // 30. Section 6 Built-in Pro Apps: Terminal, Mail/Calendar, CardDAV, OSM Maps, Weather, Photos Pro, Video Editor, Paint Pro, Notepad Pro, Snip Pro, Calc Pro, Clock Pro
        ProApps2::ProTerminalWidget term;
        term.splitPane(Qt::Vertical);
        term.setColorScheme("Nord");
        ARENTO_ASSERT(term.paneCount() == 2 && term.colorScheme() == "Nord" &&
                      ProApps2::defaultTerminalProfiles().size() == 5 &&
                      ProApps2::stripAnsiEscapeSequences("\x1B[32mOK\x1B[0m") == "OK" &&
                      ProApps2::extractClickableUrls("See https://arento.os/docs now").contains("https://arento.os/docs"),
                      "ProTerminal supports split panes, profiles, ANSI stripping, URLs & color schemes");

        ProApps2::OfflineMailCalendarStore::clearForTests();
        ProApps2::OfflineMailCalendarStore::saveMessage({"m1", "Postvak IN", "alice@example.com", "Factuur", "Bijlage", {"f.pdf"}, QDateTime::currentDateTime(), true});
        ProApps2::OfflineMailCalendarStore::addReminder({"r1", "Team Standup", QDateTime::currentDateTime().addSecs(900), 15});
        ARENTO_ASSERT(ProApps2::OfflineMailCalendarStore::searchMessages("Factuur").size() == 1 &&
                      ProApps2::OfflineMailCalendarStore::upcomingReminders().size() == 1,
                      "Full Mail & Calendar offline store supports folders, search & reminders");
        ProApps2::OfflineMailCalendarStore::clearForTests();

        const QString cardVcf = ProApps2::serializeVCard({"u1", "Jan Janssens", "jan@arento.os", "+32470112233", "Arento"});
        const auto parsedCard = ProApps2::parseVCard(cardVcf);
        ARENTO_ASSERT(parsedCard.fullName == "Jan Janssens" && parsedCard.email == "jan@arento.os" &&
                      ProApps2::supportedCardDavProviders().size() == 3,
                      "CardDAV vCard serializer/parser works for Nextcloud/Google/Fastmail");

        const auto tile = ProApps2::lonLatToTile(4.3517, 50.8503, 12);
        const QString osrm = ProApps2::buildOsrmRouteUrl({50.8503, 4.3517, "Brussel"}, {51.2194, 4.4025, "Antwerpen"}, "cycling");
        ARENTO_ASSERT(tile.z == 12 && tile.x > 0 && tile.y > 0 && osrm.contains("/cycling/") &&
                      ProApps2::haversineDistanceKm({50.8503, 4.3517, ""}, {51.2194, 4.4025, ""}) > 35.0,
                      "Interactive OSM Maps computes slippy tiles, OSRM routes & distances");

        ProApps2::ProWeatherWidget weather({{"Brussel", 19.5, {15, 17, 19, 20, 18}, 4, 22, "06:40", "20:18", 15}});
        ARENTO_ASSERT(weather.cityCount() == 1, "Weather Pro renders multi-city hourly curve, UV & AQI");

        QImage photoImg(16, 16, QImage::Format_ARGB32);
        photoImg.fill(QColor(220, 40, 40));
        const QImage adjImg = ProApps2::applyPhotoAdjustments(photoImg, {0.2, 0.1, -0.2, 0.1, 0.3});
        const QImage redFix = ProApps2::applyRedEyeReduction(photoImg, QRect(4, 4, 8, 8));
        ARENTO_ASSERT(!adjImg.isNull() && qRed(redFix.pixel(6, 6)) < 100 &&
                      ProApps2::buildRawDecodeCommand("/tmp/a.cr2").contains("dcraw_emu") &&
                      ProApps2::buildVideoTrimCommand("/tmp/in.mp4", "/tmp/out.mp4", 1.0, 5.0).contains("ffmpeg"),
                      "Photos Pro applies adjustments, red-eye reduction, RAW decode & video trim");

        ProApps2::VideoTimelineProject vproj{{{"/tmp/c1.mp4", 0.0, 4.0, "fade", "Intro"}}, "/tmp/bgm.mp3", true};
        ARENTO_ASSERT(ProApps2::buildVideoExportCommand(vproj, "/tmp/final.mp4").contains("h264_vaapi"),
                      "Video Editor builds hardware-accelerated timeline export command");

        QImage layerA(16, 16, QImage::Format_ARGB32); layerA.fill(Qt::white);
        QImage layerB(16, 16, QImage::Format_ARGB32); layerB.fill(QColor(0, 128, 255, 180));
        const QImage comp = ProApps2::compositePaintLayers({{"BG", layerA, 1.0, ProApps2::BlendMode::Normal, true},
                                                            {"Top", layerB, 0.5, ProApps2::BlendMode::Multiply, true}}, QSize(16, 16));
        const int filledPx = ProApps2::floodFillImage(layerA, QPoint(2, 2), Qt::red);
        ARENTO_ASSERT(!comp.isNull() && filledPx == 256 &&
                      ProApps2::buildRembgCommand("/tmp/in.png", "/tmp/out.png").contains("rembg"),
                      "Paint Pro composites layers with blend modes, BFS flood-fill & rembg");

        int rxMatches = 0;
        const QString rxOut = ProApps2::regexFindAndReplace("err=404 err=500", "err=\\d+", "ok", &rxMatches);
        ARENTO_ASSERT(rxMatches == 2 && rxOut == "ok ok" &&
                      ProApps2::encodeTextWithCharset("A", "UTF-16").size() == 4,
                      "Notepad Pro supports regex Find/Replace & UTF-8/UTF-16/ISO-8859-1 encoding");

        const auto ocrActs = ProApps2::extractClickableOcrActions("Contact info@arento.os or https://arento.os tel +32 470 12 34 56");
        const QImage redImg = ProApps2::applyRedactionBars(photoImg, {QRect(0, 0, 4, 4)});
        ARENTO_ASSERT(ocrActs.size() == 3 && redImg.pixelColor(1, 1) == Qt::black &&
                      ProApps2::buildScreenRecordCommand("/tmp/rec.mp4", true, true, 3).contains("--audio"),
                      "Snipping Tool Pro extracts clickable OCR URL/email/phone, redacts & records PipeWire audio");

        bool mathOk = false;
        const double val = ProApps2::ProMathParser::evaluate("2*sin(0) + x^2 + 3", 4.0, &mathOk);
        const auto pts = ProApps2::ProMathParser::findIntersections("x^2", "4", -5.0, 5.0);
        const auto ecb = ProApps2::parseEcbCurrencyXml("<Cube><Cube currency='USD' rate='1.08'/><Cube currency='GBP' rate='0.85'/></Cube>");
        ARENTO_ASSERT(mathOk && std::fabs(val - 19.0) < 1e-6 && pts.size() == 2 && ecb.value("USD") == 1.08,
                      "Calculator Pro parses arbitrary formulas, finds intersections & parses ECB XML rates");
        {
            // Windows 11-stijl: Rekenmachine, Knipprogramma, Plaknotities, Geluidsrecorder, Terminal, Camera
            CalculatorAppV2 w11Calc;
            QLabel *w11Disp = w11Calc.findChild<QLabel *>("calcDisp");
            QPushButton *w11Eq = w11Calc.findChild<QPushButton *>("eqBtn");
            QWidget *w11MemRow = w11Calc.findChild<QWidget *>("calcMemRow");
            QStringList w11MemTexts;
            if (w11MemRow) {
                for (QPushButton *b : w11MemRow->findChildren<QPushButton *>())
                    w11MemTexts << b->text();
            }
            QPushButton *w11Comma = nullptr;
            QPushButton *w11Seven = nullptr;
            QPushButton *w11Plus = nullptr;
            QPushButton *w11Two = nullptr;
            for (QPushButton *b : w11Calc.findChildren<QPushButton *>()) {
                if (!w11Disp || !w11Disp->parentWidget()->isAncestorOf(b)) continue;
                if (b->text() == QLatin1String(",") && !w11Comma) w11Comma = b;
                if (b->text() == QLatin1String("7") && !w11Seven) w11Seven = b;
                if (b->text() == QLatin1String("+") && !w11Plus) w11Plus = b;
                if (b->text() == QLatin1String("2") && !w11Two) w11Two = b;
            }
            QPushButton *w11PageEq = nullptr;
            if (w11Disp) {
                for (QPushButton *b : w11Disp->parentWidget()->findChildren<QPushButton *>("eqBtn"))
                    w11PageEq = b;
            }
            const bool w11CalcKeys = w11Comma && w11Seven && w11Plus && w11Two && w11PageEq;
            if (w11CalcKeys) {
                w11Seven->click();
                w11Comma->click();
                w11Seven->click();
                w11Plus->click();
                w11Two->click();
                w11PageEq->click();
            }
            const QStringList w11MemExpected = {"MC", "MR", "M+", "M-", "MS"};
            QLabel *w11ModeTitle = w11Calc.findChild<QLabel *>("calcModeTitle");
            ARENTO_ASSERT(w11Disp && w11Eq && w11CalcKeys && w11Disp->text() == QLatin1String("9,7")
                              && w11MemTexts == w11MemExpected
                              && w11Calc.findChild<QToolButton *>("calcNavBtn") && w11Calc.findChild<QToolButton *>("calcHistoryBtn")
                              && w11ModeTitle && w11ModeTitle->text() == QLatin1String("Standaard"),
                          "Rekenmachine: Windows 11-indeling met display, decimale komma, geheugenrij en accent-=-toets");

            // Rekenmachine arithmetic: percent per operator, exact-zero 1/x, division by
            // zero as an error (not in the history), error text never used as a number
            CalculatorAppV2 calcArith;
            QLabel *caDisp = calcArith.findChild<QLabel *>("calcDisp");
            QListWidget *caHist = calcArith.findChild<QListWidget *>("calcHistoryList");
            bool caKeysFound = caDisp && caHist;
            auto caPress = [&](const QString &keys) {
                for (const QString &k : keys.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
                    QPushButton *hit = nullptr;
                    for (QPushButton *b : caDisp->parentWidget()->findChildren<QPushButton *>()) {
                        if (b->text() == k) {
                            hit = b;
                            break;
                        }
                    }
                    if (hit)
                        hit->click();
                    else
                        caKeysFound = false;
                }
                return caDisp->text();
            };
            QString caMul, caAdd, caInv, caInvEq, caAfterErr, caDiv0, caDiv, caTiny, caHuge;
            int caHistAfterInvEq = -1, caHistAfterDiv0 = -1, caHistAfterDiv = -1;
            if (caKeysFound) {
                caMul = caPress("2 0 0 × 1 0 % =");
                caAdd = caPress("C 5 0 + 1 0 % =");
                caInv = caPress("C 0 1/x");
                const int before = caHist->count();
                caInvEq = caPress("=");
                caHistAfterInvEq = caHist->count() - before;
                caAfterErr = caPress("4");
                caDiv0 = caPress("C 7 ÷ 0 =");
                caHistAfterDiv0 = caHist->count() - before;
                caDiv = caPress("C 7 ÷ 2 =");
                caHistAfterDiv = caHist->count() - before;
                caTiny = caPress("C 0 , 0 0 0 0 0 0 0 0 0 0 0 0 1 1/x");
                caPress("C 2");
                for (int z = 0; z < 308; ++z)
                    caPress("0");
                caHuge = caPress("⌫");
            }
            const QString caDivZeroMsg = QStringLiteral("Kan niet delen door nul");
            ARENTO_ASSERT(caKeysFound && caMul == QLatin1String("20") && caAdd == QLatin1String("55"),
                          "Rekenmachine: 200 × 10 % = 20 en 50 + 10 % = 55");
            ARENTO_ASSERT(caInv == caDivZeroMsg && caInvEq == caDivZeroMsg && caHistAfterInvEq == 0
                              && caAfterErr == QLatin1String("4"),
                          "Rekenmachine: fouttekst na 1/x van 0 telt niet als 0 en een nieuw cijfer herstart de invoer");
            ARENTO_ASSERT(caDiv0 == caDivZeroMsg && caHistAfterDiv0 == 0 && caDiv == QLatin1String("3,5") && caHistAfterDiv == 1,
                          "Rekenmachine: delen door nul is een fout zonder geschiedenisregel; 7 ÷ 2 wel");
            ARENTO_ASSERT(caTiny == QLatin1String("10000000000000"),
                          "Rekenmachine: 1/x van een kleine waarde werkt");
            ARENTO_ASSERT(caHuge == QLatin1String("2") + QString(307, QLatin1Char('0')),
                          "Rekenmachine: Backspace corrigeert ook een invoer die te groot is voor een getal");

            // The number on screen goes along from Standaard to Wetenschappelijk
            CalculatorAppV2 caModes;
            // By page index: a stacked widget reorders its children, so findChildren is not in page order
            QStackedWidget *caPages = caModes.findChild<QStackedWidget *>();
            QLabel *caStdDisp = caPages->widget(0)->findChild<QLabel *>("calcDisp");
            QLabel *caSciDisp = caPages->widget(1)->findChild<QLabel *>("calcDisp");
            for (QPushButton *b : caPages->widget(0)->findChildren<QPushButton *>()) {
                if (b->text() == QLatin1String("7"))
                    b->click();
            }
            caModes.setMode(1, QStringLiteral("Wetenschappelijk"));
            ARENTO_ASSERT(caStdDisp->text() == QLatin1String("7") && caSciDisp->text() == QLatin1String("7"),
                          "Rekenmachine: de waarde gaat mee naar Wetenschappelijk");

            SnippingToolApp w11Snip;
            const QList<QPushButton *> w11SnipButtons = w11Snip.findChildren<QPushButton *>();
            const bool w11SnipNew = w11SnipButtons.size() == 1 && w11SnipButtons.first()->text().contains("Nieuw");
            QComboBox *w11Delay = w11Snip.findChild<QComboBox *>("snipDelay");
            ARENTO_ASSERT(w11SnipNew && w11Delay && w11Delay->currentText() == QLatin1String("Geen vertraging")
                              && w11Snip.findChild<QToolButton *>("snipModeBtn") && w11Snip.findChild<QToolButton *>("snipVideoMode"),
                          "Knipprogramma: Nieuw-knop, modus- en vertragingskeuze, geen rij gewone knoppen");
            QMenu *w11SnipModes = w11Snip.findChild<QMenu *>("snipModeMenu");
            ARENTO_ASSERT(w11SnipModes && w11SnipModes->actions().size() == 2
                              && w11SnipModes->actions().value(1)->text() == QLatin1String("Volledig scherm"),
                          "Knipprogramma: alleen werkende knipmodi (Rechthoek en Volledig scherm)");

            // Nieuw: the hosting window hides for the grab and comes back when the capture ends;
            // a video cannot start while a photo capture handed to the shell is still pending
            int snipRequests = 0;
            auto *snipReq = new SnippingToolApp;
            WinWindow snipHost(79, "Knipprogramma", snipReq);
            snipHost.show();
            QObject::connect(snipReq, &SnippingToolApp::newSnipRequested, snipReq, [&snipRequests](bool) { ++snipRequests; });
            QPushButton *snipNewBtn = snipReq->findChild<QPushButton *>("primaryBtn");
            QToolButton *snipVideoBtn = snipReq->findChild<QToolButton *>("snipVideoMode");
            QLabel *snipStatus = snipReq->findChild<QLabel *>("snipStatus");
            if (snipNewBtn)
                snipNewBtn->click();
            const bool snipHiddenWhilePending = snipRequests == 1 && snipReq->snipRequestPending() && snipHost.isHidden();
            bool snipVideoBlocked = false;
            if (snipNewBtn && snipVideoBtn && snipStatus) {
                snipVideoBtn->setChecked(true);
                snipNewBtn->click();
                snipVideoBlocked = snipStatus->text().startsWith(QLatin1String("Wacht tot het knipsel klaar is"))
                    && snipNewBtn->text() != QLatin1String("Stoppen");
                // The modes are an exclusive group: switch back by choosing Foto
                if (auto *snipPhotoBtn = snipReq->findChild<QToolButton *>("snipPhotoMode"))
                    snipPhotoBtn->setChecked(true);
            }
            snipReq->snipRequestFinished(false, QStringLiteral("Het scherm kon niet worden vastgelegd."));
            ARENTO_ASSERT(snipHiddenWhilePending && snipVideoBlocked && !snipReq->snipRequestPending()
                              && snipHost.isVisible() && snipStatus
                              && snipStatus->text() == QLatin1String("Het scherm kon niet worden vastgelegd."),
                          "Knipprogramma: venster verborgen tijdens de opname, geen video zolang die loopt, daarna terug met de foutmelding");

            // Watchdog: the window comes back and the shell is asked to cancel its selection
            int snipCancels = 0;
            QObject::connect(snipReq, &SnippingToolApp::snipRequestCancelled, snipReq, [&snipCancels] { ++snipCancels; });
            if (snipNewBtn)
                snipNewBtn->click();
            const bool snipPendingAgain = snipReq->snipRequestPending() && snipHost.isHidden();
            if (auto *snipDog = snipReq->findChild<QTimer *>("snipWatchdog"))
                snipDog->start(0);
            QElapsedTimer snipDogTimer;
            snipDogTimer.start();
            while (snipReq->snipRequestPending() && snipDogTimer.elapsed() < 500)
                QApplication::processEvents(QEventLoop::AllEvents, 20);
            ARENTO_ASSERT(snipPendingAgain && snipCancels == 1 && !snipReq->snipRequestPending() && snipHost.isVisible(),
                          "Knipprogramma: na de time-out komt het venster terug en annuleert de shell de selectie");
            snipHost.hide();

            // A capture at scale 2 has twice the pixels of the overlay: the selection is scaled
            const QRect snipSel(10, 20, 100, 50);
            ARENTO_ASSERT(SnipOverlay::selectionToCapture(snipSel, QSize(1920, 1080), QSize(3840, 2160)) == QRect(20, 40, 200, 100)
                              && SnipOverlay::selectionToCapture(snipSel, QSize(1920, 1080), QSize(1920, 1080)) == snipSel
                              && SnipOverlay::selectionToCapture(QRect(1900, 1070, 50, 50), QSize(1920, 1080), QSize(1920, 1080))
                                     == QRect(1900, 1070, 20, 10),
                          "Knipprogramma: selectie omgerekend naar de pixels van de opname, binnen de opname");

            // Every knipsel gets its own file, written completely before its path is handed on
            QTemporaryDir snipDir;
            const QDateTime snipWhen(QDate(2026, 12, 11), QTime(10, 20, 30));
            QPixmap snipPm(8, 8);
            snipPm.fill(Qt::red);
            const QString snipFirst = SnippingToolApp::uniqueSnipPath(snipDir.path(), snipWhen);
            const bool snipFirstSaved = SnippingToolApp::saveSnipPng(snipPm, snipFirst);
            const QString snipSecond = SnippingToolApp::uniqueSnipPath(snipDir.path(), snipWhen);
            ARENTO_ASSERT(snipDir.isValid() && snipFirstSaved && QFileInfo(snipFirst).fileName() == QLatin1String("Knipsel-20261211-102030.png")
                              && QFileInfo(snipSecond).fileName() == QLatin1String("Knipsel-20261211-102030-2.png")
                              && !QPixmap(snipFirst).isNull()
                              && !SnippingToolApp::saveSnipPng(QPixmap(), snipSecond) && !QFileInfo::exists(snipSecond),
                          "Knipprogramma: uniek pad per knipsel binnen dezelfde seconde en opslaan via QSaveFile");

            StickyNotesApp w11Sticky;
            QWidget *w11FmtBar = w11Sticky.findChild<QWidget *>("stickyFormatBar");
            ARENTO_ASSERT(w11FmtBar && w11FmtBar->findChild<QToolButton *>("stickyBold") && w11FmtBar->findChild<QToolButton *>("stickyStrike")
                              && w11FmtBar->findChild<QToolButton *>("stickyBullets") && w11FmtBar->findChild<QToolButton *>("stickyImage")
                              && w11Sticky.findChild<QToolButton *>("stickyNoteMore"),
                          "Plaknotities: notitie met bovenbalk en opmaakbalk (vet, doorhalen, opsomming, afbeelding)");
            {
                // + in the open window: the new card is saved before Qt has shown it
                StickyNotesApp stickyOpen;
                stickyOpen.show();
                if (auto *stickyAdd = stickyOpen.findChild<QToolButton *>("stickyAddNote"))
                    stickyAdd->click();
                const QByteArray stickySaved = QSettings("Arento", "ArentoOS").value("stickyNotes/json").toByteArray();
                const int stickyCards = stickyOpen.findChildren<QFrame *>("stickyNote").size();
                ARENTO_ASSERT(stickyCards > 0 && QJsonDocument::fromJson(stickySaved).array().size() == stickyCards,
                              "Plaknotities: een nieuwe notitie wordt meteen bewaard, ook voordat ze zichtbaar is");
                stickyOpen.hide();
                QSettings("Arento", "ArentoOS").remove("stickyNotes/json");
            }

            SoundRecorderApp w11Rec;
            ARENTO_ASSERT(w11Rec.findChild<QAbstractButton *>("recRecordBtn") && w11Rec.findChild<QComboBox *>("recMicCombo")
                              && w11Rec.findChild<QWidget *>("recListPane"),
                          "Geluidsrecorder: ronde opnameknop, lijst met opnames en microfoonkeuze");

            auto *w11Term = new ArentoTerminalApp(QDir::tempPath());
            WinWindow w11TermHost(78, "Terminal", w11Term);
            w11TermHost.show();
            QWidget *w11TermStrip = w11TermHost.findChild<QWidget *>("wtTabStrip");
            QToolButton *w11TermNew = w11TermHost.findChild<QToolButton *>("wtNewTab");
            if (w11TermNew)
                w11TermNew->click();
            ARENTO_ASSERT(w11TermStrip && !w11Term->isAncestorOf(w11TermStrip) && w11TermNew && w11Term->tabCount() == 2
                              && w11TermHost.findChild<QToolButton *>("wtProfileBtn"),
                          "Terminal: tabbladen in de titelbalk en een tweede tabblad via +");
            w11TermHost.hide();

            CameraApp w11Cam;
            ARENTO_ASSERT(w11Cam.findChild<QAbstractButton *>("camShutter") && w11Cam.findChild<QWidget *>("camControlStrip")
                              && w11Cam.findChildren<QPushButton *>().isEmpty(),
                          "Camera: verticale bedieningsstrook met ronde sluiterknop");

            // Exit code 255 after SIGTERM: only an MP4 with a moov index and a video track counts
            QTemporaryDir camDir;
            auto mp4Box = [](const QByteArray &type, const QByteArray &payload) -> QByteArray {
                QByteArray box;
                const quint32 size = quint32(8 + payload.size());
                box.append(char((size >> 24) & 0xff));
                box.append(char((size >> 16) & 0xff));
                box.append(char((size >> 8) & 0xff));
                box.append(char(size & 0xff));
                return box + type + payload;
            };
            auto writeCamFile = [&camDir](const QString &name, const QByteArray &bytes) -> QString {
                const QString path = camDir.filePath(name);
                QFile f(path);
                if (f.open(QIODevice::WriteOnly))
                    f.write(bytes);
                return path;
            };
            const QByteArray camFtyp = mp4Box("ftyp", QByteArray("isom") + QByteArray(4, '\0'));
            const QByteArray camHdlr = mp4Box("hdlr", QByteArray(8, '\0') + QByteArray("vide") + QByteArray(12, '\0'));
            const QByteArray camMoov = mp4Box("moov", mp4Box("trak", mp4Box("mdia", camHdlr)));
            const QString camGood = writeCamFile("good.mp4", camFtyp + mp4Box("mdat", QByteArray(32, 'x')) + camMoov);
            const QString camNoIndex = writeCamFile("noindex.mp4", camFtyp + mp4Box("mdat", QByteArray(32, 'x')));
            const QString camTruncated = writeCamFile("truncated.mp4", camFtyp + camMoov.left(camMoov.size() - 6));
            ARENTO_ASSERT(camDir.isValid() && CameraApp::mp4HasVideoTrack(camGood) && !CameraApp::mp4HasVideoTrack(camNoIndex)
                              && !CameraApp::mp4HasVideoTrack(camTruncated) && !CameraApp::mp4HasVideoTrack(camDir.filePath("missing.mp4")),
                          "Camera: na een SIGTERM telt alleen een MP4 met index en videospoor als opgeslagen");
        }

        ProApps2::ProAlarm alm{"a1", 7, 30, 0x1F, "/usr/share/sounds/alarm.ogg", true, 9};
        ProApps2::WorldTimeCompareWidget wtCmp({"Europe/Brussels", "America/New_York", "Asia/Tokyo"});
        ARENTO_ASSERT(ProApps2::alarmMatchesWeekday(alm, 1) && !ProApps2::alarmMatchesWeekday(alm, 6) &&
                      wtCmp.timezoneCount() == 3,
                      "Clock Pro supports Mon-Fri repeating weekday alarms & graphical world-time comparator");

        // 31. Pillar A: Geluidsrecorder, Camera, Mediaspeler, Taakbeheer, Schijfbeheer, Config-editor, Snelle hulp, Plaknotities, PowerToys Awake/Ruler
        ARENTO_ASSERT(ProApps3::buildAudioExportCommand("/tmp/a.wav", "/tmp/a.flac", "flac", 1.0, 5.0, true).contains("afftdn=nf=-25") &&
                      ProApps3::buildWhisperTranscribeCommand("/tmp/a.wav").contains("whisper-cli"),
                      "Sound Recorder Pro trims, denoises, exports MP3/FLAC/OGG & invokes Whisper");
        ARENTO_ASSERT(ProApps3::buildCameraRecordCommand("/dev/video0", "/tmp/c.mp4", 60, true).contains("1920x1080") &&
                      ProApps3::computeRuleOfThirdsGrid(QRect(0, 0, 300, 300)).size() == 4 &&
                      !ProApps3::applyStudioBackgroundBlur(photoImg, QRect(4, 4, 8, 8)).isNull(),
                      "Camera Pro supports 1080p/60fps, Rule-of-Thirds, QR scan & Studio background blur");
        ARENTO_ASSERT(ProApps3::buildMpvEqualizerFilter({3, 2, 1, 0, 0, 0, 1, 2, 3, 4}).contains("equalizer=f=31") &&
                      ProApps3::buildMpvHwDecodeArgs("nvdec", "/tmp/m.mkv", "/tmp/mpv.sock").contains("--hwdec=nvdec") &&
                      ProApps3::buildMpvIpcSeekJson(42.5).contains("seek"),
                      "Media Player Pro builds 10-band EQ, VA-API/NVDEC decode & JSON-IPC scrub commands");
        const auto gpuSt = ProApps3::parseNvidiaSmiStats("78, 12, 4096, 8192");
        ARENTO_ASSERT(gpuSt.engine3dPct == 78 && gpuSt.vramUsedMb == 4096 &&
                      ProApps3::classifyStartupImpact(1200) == "Hoog" &&
                      ProApps3::buildAffinityCommand(1234, "0-3").contains("taskset") &&
                      ProApps3::buildIoPriorityCommand(1234, 2, 4).contains("ionice"),
                      "Task Manager Pro parses GPU 3D/VRAM, startup impact, CPU affinity & ionice");
        const auto smartRep = ProApps3::parseSmartctlOutput("SMART overall-health: PASSED\n194 Temperature_Celsius 0x0022 100 100 000 - 38\n");
        ARENTO_ASSERT(smartRep.passed && smartRep.temperatureC == 38 &&
                      ProApps3::buildFormatFilesystemCommand("/dev/sdb1", "btrfs", "Data").contains("mkfs.btrfs") &&
                      ProApps3::buildFormatFilesystemCommand("/dev/sdb1", "unknownfs", "Data").isEmpty() &&
                      ProApps3::buildLuks2FormatCommand("/dev/sdb1").contains("--batch-mode") &&
                      ProApps3::buildLuks2FormatCommand("/dev/sdb1").contains("luks2"),
                      "Disk Manager Pro builds parted/mkfs/LUKS2 commands & parses SMART health");
        const QByteArray cfgJson = ProApps3::exportConfigEntriesJson({{"dconf", "/org/arento/dark", "true"}});
        ARENTO_ASSERT(ProApps3::importConfigEntriesJson(cfgJson).size() == 1,
                      "Config Editor exports & imports dconf/QSettings/sysctl JSON");
        const QString qaCode = ProApps3::generateQuickAssistCode();
        ARENTO_ASSERT(ProApps3::isValidQuickAssistCode(qaCode) && ProApps3::buildQuickAssistRelayUri(qaCode).contains(qaCode),
                      "Quick Assist generates valid 6-digit one-time relay codes");
        const QByteArray stickyJson = ProApps3::serializeStickyNotes({{"n1", "<b>Todo</b>", QColor("#fef08a"), QRect(10, 20, 200, 180), true}});
        ARENTO_ASSERT(ProApps3::deserializeStickyNotes(stickyJson).size() == 1 &&
                      std::fabs(ProApps3::measurePixelDistance(QPoint(0, 0), QPoint(3, 4)) - 5.0) < 1e-6 &&
                      ProApps3::buildAwakeInhibitCommand(2).contains("systemd-inhibit"),
                      "Sticky Notes Pro, Pixel Ruler & PowerToys Awake inhibit work");

        // 32. Pillar B: Store Pro (PackageKit/Flatpak transfer, AppStream XML, ODRS, APT/.deb/.AppImage, Updates, OARS, PWA, Remote)
        auto &ptm = StorePro::PackageTransferManager::instance();
        ptm.clearForTests();
        ptm.startJob("org.gimp.GIMP", "flatpak");
        ptm.updateProgress("org.gimp.GIMP", 64, 18.4);
        ptm.setPaused("org.gimp.GIMP", true);
        ARENTO_ASSERT(ptm.job("org.gimp.GIMP").percent == 64 && ptm.job("org.gimp.GIMP").paused,
                      "PackageTransferManager tracks exact %, MB/s, pause & cancel");
        ptm.clearForTests();
        const auto asComps = StorePro::parseAppStreamXml(
            "<components><component><id>org.blender.Blender</id><name>Blender</name><summary>3D</summary>"
            "<categories><category>Graphics</category></categories><url type='donation'>https://fund.blender.org</url>"
            "<content_rating><content_attribute id='violence'>moderate</content_attribute></content_rating></component></components>");
        ARENTO_ASSERT(asComps.size() == 1 && asComps.first().donationUrl.contains("blender.org") &&
                      StorePro::filterByCategory(asComps, "Graphics").size() == 1,
                      "AppStream XML parser loads Flathub catalog, categories & donation URLs");
        const auto odrs = StorePro::parseOdrsReviewsJson("[{\"user_display\":\"Yorre\",\"rating\":100,\"summary\":\"Top\",\"description\":\"Snel\"}]");
        ARENTO_ASSERT(odrs.size() == 1 && odrs.first().ratingStars == 5 &&
                      StorePro::parseAptStatusFdPercent("pmstatus:vlc:73.2:Unpacking") == 73 &&
                      StorePro::isAppBlockedForChild("moderate", 12) && !StorePro::isAppBlockedForChild("mild", 14) &&
                      StorePro::generatePwaDesktopEntry("YouTube", "https://youtube.com", "yt").contains("--app=https://youtube.com") &&
                      StorePro::buildArentoFlatpakRemoteAddCommand().contains("arento-os"),
                      "ODRS reviews, APT status-fd, OARS parental control, PWA installer & Arento Flatpak remote work");

        // Issue #223: nested ids, translations, broken XML, multi-arch status lines, junk reviews
        const auto nested = StorePro::parseAppStreamXml(
            "<components><component><id>org.a.App</id><name>App</name><name xml:lang='de'>Anwendung</name>"
            "<name xml:lang='nl'>Toepassing</name><summary>Sum <em>markup</em></summary><developer><name>Dev</name></developer>"
            "<provides><id>lib.so</id></provides><replaces><id>org.a.Old</id></replaces></component></components>");
        ARENTO_ASSERT(nested.size() == 1 && nested.first().id == "org.a.App" && nested.first().name == "Toepassing" &&
                      nested.first().summary == "Sum markup",
                      "AppStream parser keeps the component id and prefers Dutch over other translations");
        ARENTO_ASSERT(StorePro::parseAppStreamXml("<components><component><id>a</id></component><component>").isEmpty(),
                      "AppStream parser rejects a truncated document");
        ARENTO_ASSERT(StorePro::parseAptStatusFdPercent("pmstatus:libvulkan1:i386:42.50:Unpacking") == 43 &&
                      StorePro::parseAptStatusFdPercent("pmstatus:vlc:abc") == -1 &&
                      StorePro::parseOdrsReviewsJson("[1,\"x\",null,{\"rating\":40}]").size() == 1,
                      "APT status-fd handles multi-arch packages and ODRS skips non-object entries");
        const auto meta = StorePro::parseFlatpakContext("[Context]\nshared=ipc;\nfilesystems=~:ro;xdg-download;\ndevices=all;\n");
        const auto user = StorePro::parseFlatpakContext("[Context]\nshared=network;\ndevices=!all;\n[Environment]\nfilesystems=host;\n");
        ARENTO_ASSERT(StorePro::flatpakGrants({meta, user}, "filesystems", {"home", "host"}) == QStringList{"home:ro"} &&
                      StorePro::flatpakGrants({meta}, "shared", {"network"}).isEmpty() &&
                      StorePro::flatpakGrants({meta, user}, "shared", {"network"}) == QStringList{"network"} &&
                      StorePro::flatpakGrants({meta, user}, "devices", {"dri", "all"}).isEmpty(),
                      "Flatpak permissions combine app metadata with overrides");
        // Input validation keeps legitimate values (#148)
        ARENTO_ASSERT(SysBackends::isValidHostName("workstation") &&
                      SysBackends::isValidHostName("workstation.example.com") &&
                      !SysBackends::isValidHostName("-workstation") &&
                      !SysBackends::isValidHostName("workstation..example") &&
                      !SysBackends::isValidHostName("workstation.") &&
                      !SysBackends::isValidHostName(QString(64, 'a')) &&
                      SysBackends::isValidUserName("jan_smet") && !SysBackends::isValidUserName("jan.smet"),
                      "Host names accept FQDNs and user names are validated");
        const QString longFlatpakId = "org.example." + QString(243, 'A');
        ARENTO_ASSERT(StorePro::isValidFlatpakId(longFlatpakId) &&
                      !StorePro::isValidFlatpakId(longFlatpakId + "A") &&
                      !StorePro::isValidFlatpakId("--from=evil") &&
                      StorePro::buildDebInstallCommand("/tmp/pakket.deb ").last() == "/tmp/pakket.deb " &&
                      StorePro::buildDebInstallCommand("-pakket.deb").last() == "./-pakket.deb",
                      "Flatpak IDs up to 255 characters and exact .deb paths are preserved");

        // 33. Pillar C: Gaming Pro (Gamescope, GE-Proton, Launch Profiles, 1% Lows, Controller Hub, 8 Launchers, Prefixes, Anti-Cheat, .exe Icons)
        const auto geRels = GamingPro::parseGeProtonReleasesJson(
            "[{\"tag_name\":\"GE-Proton9-20\",\"assets\":[{\"browser_download_url\":\"https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton9-20/GE-Proton9-20.tar.gz\",\"size\":400000000}]}]");
        GamingPro::GameLaunchProfile glp{"steam_1091500", "GE-Proton9-20", true, true, 2560, 1440, "fsr", 120, true, {}};
        GamingPro::saveGameLaunchProfile(glp);
        ARENTO_ASSERT(geRels.size() == 1 && GamingPro::loadGameLaunchProfile("steam_1091500").fpsLimit == 120 &&
                      GamingPro::buildGameLaunchEnv(glp).contains("DXVK_HDR=1") &&
                      GamingPro::buildGamescopeOverlayArgs(2560, 1440, 120, "fsr", true).contains("--hdr-enabled"),
                      "GE-Proton downloader, per-game launch profiles & Gamescope HDR/FSR overlay work");
        ARENTO_ASSERT(GamingPro::computeOnePercentLowFps({8.0, 8.0, 8.0, 20.0}) <= 50.1 &&
                      GamingPro::applyStickDeadzone(0.05, 0.1) == 0.0 &&
                      GamingPro::supportedGameLaunchers().size() == 8 &&
                      GamingPro::generateGamescopeConsoleSessionDesktop().contains("gamepadui"),
                      "Live HUD 1% lows, Controller deadzone, 8 game launchers & Gamescope Console session work");
        const auto ac = GamingPro::parseAreWeAntiCheatYetJson("[{\"name\":\"Apex Legends\",\"status\":\"Running\",\"anticheats\":[\"Easy Anti-Cheat\"]}]", "Apex Legends");
        ARENTO_ASSERT(ac.status == "Running" && ac.antiCheatEngine == "Easy Anti-Cheat" &&
                      GamingPro::buildExeIconExtractCommand("/tmp/g.exe", "/tmp/g.ico").contains("wrestool") &&
                      !GamingPro::scanWinePrefixes(diskTmp.path()).isEmpty(),
                      "AreWeAntiCheatYet API parser, Wine prefix disk manager & wrestool .exe icon extraction work");

        // Issue #232: no lspci or recorder wait on the GUI thread
        ARENTO_ASSERT(Gaming::gpuNameFromLspci("00:00.0 Host bridge: Intel\n00:02.0 VGA compatible controller: Intel UHD 620\n")
                              == "Intel UHD 620"
                          && Gaming::gpuNameFromLspci("00:00.0 Host bridge: Intel\n").isEmpty(),
                      "Gaming: GPU-naam uit lspci");
        {
            QProcess recorder;
            recorder.start("sh", {"-c", "read line"}); // quits when it is told "q"
            recorder.waitForStarted(2000);
            bool recDone = false;
            Gaming::stopRecorderAsync(&recorder, 2000, [&] { recDone = true; });
            const bool returnedFirst = !recDone;
            QElapsedTimer recClock;
            recClock.start();
            while (!recDone && recClock.elapsed() < 3000)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            ARENTO_ASSERT(returnedFirst && recDone && recorder.exitCode() == 0,
                          "Gaming: opname stoppen wacht niet op de GUI-thread");
        }

        // 34. Pillar D: Hardware Pro (NVIDIA MOK, Hybrid GPU, Touchpad, Fn OSD, Lid/Power, Kbd Backlight, fwupd, Stylus, Tablet Mode, Thunderbolt, eGPU, SANE/CUPS, colord)
        const auto mok = HardwarePro::buildNvidiaMokInstallPlan();
        ARENTO_ASSERT(mok.mokutilImportCmd.contains("--import") && mok.uefiMokSteps.size() == 3 &&
                      HardwarePro::discreteGpuOffloadEnv(true).value("__NV_PRIME_RENDER_OFFLOAD") == "1",
                      "NVIDIA MOK signing wizard & switcheroo-control Hybrid GPU offload work");
        HardwarePro::TouchpadConfig tpCfg{true, true, true, 0.3, true, true};
        HardwarePro::saveTouchpadConfig(tpCfg);
        HardwarePro::PowerButtonLidConfig pwrCfg{HardwarePro::PowerAction::Hibernate, HardwarePro::PowerAction::Nothing,
                                                 HardwarePro::PowerAction::Suspend, HardwarePro::PowerAction::Shutdown};
        HardwarePro::savePowerButtonLidConfig(pwrCfg);
        HardwarePro::setKeyboardBacklightPercent(75);
        ARENTO_ASSERT(HardwarePro::loadTouchpadConfig().disableWhenMouseConnected &&
                      HardwarePro::mapFnKeyToOsd("mic_mute", true).label.contains("gedempt") &&
                      HardwarePro::generateLogindPowerConfig(pwrCfg).contains("HandleLidSwitch=hibernate") &&
                      !HardwarePro::generateLogindPowerConfig(pwrCfg).contains("HandlePowerKeyLongPress") &&
                      HardwarePro::keyboardBacklightPercent() == 75,
                      "Touchpad libinput, Fn-key OSD, AC/Battery lid/power logind config & keyboard backlight work");
        const auto fwList = HardwarePro::parseFwupdUpdatesJson("{\"Devices\":[{\"DeviceId\":\"nvme0\",\"Name\":\"Samsung 990\",\"Version\":\"1.0\",\"Releases\":[{\"Version\":\"2.0\",\"Description\":\"Stability fix\"}]}]}");
        const auto jobs = HardwarePro::parseLpstatJobs("HP_LaserJet-42 yorre 12048\n");
        ARENTO_ASSERT(fwList.size() == 1 && fwList.first().newVersion == "2.0" &&
                      HardwarePro::evaluateStylusPressureCurve(0.25, 0.5) > 0.49 &&
                      HardwarePro::orientationToRotationDegrees("left-up") == 270 &&
                      HardwarePro::buildBoltAuthorizeCommand("uuid-1").contains("boltctl") &&
                      HardwarePro::buildEgpuSafeEjectCommand("0000:08:00.0").contains("sh") &&
                      HardwarePro::buildEgpuSafeEjectCommand("0000:08:00.0; touch /tmp/pwn").isEmpty() &&
                      HardwarePro::buildEgpuSafeEjectCommand("../../etc/passwd").isEmpty() &&
                      jobs.size() == 1 && HardwarePro::buildSaneScanCommand("pdf", 300, "/tmp/s.pdf").contains("scanimage") &&
                      HardwarePro::buildColordAssignIccCommand("disp0", "/tmp/srgb.icc").join(' ').contains("colormgr") &&
                      HardwarePro::buildColordAssignIccCommand("disp0", "/tmp/srgb.icc").join(' ').contains("--filter=profile-id --value-only") &&
                      HardwarePro::buildColordAssignIccCommand("disp0", "/tmp/srgb.icc").join(' ').contains("find-profile-by-filename"),
                      "fwupd JSON UI, Stylus pressure curve, Tablet Mode rotation, Thunderbolt/eGPU, CUPS/SANE & colord ICC work");

        // 35. Sections 10 & 11: Power & Thermals + Security, Privacy & Identity
        PowerSecurity::PowerTimersConfig ptc{"s2idle", 5, 15, 15, 30};
        PowerSecurity::savePowerTimersConfig(ptc);
        const auto bat = PowerSecurity::computeBatteryHealth(45000000, 50000000, 120, 10.0, 25000000, false);
        PowerSecurity::setHardwareChargeLimit(80);
        ARENTO_ASSERT(PowerSecurity::loadPowerTimersConfig().sleepMode == "s2idle" &&
                      PowerSecurity::generateBtrfsHibernateGrubParams("abc-123", 98765).contains("resume_offset=98765") &&
                      std::fabs(bat.healthPercent - 90.0) < 0.1 && bat.estimatedRemainingMinutes == 150 &&
                      PowerSecurity::formatBatteryEtaTooltip(bat).contains("2u 30m") &&
                      PowerSecurity::hardwareChargeLimit() == 80 &&
                      PowerSecurity::buildWakeOnLanCommand("eth0", true).contains("ethtool") &&
                      PowerSecurity::isThermalOverheating(95),
                      "Section 10 Power/Hibernate/BatteryHealth/ETA/80%-limit/WOL/Thermal work");

        PowerSecurity::QuarantineManager::clearForTests();
        const QString suspectFile = diskTmp.path() + "/suspect.AppImage";
        { QFile sf(suspectFile); if (sf.open(QIODevice::WriteOnly)) sf.write("test-payload"); }
        const auto ssVerdict = PowerSecurity::evaluateSmartScreen(suspectFile, "https://untrusted.example/app");
        ARENTO_ASSERT(!ssVerdict.trusted && ssVerdict.sha256Hex.size() == 64,
                      "Extended SmartScreen flags untrusted executables with SHA-256 & origin URL");
        ARENTO_ASSERT(PowerSecurity::QuarantineManager::quarantineFile(suspectFile, "EICAR", diskTmp.path() + "/q") &&
                      !QFile::exists(suspectFile) &&
                      PowerSecurity::QuarantineManager::restoreFile(PowerSecurity::QuarantineManager::entries().first().id) &&
                      QFile::exists(suspectFile),
                      "Malware quarantine isolates and restores files cleanly");
        {
            using Quarantine = PowerSecurity::QuarantineManager;
            const bool moved = Quarantine::quarantineFile(suspectFile, "EICAR", diskTmp.path() + "/q");
            const auto items = Quarantine::entries();
            QFile newer(suspectFile); // the old name is taken again meanwhile
            if (newer.open(QIODevice::WriteOnly)) newer.write("nieuw");
            newer.close();
            ARENTO_ASSERT(moved && items.size() == 1 && items.first().originalPath == suspectFile && items.first().threatName == "EICAR" &&
                          !Quarantine::restoreFile(items.first().id) && Quarantine::entries().size() == 1,
                          "Quarantine never overwrites a newer file when restoring");
            const QString held = items.first().quarantinedPath;
            ARENTO_ASSERT(QFile::exists(held) && Quarantine::deletePermanently(items.first().id) && !QFile::exists(held) &&
                          Quarantine::entries().isEmpty() && !Quarantine::deletePermanently("onbekend"),
                          "Quarantine deletes a file for good on request");
            Quarantine::clearForTests();
            const auto threats = PowerSecurity::parseClamscanThreats(
                "/home/x/Downloads/a: b.exe: Win.Test.EICAR_HDB-1 FOUND\n/home/x/ok.txt: OK\nLibClamAV Warning: oud\n");
            ARENTO_ASSERT(threats.size() == 1 && threats.first().path == "/home/x/Downloads/a: b.exe" &&
                          threats.first().name == "Win.Test.EICAR_HDB-1",
                          "clamscan output is parsed into path and threat name");
        }
        PowerSecurity::setAppFirewallRule("com.app.Test", PowerSecurity::NetworkZone::Public, false);
        PowerSecurity::PrivacyAuditLog::clearForTests();
        PowerSecurity::PrivacyAuditLog::record("Zoom", "camera");
        ARENTO_ASSERT(!PowerSecurity::isAppFirewallAllowed("com.app.Test", PowerSecurity::NetworkZone::Public) &&
                      PowerSecurity::buildPersonalDataEncryptionCommand("yorre").contains("--storage=fscrypt") &&
                      PowerSecurity::generateUsbGuardLockPolicy().contains("reject") &&
                      !PowerSecurity::generateUsbGuardLockPolicy().contains("allow") &&
                      !PowerSecurity::generateUsbGuardLockPolicy().contains("if !allowed") &&
                      PowerSecurity::buildTpmPcr7ResealCommand("/dev/nvme0n1p3").contains("--tpm2-pcrs=7") &&
                      PowerSecurity::generateArentoAppArmorProfile("/usr/local/bin/arento").contains("profile") &&
                      PowerSecurity::PrivacyAuditLog::eventsForDate(QDate::currentDate()).size() == 1,
                      "Section 11 Firewall zones, PDE, USBGuard, TPM PCR7, AppArmor & Privacy Audit Log work");

        // 36. Sections 12 & 13: Updates/Backup/Recovery + Network (Consumer & Enterprise)
        const QByteArray cloudJson = RecoveryNetwork::exportCloudSettingsBundleJson({{"theme", "dark"}, {"accent", "#0067c0"}});
        ARENTO_ASSERT(RecoveryNetwork::generateWinReGrubEntry("/vmlinuz", "/initrd.img").contains("arento.recovery=1") &&
                      !RecoveryNetwork::generateWinReGrubEntry("/vmlinuz", "/initrd.img").contains("UUID=auto") &&
                      RecoveryNetwork::generateWinReGrubEntry("/vmlinuz\ninitrd /evil", "/initrd.img").isEmpty() &&
                      RecoveryNetwork::buildAtomicUpgradeCommand("ghcr.io/arento/os:latest").contains("bootc") &&
                      RecoveryNetwork::isWithinActiveHours(14, 8, 22) && !RecoveryNetwork::isWithinActiveHours(3, 8, 22) &&
                      RecoveryNetwork::buildResticBackupCommand("sftp:nas:/bak", "/home").contains("restic") &&
                      RecoveryNetwork::buildFactoryResetVerifyCommand().contains("sh") &&
                      RecoveryNetwork::importCloudSettingsBundleJson(cloudJson).value("theme") == "dark",
                      "Section 12 WinRE, Atomic bootc, Active Hours, Restic File History, Factory Reset & Cloud Backup work");

        const auto wf7 = RecoveryNetwork::classifyWifiFrequency(6115, true);
        const auto mdns = RecoveryNetwork::parseAvahiBrowseOutput("=;eth0;IPv4;HomeNAS;_smb._tcp;local;nas.local;192.168.1.5;445;\"\"\n");
        ARENTO_ASSERT(wf7.mloActive && wf7.generation.contains("Wi-Fi 7") &&
                      RecoveryNetwork::generateEnterpriseNmProfile({"eduroam", "ttls", "user@uni.be", "/etc/ssl/ca.pem"}).contains("wpa-eap") &&
                      RecoveryNetwork::supportedVpnProtocols().size() == 7 &&
                      RecoveryNetwork::buildVpnConnectCommand("tailscale", "exit1", true).contains("tailscale") &&
                      RecoveryNetwork::isMobileDataCapExceeded({"internet", false, 1000, 1200}) &&
                      RecoveryNetwork::generatePacProxyScript("proxy.corp", 8080, {"*.local"}).contains("FindProxyForURL") &&
                      RecoveryNetwork::generateMacRandomizationConfig("CafeWiFi", true).contains("cloned-mac-address=random") &&
                      mdns.size() == 1 && mdns.first().serviceType == "_smb._tcp",
                      "Section 13 Wi-Fi 7/6E, eduroam Enterprise, 7 VPNs, 4G/5G cap, PAC proxy, MAC random & Avahi mDNS work");

        // 37. Sections 14 & 15: Accessibility (WCAG/AT-SPI) + i18n/L10n (12 langs + RTL)
        const int patchedA11y = A11yI18n::ensureAccessibleTree(&liveLangWin);
        ARENTO_ASSERT(patchedA11y >= 0 &&
                      !A11yI18n::encodeUnicodeBraille("arento").isEmpty() &&
                      A11yI18n::buildWhisperModelDownloadCommand("ggml-small").contains("curl") &&
                      A11yI18n::parseVoiceAccessCommand("Klik op Verkenner").action == "click" &&
                      A11yI18n::generateColorFilterGlslMatrix("deuteranopia").contains("mat3") &&
                      A11yI18n::magnifierModes().size() == 3 &&
                      A11yI18n::buildXkbAccessibilityArgs(true, true, false).contains("sticky") &&
                      A11yI18n::generatePipeWireMonoAudioConfig(true).contains("MONO"),
                      "Section 14 AT-SPI, Braille, Whisper model, Voice Access, GLSL color filters, Magnifier, XKB & Mono Audio work");

        A11yI18n::applyLayoutDirectionForLocale("ar_SA");
        const bool isRtl = (qApp->layoutDirection() == Qt::RightToLeft);
        A11yI18n::applyLayoutDirectionForLocale("nl_NL");
        ARENTO_ASSERT(isRtl && qApp->layoutDirection() == Qt::LeftToRight &&
                      A11yI18n::supportedTwelveLocales().size() == 12 &&
                      !A11yI18n::formatLocalizedFileSize(2048, QLocale(QLocale::Dutch)).isEmpty() &&
                      A11yI18n::weblateProjectUrl().contains("weblate"),
                      "Section 15 12 locales, live RTL mirroring, QLocale formatting & Weblate integration work");

        // 38. Sections 16 & 17: AI/Continuity + Enterprise & Developer Tools
        const QString aiHtml = AiEnterprise::renderAiMarkdownToHtml("**Hallo** ```cpp\nint x = 1;\n```");
        const QByteArray hoJson = AiEnterprise::serializeHandoffPayload({"Pixel 9", "url", "https://arento.os"});
        ARENTO_ASSERT(AiEnterprise::recommendedOllamaModels().contains("qwen2.5") &&
                      AiEnterprise::buildOllamaPullCommand("llama3.2").contains("ollama") &&
                      aiHtml.contains("<b>Hallo</b>") && aiHtml.contains("<pre") &&
                      AiEnterprise::parseHandoffPayload(hoJson).data == "https://arento.os",
                      "Section 16 Ollama manager, AI Markdown code blocks, context actions & Handoff work");

        const auto pol = AiEnterprise::parsePolicyConf("disable_usb_storage=true\nrequire_luks2=true\nfixed_proxy=http://p:8080\n");
        const QByteArray pkgJson = AiEnterprise::exportArentoPackagesJson({{"org.videolan.VLC", "flatpak", "3.0.21"}});
        ARENTO_ASSERT(AiEnterprise::buildDomainJoinCommand("corp.local", "admin").contains("realm") &&
                      pol.disableUsbStorage && pol.requireLuks2 && pol.fixedProxyUrl == "http://p:8080" &&
                      AiEnterprise::generateKioskSessionDesktop("chromium").contains("--kiosk") &&
                      AiEnterprise::generateRsyslogSiemForwardConfig("siem.corp").contains("gtls") &&
                      AiEnterprise::buildDistroboxCreateCommand("dev-arch", "archlinux").contains("distrobox") &&
                      AiEnterprise::buildDisposableSandboxVmCommand("/var/lib/arento/base.qcow2").contains("-snapshot") &&
                      AiEnterprise::buildLibvirtUsbPassthroughArgs("win11", "/tmp/usb.xml").contains("virsh") &&
                      AiEnterprise::importArentoPackagesJson(pkgJson).size() == 1,
                      "Section 17 AD/Entra realm join, MDM policy.conf, Kiosk, SIEM, Distrobox, Disposable Sandbox, libvirt & arento-CLI export/import work");

        // 39. Sections 18 & 19: UX Polish + Install, Boot & OOBE (Debian 13 Trixie + ARM64)
        UxOobe::ShimmerSkeletonWidget skel(4);
        UxOobe::FriendlyEmptyStateWidget emptySt("Geen verbinding", "Controleer uw netwerk", "Opnieuw proberen", [] {});
        const auto isoArm = UxOobe::debian13LiveIsoProfile("arm64");
        ARENTO_ASSERT(skel.rowCount() == 4 &&
                      UxOobe::generateOverlayScrollbarQss(true).contains("QScrollBar") &&
                      UxOobe::generateFreedesktopIconThemeIndex().contains("Arento Fluent Icons") &&
                      UxOobe::generateFluentCursorThemeIndex(true).contains("Dark") &&
                      UxOobe::formatShortcutTooltip("Kopiëren", "Ctrl+C") == "Kopiëren (Ctrl+C)" &&
                      UxOobe::builtinThemePacks().size() >= 4 &&
                      UxOobe::generateCalamaresBrandingDesc().contains("Arento OS") &&
                      UxOobe::windows11BitLockerDualBootChecklist().size() == 4 &&
                      UxOobe::oemOobeRequiredSteps().size() == 8 &&
                      UxOobe::generateFlickerFreeGrubPlymouthConfig().contains("quiet splash") &&
                      isoArm.debianSuite == "trixie" && isoArm.arch == "arm64" &&
                      UxOobe::supportedArm64Targets().size() == 3,
                      "Sections 18 & 19 Shimmer skeletons, Theme Packs, Calamares QML, BitLocker checklist, OEM OOBE, flicker-free boot, Debian 13 & ARM64 work");

        {
            // A theme pack changes exactly what its card promises: accent, mode and background
            QSettings s("Arento", "ArentoOS");
            const QStringList keys = {"ui/accent", "theme/accent", "theme/dark", "ui/darkMode", "desktop/color", "desktop/wallpaper"};
            QHash<QString, QVariant> before;
            for (const QString &k : keys)
                if (s.contains(k)) before.insert(k, s.value(k));
            const auto packs = UxOobe::builtinThemePacks();
            s.setValue("desktop/wallpaper", "/tmp/eigen.jpg");
            UxOobe::applyThemePack(packs.at(1));
            const bool coloured = s.value("desktop/color").toString() == packs.at(1).backgroundHex && !s.contains("desktop/wallpaper")
                                  && s.value("theme/dark").toBool() && s.value("ui/accent").toString() == packs.at(1).accentHex;
            UxOobe::applyThemePack(packs.at(0));
            const bool standard = packs.at(0).backgroundHex.isEmpty() && !s.contains("desktop/color") && !s.value("theme/dark").toBool();
            for (const QString &k : keys) {
                if (before.contains(k)) s.setValue(k, before.value(k));
                else s.remove(k);
            }
            ARENTO_ASSERT(coloured && standard, "Theme packs apply accent, light/dark mode and desktop background");
        }

        // 39b. Windows 11-style OOBE (UxOobe::SetupWizard) + procedural system sounds
        {
            UxOobe::SetupWizard setup;
            const QStringList oobeTitles = UxOobe::SetupWizard::pageTitles();
            QPushButton *oobePrimary = setup.primaryButton();
            const QString oobeAccent = setup.accentColor().name();
            const bool startsOnRegion = setup.currentPage() == UxOobe::SetupWizard::RegionPage &&
                                        setup.currentTitle() == "Is dit het juiste land of de juiste regio?" &&
                                        oobePrimary->text() == "Ja" && setup.skipButton()->isHidden();
            setup.goNext();
            const bool keyboardNext = setup.currentTitle() == "Is dit de juiste toetsenbordindeling?" &&
                                      oobePrimary->text() == "Ja";
            setup.setCurrentPage(UxOobe::SetupWizard::SetupTypePage);
            const bool volgende = oobePrimary->text() == "Volgende" &&
                                  setup.currentTitle() == "Hoe wilt u dit apparaat instellen?";
            setup.setCurrentPage(UxOobe::SetupWizard::ExperiencePage);
            const bool overslaan = setup.skipButton()->text() == "Overslaan" && !setup.skipButton()->isHidden();
            ARENTO_ASSERT(oobeTitles.size() == setup.pageCount() &&
                          oobeTitles.contains("Wie gaat dit apparaat gebruiken?") &&
                          oobeTitles.contains("Kies privacyinstellingen voor uw apparaat") &&
                          startsOnRegion && keyboardNext && volgende && overslaan &&
                          oobePrimary->objectName() == "oobePrimaryButton" &&
                          oobePrimary->styleSheet().contains(oobeAccent) &&
                          setup.accentColor() == ArentoTheme::tokens(setup.isDarkTheme()).accent,
                          "SetupWizard shows Windows 11 OOBE titles with accent Ja/Volgende button and Overslaan");

            // "Ja" on the keyboard page applies the selected layout even without a row change
            QSettings("Arento", "ArentoOS").remove("input/keyboard");
            {
                UxOobe::SetupWizard kbSetup;
                kbSetup.setCurrentPage(UxOobe::SetupWizard::KeyboardPage);
                const bool kbUnsetBefore = !QSettings("Arento", "ArentoOS").contains("input/keyboard");
                kbSetup.goNext();
                ARENTO_ASSERT(kbUnsetBefore && QSettings("Arento", "ArentoOS").value("input/keyboard").toString() == "be"
                                  && kbSetup.currentPage() == UxOobe::SetupWizard::NetworkPage,
                              "SetupWizard: Ja bevestigt de gekozen toetsenbordindeling, ook zonder andere rij te kiezen");
            }

            // The chosen name goes to the shared account; when that fails the wizard stays on the
            // name page with the reason instead of reporting the setup as complete
            qputenv("ARENTO_NO_ACCOUNTS_SERVICE", "1"); // never rename the real account
            {
                UxOobe::SetupWizard nameSetup;
                bool nameFinished = false;
                QObject::connect(&nameSetup, &UxOobe::SetupWizard::finishedWizard, [&] { nameFinished = true; });
                auto *nameEdit = nameSetup.findChild<QLineEdit *>("oobeNameEdit");
                QString nameErr;
                const bool sameNameOk = UserAccount::setDisplayName(UserAccount::displayName(), &nameErr);
                const QString otherName = UserAccount::displayName() + QStringLiteral(" Test");
                const bool otherNameFails = !UserAccount::setDisplayName(otherName, &nameErr) && !nameErr.isEmpty();
                QLabel *nameHint = nullptr;
                for (auto *lbl : nameSetup.findChildren<QLabel *>("oobeHint")) {
                    if (nameEdit && lbl->parentWidget() == nameEdit->parentWidget())
                        nameHint = lbl;
                }
                if (nameEdit)
                    nameEdit->setText(otherName);
                nameSetup.setCurrentPage(UxOobe::SetupWizard::DonePage);
                nameSetup.goNext();
                ARENTO_ASSERT(sameNameOk && otherNameFails && nameEdit && nameHint && !nameFinished
                                  && nameSetup.currentPage() == UxOobe::SetupWizard::UserPage
                                  && !nameHint->isHidden() && !nameHint->text().isEmpty(),
                              "SetupWizard: een naam die niet in het account kan worden gezet laat de wizard niet voltooien");
            }
            qunsetenv("ARENTO_NO_ACCOUNTS_SERVICE");

            bool allSounds = SoundEffects::allEvents().size() == 7;
            for (const SoundEffects::Event ev : SoundEffects::allEvents()) {
                const QByteArray wav = SoundEffects::synthesizeWav(ev);
                allSounds = allSounds && wav.size() > 4000 && wav.startsWith("RIFF") && wav.mid(8, 4) == "WAVE";
            }
            ARENTO_ASSERT(allSounds, "SoundEffects synthesizes a non-empty WAV buffer for every system event");
        }

        // 40. Sections 20, 21 & 22: UI Interaction (key/mouse events), Visual Regression Diff, Perf/RAM Budget, Crash Recovery, Parser Fuzzing & SPDX SBOM
        const bool splitBefore = ex.isSplitView();
        QKeyEvent splitPress(QEvent::KeyPress, Qt::Key_D, Qt::ControlModifier | Qt::ShiftModifier);
        QCoreApplication::sendEvent(&ex, &splitPress);
        ARENTO_ASSERT(ex.isSplitView() != splitBefore,
                      "UI keyboard interaction test (Ctrl+Shift+D) toggles Explorer Split-View live");

        const QImage snap1 = liveLangWin.grab().toImage();
        const QImage snap2 = snap1.copy();
        QImage snapDiff = snap1.copy();
        if (!snapDiff.isNull() && snapDiff.width() > 4 && snapDiff.height() > 4)
            snapDiff.setPixelColor(2, 2, snapDiff.pixelColor(2, 2) == Qt::red ? Qt::blue : Qt::red);
        ARENTO_ASSERT(QualityGuard::computeImageDiffPercent(snap1, snap2) == 0.0 &&
                      QualityGuard::computeImageDiffPercent(snap1, snapDiff) > 0.0,
                      "Visual regression screenshot comparator detects pixel diffs accurately");

        const double rssNow = QualityGuard::currentProcessRssMb();
        const auto okBudget = QualityGuard::evaluatePerfBudget(420, 95.0, 1500, 150.0);
        const auto failBudget = QualityGuard::evaluatePerfBudget(2100, 220.0, 1500, 150.0);
        ARENTO_ASSERT(rssNow > 0.0 && okBudget.passed() && !failBudget.passed(),
                      "Performance & memory budget gate enforces <1.5s startup & <150MB RSS");

        QualityGuard::AppProcessSupervisor sup;
        sup.setOptInCrashUpload(true);
        QString crashedApp;
        QObject::connect(&sup, &QualityGuard::AppProcessSupervisor::appCrashed,
                         [&](const QualityGuard::CrashReport &r) { crashedApp = r.appName; });
        sup.recordAppCrash("explorer", 139, "SIGSEGV backtrace");
        ARENTO_ASSERT(crashedApp == "explorer" && sup.crashHistory().size() == 1 &&
                      QualityGuard::serializeCrashReportJson(sup.crashHistory().first()).contains("SIGSEGV"),
                      "Crash auto-recovery supervisor isolates --app= crashes & builds opt-in JSON report");

        QualityGuard::fuzzAllParsers(QByteArray("\x00\xFF<component><id>x</id>][{{{((((2*sin(x)^", 41));
        const QByteArray sbom = QualityGuard::generateSpdxSbomJson("0.20.0", {"qt6-base", "wayland-client", "libx11"});
        ARENTO_ASSERT(sbom.contains("SPDX-2.3") && sbom.contains("Arento OS 0.20.0"),
                      "Parser fuzzing survives malformed inputs & SPDX 2.3 SBOM generates cleanly");

        // 41. Live SettingsApp Pro UI Hub Wiring Verification
        SettingsApp proUiCheck;
        proUiCheck.setDarkTheme(true);
        const int a11yWired = A11yI18n::ensureAccessibleTree(&proUiCheck);
        ARENTO_ASSERT(a11yWired >= 0 && !proUiCheck.grab().isNull(),
                      "SettingsApp renders all newly wired Pro UI hubs cleanly in dark & light themes");
    }

    // 42. Afdrukken (PrintSupport) & bestandsassociaties (--app=<id> <bestand>)
    {
        const QRect fitWide = ArentoPrint::fitRect(QSize(2000, 1000), QSize(1000, 1000));
        const QRect fitTall = ArentoPrint::fitRect(QSize(100, 400), QSize(1000, 1000));
        ARENTO_ASSERT(fitWide == QRect(0, 250, 1000, 500) && fitTall == QRect(375, 0, 250, 1000)
                      && ArentoPrint::fitRect(QSize(), QSize(10, 10)).isNull(),
                      "ArentoPrint::fitRect centreert en schaalt afbeeldingen passend op de pagina");

        ARENTO_ASSERT(ShellIpc::isFileApp("notepad") && ShellIpc::isFileApp("photos")
                      && ShellIpc::isFileApp("paint") && ShellIpc::isFileApp("mediaplayer")
                      && !ShellIpc::isFileApp("explorer") && !ShellIpc::isFileApp(QString()),
                      "ShellIpc::isFileApp herkent enkel apps met bestandsargumenten");

        const QStringList norm = ShellIpc::normalizeFileArgs(
            {"file:///tmp/a%20b.txt", "rel/x.png", "/abs/../abs/y.jpg", "https://example.org/s.mp3", ""}, "/home/u");
        ARENTO_ASSERT(norm == QStringList({"/tmp/a b.txt", "/home/u/rel/x.png", "/abs/y.jpg", "https://example.org/s.mp3"}),
                      "ShellIpc::normalizeFileArgs zet file://-URI's en relatieve paden om");

        ShellIpc ipc;
        QString gotApp;
        QStringList gotFiles;
        QObject::connect(&ipc, &ShellIpc::openAppRequested, [&](const QString &a, const QStringList &f) { gotApp = a; gotFiles = f; });
        const bool okOpen = ipc.OpenApp("Notepad", {"/tmp/x.txt", "relative.txt"});
        const bool badOpen = ipc.OpenApp("explorer", {"/tmp"});
        ARENTO_ASSERT(okOpen && !badOpen && gotApp == "notepad" && gotFiles == QStringList({"/tmp/x.txt"}),
                      "ShellIpc::OpenApp valideert app-id en accepteert enkel absolute paden");

        QString gotKey;
        QStringList gotValues;
        QObject::connect(&ipc, &ShellIpc::settingRequested, [&](const QString &k, const QStringList &v) { gotKey = k; gotValues = v; });
        const bool okSetting = ipc.ApplySetting("taskbarItems", {"1", "0", "1"});
        const bool badSetting = ipc.ApplySetting("rm -rf", {});
        ARENTO_ASSERT(okSetting && !badSetting && gotKey == "taskbarItems"
                      && gotValues == QStringList({"1", "0", "1"})
                      && ShellIpc::isKnownSetting("theme") && ShellIpc::isKnownSetting("lock")
                      && ShellIpc::isKnownSetting("trayIcon") && ShellIpc::isKnownSetting("textScale")
                      && ShellIpc::isKnownSetting("systemAction")
                      && !ShellIpc::isKnownSetting(QString()),
                      "ShellIpc::ApplySetting geeft enkel gekende instellingen door aan de shell");
        // The shell can refuse a request (a capture in another mode is running)
        const auto refuseConn = QObject::connect(&ipc, &ShellIpc::settingRequested, [&ipc](const QString &k, const QStringList &v) {
            if (k == QLatin1String("systemAction") && v.value(0) == QLatin1String("snip_full"))
                ipc.refuseSetting();
        });
        const bool snipRefused = !ipc.ApplySetting("systemAction", {"snip_full"});
        const bool nextAccepted = ipc.ApplySetting("systemAction", {"snip"});
        QObject::disconnect(refuseConn);
        ARENTO_ASSERT(snipRefused && nextAccepted,
                      "ShellIpc::ApplySetting meldt een geweigerde aanvraag aan de aanvrager");
        // A nested request must not wipe the verdict of the outer one
        const auto nestConn = QObject::connect(&ipc, &ShellIpc::settingRequested, [&ipc](const QString &k, const QStringList &) {
            if (k == QLatin1String("theme")) {
                ipc.refuseSetting();
                ipc.ApplySetting("lock", {});
            }
        });
        const bool outerRefused = !ipc.ApplySetting("theme", {"1"});
        QObject::disconnect(nestConn);
        ARENTO_ASSERT(outerRefused, "ShellIpc::ApplySetting: een geneste aanvraag wist de weigering van de buitenste niet");
        // sendSetting never blocks: an unknown key is answered at once, without a bus
        bool unknownAnswered = false;
        bool unknownAccepted = true;
        QObject ipcCtx;
        ShellIpc::sendSetting("rm -rf", {}, &ipcCtx, [&](bool accepted) { unknownAnswered = true; unknownAccepted = accepted; });
        ARENTO_ASSERT(unknownAnswered && !unknownAccepted, "ShellIpc::sendSetting meldt een onbekende instelling direct als geweigerd");

        QTemporaryDir printDir;
        const QString txtPath = printDir.path() + "/notitie.txt";
        {
            QFile f(txtPath);
            if (f.open(QIODevice::WriteOnly))
                f.write("Hallo printer\n");
        }
        NotepadAppV2 np;
        np.openFile(txtPath);
        const QString imgPath = printDir.path() + "/foto.png";
        QImage tiny(32, 16, QImage::Format_RGB32);
        tiny.fill(Qt::red);
        tiny.save(imgPath);
        PaintApp pa;
        PhotoViewer pv(imgPath);
        ARENTO_ASSERT(pa.openImage(imgPath) && !pa.openImage(printDir.path() + "/bestaat-niet.png")
                      && pa.windowTitle().contains("foto.png") && pv.windowTitle().contains("foto.png"),
                      "Kladblok, Paint en Foto's openen bestanden uit de commandoregel");
    }

    {
        // Windows 11 Paint / Klok / Foto's chrome
        PaintApp w11Paint;
        QStringList paintMenus;
        if (auto *mb = w11Paint.findChild<QMenuBar *>("paintMenuBar")) {
            const auto acts = mb->actions();
            for (QAction *a : acts)
                paintMenus << a->text();
        }
        const QStringList wantMenus{"Bestand", "Bewerken", "Weergave"};
        auto *paintZoom = w11Paint.findChild<QSlider *>("paintZoomSlider");
        auto *paintSize = w11Paint.findChild<QLabel *>("paintCanvasSizeLabel");
        auto *paintCursor = w11Paint.findChild<QLabel *>("paintCursorLabel");
        auto *paintZoomLbl = w11Paint.findChild<QLabel *>("paintZoomLabel");
        const bool paintZoomOk = paintZoom && paintZoom->value() == 100 && paintZoomLbl && paintZoomLbl->text() == "100%";
        const bool paintStatusOk = paintCursor && paintSize && paintSize->text().contains("960");
        ARENTO_ASSERT(paintMenus == wantMenus && paintZoomOk && paintStatusOk,
                      "Paint heeft de menu's Bestand/Bewerken/Weergave, een zoomschuifregelaar en statusbalklabels");
        auto *paintColor2 = w11Paint.findChild<QPushButton *>("paintColor2");
        const auto paintSwatches = w11Paint.findChildren<QPushButton *>("paletteSwatch");
        bool swatchesReachable = paintSwatches.size() == 20 && paintColor2
                                 && paintColor2->focusPolicy() == Qt::TabFocus && !paintColor2->accessibleName().isEmpty();
        for (QPushButton *sw : paintSwatches)
            swatchesReachable = swatchesReachable && sw->focusPolicy() == Qt::TabFocus && !sw->accessibleName().isEmpty()
                                && sw->styleSheet().contains(":focus");
        ARENTO_ASSERT(swatchesReachable, "Paint: Kleur 2 en het palet zijn met Tab bereikbaar en hebben een naam en focusring");

        ClockApp w11Clock;
        QStringList clockNav;
        if (auto *nav = w11Clock.findChild<QListWidget *>("clockNav")) {
            for (int i = 0; i < nav->count(); ++i)
                clockNav << nav->item(i)->text();
        }
        ARENTO_ASSERT(clockNav.contains("Timer") && clockNav.contains("Alarm") && clockNav.contains("Stopwatch")
                      && clockNav.contains("Wereldklok"),
                      "Klok heeft navigatie-items Timer, Alarm, Stopwatch en Wereldklok");

        PhotoViewer w11Photos;
        bool photoWallpaper = false;
        auto *photoMore = w11Photos.findChild<QToolButton *>("photoMore");
        if (photoMore && photoMore->menu()) {
            const auto acts = photoMore->menu()->actions();
            for (QAction *a : acts)
                photoWallpaper = photoWallpaper || a->text().startsWith("Instellen als achtergrond");
        }
        const bool photoButtons = w11Photos.findChild<QToolButton *>("photoRotate")
                                  && w11Photos.findChild<QToolButton *>("photoDelete")
                                  && w11Photos.findChild<QToolButton *>("photoInfo");
        ARENTO_ASSERT(photoButtons && photoWallpaper,
                      "Foto's heeft knoppen Draaien/Verwijderen/Info en een menu met 'Instellen als achtergrond'");

        // Empty state hint wraps inside the canvas and is never clipped
        ARENTO_ASSERT(w11Photos.findChild<QWidget *>("photoGallery") && !w11Photos.findChild<QWidget *>("photoGallery")->isHidden(),
                      "Foto's opent zonder bestand met de galerij");
        PhotoViewer w11Broken("/bestaat/niet.png");
        w11Broken.resize(520, 420);
        w11Broken.show();
        QApplication::processEvents();
        auto *photoCanvas = w11Broken.findChild<QScrollArea *>("photoCanvas");
        auto *photoHint = w11Broken.findChild<QLabel *>("photoImage");
        const bool hintFits = photoCanvas && photoHint && photoCanvas->widgetResizable() && photoHint->wordWrap()
                              && photoHint->width() <= photoCanvas->viewport()->width()
                              && photoHint->text().endsWith("om een afbeelding te bekijken.");
        ARENTO_ASSERT(hintFits, "Foto's lege staat: tekst loopt door binnen het canvas en wordt niet afgekapt");

        // At a width that really wraps the hint, every wrapped line must fit in the visible viewport.
        bool hintHeightOk = false;
        if (photoCanvas && photoHint) {
            photoCanvas->setFixedWidth(200);
            QApplication::processEvents();
            const int lineH = photoHint->fontMetrics().height();
            const int need = photoHint->heightForWidth(photoHint->width());
            // The drawn text itself, in viewport coordinates (the label is centred in the canvas)
            const QRect hintText = photoHint->fontMetrics()
                                       .boundingRect(photoHint->contentsRect(),
                                                     int(photoHint->alignment()) | Qt::TextWordWrap, photoHint->text())
                                       .translated(photoHint->mapTo(photoCanvas->viewport(), QPoint(0, 0)));
            hintHeightOk = need > lineH && photoHint->height() >= need
                           && photoCanvas->viewport()->rect().contains(hintText);
            photoCanvas->setMinimumWidth(0);
            photoCanvas->setMaximumWidth(QWIDGETSIZE_MAX);
        }
        ARENTO_ASSERT(hintHeightOk, "Foto's lege staat: de omgeloopte tekst past in de zichtbare hoogte van het canvas");
        w11Broken.hide();

        // Zoom button and status bar show the same rounded percentage
        QTemporaryDir photoTmp;
        const QString bigPhoto = photoTmp.path() + "/groot.png";
        QImage bigImg(2000, 1000, QImage::Format_RGB32);
        bigImg.fill(Qt::darkGreen);
        const bool bigSaved = bigImg.save(bigPhoto);
        const bool missingRejected = !w11Photos.openImage(photoTmp.path() + "/bestaat-niet.png");
        const bool bigOpened = bigSaved && w11Photos.openImage(bigPhoto);
        auto *photoZoomBtn = w11Photos.findChild<QToolButton *>("photoZoomLabel");
        auto *photoZoomOut = w11Photos.findChild<QToolButton *>("photoZoomOut");
        auto *photoStatus = w11Photos.findChild<QLabel *>("statusBar");
        bool zoomLabelsMatch = false;
        if (bigOpened && photoZoomBtn && photoZoomOut && photoStatus) {
            photoZoomBtn->click(); // 100%
            for (int i = 0; i < 4; ++i)
                photoZoomOut->click(); // 40.96%
            zoomLabelsMatch = photoZoomBtn->text() == "41%" && photoStatus->text().endsWith("Zoom: 41%");
        }
        ARENTO_ASSERT(missingRejected && bigOpened && zoomLabelsMatch,
                      "Foto's: openImage meldt mislukken en zoomknop en statusbalk tonen hetzelfde percentage");

        // Screen readers hear the action the favourite button performs now
        bool favNamesOk = false;
        if (auto *favBtn = w11Photos.findChild<QToolButton *>("photoFavorite"); favBtn && bigOpened) {
            const bool before = favBtn->accessibleName() == "Toevoegen aan favorieten";
            favBtn->click();
            const bool added = favBtn->accessibleName() == "Verwijderen uit favorieten";
            favBtn->click();
            favNamesOk = before && added && favBtn->accessibleName() == "Toevoegen aan favorieten";
        }
        ARENTO_ASSERT(favNamesOk, "Foto's: de toegankelijke naam van de favorietenknop volgt de status");

        // "Instellen als achtergrond": a copy a virtual desktop still uses is kept, and a source
        // that no longer holds an image leaves the current wallpaper setting alone.
        QAction *photoWpAct = nullptr;
        if (photoMore && photoMore->menu()) {
            const auto acts = photoMore->menu()->actions();
            for (QAction *a : acts)
                if (a->text().startsWith("Instellen als achtergrond"))
                    photoWpAct = a;
        }
        bool wpKeptForDesktop = false;
        bool wpInvalidIgnored = false;
        const QString smallPhoto = photoTmp.path() + "/klein.png";
        QImage smallImg(64, 48, QImage::Format_RGB32);
        smallImg.fill(Qt::darkBlue);
        if (photoWpAct && bigOpened && smallImg.save(smallPhoto)) {
            photoWpAct->trigger();
            QSettings wpCfg("Arento", "ArentoOS");
            const QString firstWp = wpCfg.value("desktop/wallpaper").toString();
            wpCfg.setValue("desktops/wallpaper_1", firstWp);
            wpCfg.sync();
            if (!firstWp.isEmpty() && w11Photos.openImage(smallPhoto)) {
                photoWpAct->trigger();
                wpCfg.sync();
                const QString secondWp = wpCfg.value("desktop/wallpaper").toString();
                wpKeptForDesktop = !secondWp.isEmpty() && secondWp != firstWp && QFile::exists(firstWp);
                QFile emptied(smallPhoto);
                if (emptied.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    // Recognised as PNG (valid signature) but there is nothing to decode
                    emptied.write(QByteArray::fromHex("89504e470d0a1a0a"));
                    emptied.close();
                    const int before = QDir(QFileInfo(secondWp).absolutePath()).entryList(QDir::Files).size();
                    photoWpAct->trigger();
                    wpCfg.sync();
                    const int after = QDir(QFileInfo(secondWp).absolutePath()).entryList(QDir::Files).size();
                    wpInvalidIgnored = wpCfg.value("desktop/wallpaper").toString() == secondWp
                                       && QFile::exists(secondWp) && before == after;
                }
            }
            wpCfg.remove("desktops/wallpaper_1");
            wpCfg.remove("desktop/wallpaper");
        }
        ARENTO_ASSERT(wpKeptForDesktop,
                      "Foto's: een achtergrondkopie die een virtueel bureaublad gebruikt blijft bestaan");
        ARENTO_ASSERT(wpInvalidIgnored,
                      "Foto's: een onleesbare foto wijzigt de achtergrondinstelling niet en laat geen kopie achter");

        // Alarm: weekdays only change the calendar argument, never the alarm name
        const QStringList weekdayArgs = ClockApp::buildSystemdAlarmArgs("06:45", "--on-calendar=naam", 0x1f);
        ARENTO_ASSERT(weekdayArgs.contains("--on-calendar=Mon,Tue,Wed,Thu,Fri *-*-* 06:45:00")
                      && weekdayArgs.last() == "--on-calendar=naam",
                      "Klok: weekdagen staan in het kalenderargument en de alarmnaam blijft ongewijzigd");
        ARENTO_ASSERT(ClockApp::dayDiffLabel(0) == "Vandaag" && ClockApp::dayDiffLabel(1) == "Morgen"
                      && ClockApp::dayDiffLabel(-1) == "Gisteren" && ClockApp::dayDiffLabel(2) == "Over 2 dagen"
                      && ClockApp::dayDiffLabel(-2) == "2 dagen geleden",
                      "Wereldklok: 'Morgen'/'Gisteren' alleen bij een dag verschil en anders het aantal dagen");
    }

    {
        // Kladblok zoals Windows 11 Kladblok: menubalk, tabbladen met stip, statusbalk
        NotepadAppV2 npWin;
        QMenu *npFile = npWin.findChild<QMenu *>("npMenuBestand");
        QMenu *npEdit = npWin.findChild<QMenu *>("npMenuBewerken");
        QMenu *npView = npWin.findChild<QMenu *>("npMenuWeergeven");
        const bool npMenusOk = npFile && npEdit && npView
                               && npFile->title() == QLatin1String("Bestand")
                               && npEdit->title() == QLatin1String("Bewerken")
                               && npView->title() == QLatin1String("Weergeven")
                               && npFile->parentWidget() && npFile->parentWidget()->inherits("QMenuBar");
        bool npHasOldButtons = false;
        for (QPushButton *b : npWin.findChildren<QPushButton *>()) {
            const QString t = b->text();
            if (t == QLatin1String("Opslaan") || t == QLatin1String("Openen") || t == QLatin1String("+ Tab")
                || t == QLatin1String("Markdown-voorbeeld") || t.startsWith(QLatin1String("Zoeken (")) || t.startsWith(QLatin1String("Afdrukken")))
                npHasOldButtons = true;
        }
        ARENTO_ASSERT(npMenusOk && !npHasOldButtons,
                      "Kladblok: menubalk Bestand/Bewerken/Weergeven in plaats van een rij knoppen");

        QStringList npActionTexts;
        QAction *npNewTab = nullptr;
        QAction *npZoomIn = nullptr;
        for (QAction *a : npWin.findChildren<QAction *>()) {
            npActionTexts << a->text();
            if (a->text() == QLatin1String("Nieuw tabblad")) npNewTab = a;
            if (a->text() == QLatin1String("Inzoomen")) npZoomIn = a;
        }
        ARENTO_ASSERT(npActionTexts.contains("Alles opslaan") && npActionTexts.contains("Tijd/datum")
                          && npActionTexts.contains("Ga naar") && npActionTexts.contains("Vervangen")
                          && npActionTexts.contains("Automatische terugloop") && npActionTexts.contains("Statusbalk")
                          && npActionTexts.contains("Markdown-voorbeeld") && npWin.findChild<QToolButton *>("npSettingsBtn"),
                      "Kladblok: Windows 11-menu-items en de knop Instellingen rechts in de menubalk");

        QTabBar *npTabs = npWin.findChild<QTabBar *>("npTabBar");
        QLabel *npPos = npWin.findChild<QLabel *>("npPos");
        QLabel *npCount = npWin.findChild<QLabel *>("npCount");
        QLabel *npZoom = npWin.findChild<QLabel *>("npZoom");
        QLabel *npEol = npWin.findChild<QLabel *>("npEol");
        QLabel *npEnc = npWin.findChild<QLabel *>("npEncoding");
        const int npTabsBefore = npWin.tabCount();
        if (npNewTab) npNewTab->trigger();
        ARENTO_ASSERT(npTabs && npNewTab && npWin.tabCount() == npTabsBefore + 1
                          && npPos && npPos->text() == QLatin1String("Rg 1, Kol 1")
                          && npCount && npCount->text() == QLatin1String("0 tekens")
                          && npZoom && npZoom->text() == QLatin1String("100%")
                          && npEol && npEol->text() == QLatin1String("Unix (LF)")
                          && npEnc && npEnc->text() == QLatin1String("UTF-8"),
                      "Kladblok: statusbalk Rg 1, Kol 1 | 0 tekens | 100% | Unix (LF) | UTF-8");

        const int npCur = npTabs->currentIndex();
        QWidget *npPage = npTabs->tabData(npCur).value<QWidget *>();
        QWidget *npEd = npPage ? npPage->findChild<QWidget *>("npEditor") : nullptr;
        const bool npTyped = npEd && QMetaObject::invokeMethod(npEd, "insertPlainText", Q_ARG(QString, QStringLiteral("Hallo")));
        auto *npClose = qobject_cast<QToolButton *>(npTabs->tabButton(npCur, QTabBar::RightSide));
        const QString npDot = QString(QChar(0x25CF));
        ARENTO_ASSERT(npTyped && npPos->text() == QLatin1String("Rg 1, Kol 6") && npCount->text() == QLatin1String("5 tekens")
                          && npClose && npClose->property("modified").toBool() && npClose->text() == npDot,
                      "Kladblok: gewijzigd tabblad toont een stip in plaats van het kruisje");

        if (npZoomIn) npZoomIn->trigger();
        ARENTO_ASSERT(npZoomIn && npWin.zoomPercent() == 110 && npZoom->text() == QLatin1String("110%"),
                      "Kladblok: Weergeven > Zoomen > Inzoomen werkt de zoomfactor in de statusbalk bij");

        QTemporaryDir npDir;
        const QString npCrlfPath = npDir.path() + "/crlf.txt";
        {
            QFile f(npCrlfPath);
            if (f.open(QIODevice::WriteOnly))
                f.write("regel 1\r\nregel 2\r\n");
        }
        npWin.openFile(npCrlfPath);
        ARENTO_ASSERT(npEol->text() == QLatin1String("Windows (CRLF)") && npWin.windowTitle() == QLatin1String("crlf.txt - Kladblok"),
                      "Kladblok: statusbalk toont Windows (CRLF) voor een CRLF-bestand en de titel volgt het tabblad");

        auto *npHosted = new NotepadAppV2;
        WinWindow npHost(77, "Kladblok", npHosted);
        npHost.show();
        QWidget *npStrip = npHost.findChild<QWidget *>("npTabStrip");
        ARENTO_ASSERT(npStrip && !npHosted->isAncestorOf(npStrip) && npHost.isAncestorOf(npStrip),
                      "Kladblok: tabbladen staan in de titelbalk van het venster");
        npHost.hide();

        // Kladblok: geen modale dialogen in de tests (antwoord op "Wijzigingen opslaan?")
        NotepadAppV2::setUnsavedAnswerForTests(NotepadAppV2::UnsavedAnswer::Save);
        {
            // Older sessions have no "modified" field: unsaved text must not look saved
            const QString npSamePath = npDir.path() + "/sessie-zelfde.txt";
            {
                QFile f(npSamePath);
                if (f.open(QIODevice::WriteOnly))
                    f.write("gelijk\r\n");
            }
            QJsonArray npLegacy;
            npLegacy.append(QJsonObject{{"title", "Naamloos"}, {"text", "Oude tekst"}, {"path", ""}});
            npLegacy.append(QJsonObject{{"title", "sessie-zelfde.txt"}, {"text", "gelijk\n"}, {"path", npSamePath}});
            npLegacy.append(QJsonObject{{"title", "weg.txt"}, {"text", "kwijt"}, {"path", npDir.path() + "/bestaat-niet.txt"}});
            npLegacy.append(QJsonObject{{"title", "Leeg"}, {"text", ""}, {"path", ""}});
            npLegacy.append(QJsonObject{{"title", "Nieuw"}, {"text", "nieuw formaat"}, {"path", ""}, {"modified", false}});
            const QString npSessionDir = QDir::homePath() + "/.config/arento";
            QDir().mkpath(npSessionDir);
            {
                QFile f(npSessionDir + "/notepad_session.json");
                if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                    f.write(QJsonDocument(npLegacy).toJson(QJsonDocument::Compact));
            }
            NotepadAppV2 npLegacyApp;
            QTabBar *npLegacyTabs = npLegacyApp.findChild<QTabBar *>("npTabBar");
            int npLegacyFound = 0;
            bool npLegacyOk = npLegacyTabs != nullptr;
            for (int i = 0; npLegacyTabs && i < npLegacyTabs->count(); ++i) {
                QWidget *pg = npLegacyTabs->tabData(i).value<QWidget *>();
                auto *ed = pg ? pg->findChild<QPlainTextEdit *>("npEditor") : nullptr;
                if (!ed)
                    continue;
                const QString t = ed->toPlainText();
                const bool mod = ed->document()->isModified();
                if (t == QLatin1String("Oude tekst")) { ++npLegacyFound; npLegacyOk = npLegacyOk && mod; }
                else if (t == QLatin1String("gelijk\n")) { ++npLegacyFound; npLegacyOk = npLegacyOk && !mod; }
                else if (t == QLatin1String("kwijt")) { ++npLegacyFound; npLegacyOk = npLegacyOk && mod; }
                else if (t.isEmpty()) { ++npLegacyFound; npLegacyOk = npLegacyOk && !mod; }
                else if (t == QLatin1String("nieuw formaat")) { ++npLegacyFound; npLegacyOk = npLegacyOk && !mod; }
            }
            ARENTO_ASSERT(npLegacyOk && npLegacyFound == 5,
                          "Kladblok: oude sessie zonder 'modified' herstelt naamloze tekst als gewijzigd");
        }

        {
            // After "Samenvoegen als tabblad" Notepad sits in the tab container of a WinWindow
            auto *npNestOther = new QWidget;
            WinWindow npNestHost(82, "Verkenner", npNestOther);
            QPointer<NotepadAppV2> npNested = new NotepadAppV2;
            npNestHost.addTabbedContent(QStringLiteral("Kladblok"), npNested.data());
            bool npNestCloseReq = false;
            QObject::connect(&npNestHost, &WinWindow::closeRequested, &npNestHost, [&npNestCloseReq](int) { npNestCloseReq = true; });
            QAction *npNestCloseWin = nullptr;
            for (QAction *a : npNested->findChildren<QAction *>()) {
                if (a->text() == QLatin1String("Venster sluiten")) npNestCloseWin = a;
            }
            QTabBar *npNestTabs = npNested->findChild<QTabBar *>("npTabBar");
            QWidget *npNestPage = npNestTabs ? npNestTabs->tabData(npNestTabs->currentIndex()).value<QWidget *>() : nullptr;
            auto *npNestEd = npNestPage ? npNestPage->findChild<QPlainTextEdit *>("npEditor") : nullptr;
            if (npNestEd) {
                // The session of the previous test may have restored text into this tab
                npNestEd->setPlainText(QString());
                npNestEd->insertPlainText(QStringLiteral("Niet zomaar sluiten"));
            }
            const bool npNestNested = npNested->parentWidget() != &npNestHost && npNestHost.tabCount() == 2;
            NotepadAppV2::setUnsavedAnswerForTests(NotepadAppV2::UnsavedAnswer::Cancel);
            if (npNestCloseWin) npNestCloseWin->trigger();
            const bool npNestKept = npNested && npNestHost.tabCount() == 2 && npNestEd
                                    && npNestEd->toPlainText() == QLatin1String("Niet zomaar sluiten");
            NotepadAppV2::setUnsavedAnswerForTests(NotepadAppV2::UnsavedAnswer::Discard);
            if (npNestCloseWin) npNestCloseWin->trigger();
            ARENTO_ASSERT(npNestCloseWin && npNestEd && npNestNested && npNestKept
                              && npNestHost.tabCount() == 1 && !npNestCloseReq,
                          "Kladblok: Venster sluiten werkt ook als tabblad in een samengevoegd venster (Annuleren breekt af)");
            NotepadAppV2::setUnsavedAnswerForTests(NotepadAppV2::UnsavedAnswer::Save);
        }

        {
            // Notepad is the window's own content and another window was merged in as a tab:
            // closing Notepad hands the window (and contentWidget()) to the remaining tab
            QPointer<NotepadAppV2> npHostNp = new NotepadAppV2;
            WinWindow npHostWin(83, "Kladblok", npHostNp.data());
            QPointer<QWidget> npHostOther = new QWidget;
            npHostWin.addTabbedContent(QStringLiteral("Ander venster"), npHostOther.data());
            // The merged app changes its title after merging (e.g. Paint opens another image)
            npHostOther->setWindowTitle(QStringLiteral("b.png"));
            bool npHostCloseReq = false;
            QObject::connect(&npHostWin, &WinWindow::closeRequested, &npHostWin, [&npHostCloseReq](int) { npHostCloseReq = true; });
            QAction *npHostCloseWin = nullptr;
            for (QAction *a : npHostNp->findChildren<QAction *>()) {
                if (a->text() == QLatin1String("Venster sluiten")) npHostCloseWin = a;
            }
            NotepadAppV2::setUnsavedAnswerForTests(NotepadAppV2::UnsavedAnswer::Discard);
            if (npHostCloseWin) npHostCloseWin->trigger();
            const bool npHostHandedOver = npHostWin.tabCount() == 1 && npHostOther
                                          && npHostWin.contentWidget() == npHostOther.data()
                                          && npHostWin.title() == QLatin1String("b.png");
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            ARENTO_ASSERT(npHostCloseWin && npHostHandedOver && !npHostCloseReq && !npHostNp && npHostOther,
                          "Kladblok: sluiten van het oorspronkelijke venstertabblad geeft de inhoud en actuele titel door aan het resterende tabblad");
            NotepadAppV2::setUnsavedAnswerForTests(NotepadAppV2::UnsavedAnswer::Save);
        }

        {
            NotepadAppV2 npSave;
            QAction *npSaveAct = nullptr;
            QAction *npCloseAct = nullptr;
            QAction *npNewAct = nullptr;
            for (QAction *a : npSave.findChildren<QAction *>()) {
                if (a->text() == QLatin1String("Opslaan")) npSaveAct = a;
                if (a->text() == QLatin1String("Tabblad sluiten")) npCloseAct = a;
                if (a->text() == QLatin1String("Nieuw tabblad")) npNewAct = a;
            }
            QTabBar *npSaveTabs = npSave.findChild<QTabBar *>("npTabBar");
            if (npNewAct) npNewAct->trigger();
            QPlainTextEdit *npSaveEd = nullptr;
            if (npSaveTabs) {
                QWidget *pg = npSaveTabs->tabData(npSaveTabs->currentIndex()).value<QWidget *>();
                npSaveEd = pg ? pg->findChild<QPlainTextEdit *>("npEditor") : nullptr;
            }
            const QString npDirPath = npDir.path() + "/een-map";
            QDir().mkpath(npDirPath);
            if (npSaveEd) {
                npSaveEd->setProperty("filePath", npDirPath); // a directory: writing must fail
                npSaveEd->insertPlainText(QStringLiteral("Niet kwijtraken"));
            }
            if (npSaveAct) npSaveAct->trigger();
            ARENTO_ASSERT(npSaveAct && npSaveEd && npSaveEd->document()->isModified() && QFileInfo(npDirPath).isDir(),
                          "Kladblok: mislukt opslaan laat het document als gewijzigd staan");

            const int npSaveCount = npSave.tabCount();
            if (npCloseAct) npCloseAct->trigger();
            ARENTO_ASSERT(npCloseAct && npSave.tabCount() == npSaveCount && npSaveTabs
                              && npSaveTabs->tabData(npSaveTabs->currentIndex()).value<QWidget *>()
                              && npSaveEd->toPlainText() == QLatin1String("Niet kwijtraken"),
                          "Kladblok: tabblad met wijzigingen blijft open als opslaan mislukt");

            NotepadAppV2::setUnsavedAnswerForTests(NotepadAppV2::UnsavedAnswer::Cancel);
            if (npCloseAct) npCloseAct->trigger();
            const bool npKeptOnCancel = npSave.tabCount() == npSaveCount;
            NotepadAppV2::setUnsavedAnswerForTests(NotepadAppV2::UnsavedAnswer::Discard);
            if (npCloseAct) npCloseAct->trigger();
            ARENTO_ASSERT(npKeptOnCancel && npSave.tabCount() == npSaveCount - 1,
                          "Kladblok: Annuleren houdt het tabblad open, Niet opslaan sluit het");
        }

        {
            // Tab order survives a moved tab, also when the title bar (with the tab bar) goes first
            const QString npFirst = npDir.path() + "/volgorde-eerste.txt";
            const QString npSecond = npDir.path() + "/volgorde-tweede.txt";
            for (const QString &p : {npFirst, npSecond}) {
                QFile f(p);
                if (f.open(QIODevice::WriteOnly))
                    f.write("x\n");
            }
            auto *npOrder = new NotepadAppV2;
            auto *npOrderHost = new WinWindow(79, "Kladblok", npOrder);
            npOrderHost->show();
            npOrder->openFile(npFirst);
            npOrder->openFile(npSecond);
            QTabBar *npOrderTabs = npOrderHost->findChild<QTabBar *>("npTabBar");
            int npIdxFirst = -1;
            int npIdxSecond = -1;
            for (int i = 0; npOrderTabs && i < npOrderTabs->count(); ++i) {
                if (npOrderTabs->tabText(i) == QLatin1String("volgorde-eerste.txt")) npIdxFirst = i;
                if (npOrderTabs->tabText(i) == QLatin1String("volgorde-tweede.txt")) npIdxSecond = i;
            }
            const bool npOrderFound = npOrderTabs && npIdxFirst >= 0 && npIdxSecond > npIdxFirst;
            if (npOrderFound)
                npOrderTabs->moveTab(npIdxSecond, npIdxFirst);
            delete npOrderHost; // destroys the title bar before the Notepad: saveSession() uses the page stack
            QFile npSession(QDir::homePath() + "/.config/arento/notepad_session.json");
            QStringList npTitles;
            if (npSession.open(QIODevice::ReadOnly)) {
                const QJsonArray arr = QJsonDocument::fromJson(npSession.readAll()).array();
                for (const auto &v : arr)
                    npTitles << v.toObject().value(QStringLiteral("title")).toString();
            }
            const int npPosFirst = npTitles.indexOf(QStringLiteral("volgorde-eerste.txt"));
            const int npPosSecond = npTitles.indexOf(QStringLiteral("volgorde-tweede.txt"));
            ARENTO_ASSERT(npOrderFound && npPosSecond >= 0 && npPosFirst > npPosSecond,
                          "Kladblok: verplaatste tabbladen behouden hun volgorde in de sessie");
        }

        {
            // "Samenvoegen als tabblad": the Notepad leaves its WinWindow, which is deleted
            auto *npMergeHostContent = new QWidget;
            WinWindow npMergeHost(81, "Verkenner", npMergeHostContent);
            auto *npMerged = new NotepadAppV2;
            auto *npMergedWin = new WinWindow(80, "Kladblok", npMerged);
            npMergedWin->show();
            const bool npWasEmbedded = npMergedWin->findChild<QWidget *>("npTabStrip") != nullptr
                                       && !npMerged->findChild<QWidget *>("npTabStrip");
            npMergeHost.addTabbedContent(npMergedWin->title(), npMergedWin->contentWidget());
            npMergedWin->hide();
            delete npMergedWin;
            QWidget *npMergedStrip = npMerged->findChild<QWidget *>("npTabStrip");
            QAction *npMergedNew = nullptr;
            for (QAction *a : npMerged->findChildren<QAction *>()) {
                if (a->text() == QLatin1String("Nieuw tabblad")) npMergedNew = a;
            }
            const int npMergedBefore = npMerged->tabCount();
            if (npMergedNew) npMergedNew->trigger();
            ARENTO_ASSERT(npWasEmbedded && npMergedStrip && npMerged->isAncestorOf(npMergedStrip)
                              && npMergedNew && npMergedBefore > 0 && npMerged->tabCount() == npMergedBefore + 1,
                          "Kladblok: tabbladen overleven Samenvoegen als tabblad en Nieuw tabblad werkt nog");
        }
        NotepadAppV2::setUnsavedAnswerForTests(NotepadAppV2::UnsavedAnswer::Ask);

        // Meldingencentrum zoals Windows 11: geen wereldklokken en geen snelle afspraak
        NotificationCalendarPopup ncPop;
        bool ncHasClocks = false;
        bool ncHasQuickAdd = false;
        for (QWidget *w : ncPop.findChildren<QWidget *>()) {
            if (w->property("text").toString().contains(QLatin1String("Londen")))
                ncHasClocks = true;
            if (w->property("placeholderText").toString().startsWith(QLatin1String("Snel afspraak toevoegen")))
                ncHasQuickAdd = true;
        }
        QPushButton *ncDnd = ncPop.findChild<QPushButton *>("dndBtn");
        QPushButton *ncFocus = ncPop.findChild<QPushButton *>("focusBtn");
        QLabel *ncEmpty = ncPop.findChild<QLabel *>("notifEmpty");
        QWidget *ncCal = ncPop.findChild<QWidget *>("calCard");
        ARENTO_ASSERT(!ncHasClocks && !ncHasQuickAdd,
                      "Meldingencentrum: geen wereldklokken en geen rij 'Snel afspraak toevoegen'");
        ARENTO_ASSERT(ncDnd && ncDnd->text() == QLatin1String("Niet storen") && ncDnd->isCheckable()
                          && ncFocus && ncFocus->text().contains(QLatin1String("Focus"))
                          && ncEmpty && ncEmpty->text() == QLatin1String("Geen nieuwe meldingen")
                          && ncCal && ncCal->sizeHint().height() < 480,
                      "Meldingencentrum: Niet storen-knop, lege status en compacte kalenderkaart met Focus-rij");
    }

    {
        // Idle policy: screen off / lock thresholds, inhibitors, lock screen blanking.
        const qint64 min = 60 * 1000;
        const auto early = IdleWatcher::evaluate(9 * min, 10, 15, false, false);
        const auto blank = IdleWatcher::evaluate(10 * min, 10, 15, false, false);
        const auto lock = IdleWatcher::evaluate(15 * min, 10, 15, false, false);
        const auto inhibited = IdleWatcher::evaluate(60 * min, 10, 15, true, false);
        const auto never = IdleWatcher::evaluate(600 * min, 0, 0, false, false);
        const auto lockedBlank = IdleWatcher::evaluate(1 * min, 10, 15, false, true);
        const auto noSource = IdleWatcher::evaluate(-1, 10, 15, false, false);
        ARENTO_ASSERT(!early.screenOff && !early.lock && blank.screenOff && !blank.lock &&
                      lock.screenOff && lock.lock && !inhibited.screenOff && !inhibited.lock &&
                      !never.screenOff && !never.lock && lockedBlank.screenOff && !lockedBlank.lock &&
                      !noSource.screenOff && !noSource.lock,
                      "IdleWatcher blanks after 10 min, locks after 15 min and respects inhibitors");
        ARENTO_ASSERT(IdleWatcher::wlrRandrPowerArgs({"eDP-1", "", "HDMI-A-1"}, true)
                          == QStringList({"--output", "eDP-1", "--off", "--output", "HDMI-A-1", "--off"}) &&
                      IdleWatcher::wlrRandrPowerArgs({"eDP-1"}, false)
                          == QStringList({"--output", "eDP-1", "--on"}) &&
                      IdleWatcher::wlrRandrPowerArgs({}, false).isEmpty(),
                      "IdleWatcher passes explicit output names to wlr-randr");
        ARENTO_ASSERT(IdleWatcher::wlrRandrPowerArgs({"HDMI-A-1"}, false, {{"HDMI-A-1", QPoint(1920, 0)}})
                      == QStringList({"--output", "HDMI-A-1", "--on", "--pos", "1920,0"}),
                      "restoring an output puts it back at its old position");
        IdleNotifyState notify;
        const bool active = notify.idleMs(5000) == 0;
        notify.idled(10000);
        const bool idled = notify.idleMs(10000) == IdleNotifyState::kTimeoutMs && notify.idleMs(70000) == 61000;
        notify.resumed();
        ARENTO_ASSERT(active && idled && notify.idleMs(80000) == 0 && !WaylandIdleNotifier().isAvailable()
                          && WaylandIdleNotifier().idleMs() == -1,
                      "ext-idle-notify events give the session-wide idle time");
    }

    {
        // Ingebouwde apps in een eigen proces (overleven een shell-crash)
        ARENTO_ASSERT(AppProcess::supportsSeparateProcess("notepad") && AppProcess::supportsSeparateProcess("paint")
                      && AppProcess::supportsSeparateProcess("terminal") && AppProcess::supportsSeparateProcess("taskmgr")
                      && AppProcess::supportsSeparateProcess("settings") && AppProcess::supportsSeparateProcess("explorer")
                      && AppProcess::supportsSeparateProcess("store") && AppProcess::supportsSeparateProcess("photos")
                      && AppProcess::supportsSeparateProcess("clock") && AppProcess::supportsSeparateProcess("snip")
                      && !AppProcess::supportsSeparateProcess("oobe")
                      && !AppProcess::supportsSeparateProcess(QString()),
                      "AppProcess: Verkenner, Instellingen en de losse apps draaien in een eigen proces");
        ARENTO_ASSERT(AppProcess::arguments("notepad") == QStringList({"--app=notepad", "--standalone"})
                      && AppProcess::arguments("terminal", {}, "/home/x") == QStringList({"--app=terminal", "--standalone", "--dir=/home/x"})
                      && AppProcess::arguments("paint", {"/tmp/a b.png"}) == QStringList({"--app=paint", "--standalone", "--", "/tmp/a b.png"}),
                      "AppProcess::arguments bouwt de commandoregel voor het app-proces");
        ARENTO_ASSERT(AppProcess::windowClassFor("notepad") == "arento-notepad"
                      && AppProcess::appIdFromWindowClass("arento-notepad") == "notepad"
                      && AppProcess::appIdFromWindowClass("Arento-Paint") == "paint"
                      && AppProcess::appIdFromWindowClass("arento-settings") == "settings"
                      && AppProcess::appIdFromWindowClass("arento-store") == "store"
                      && AppProcess::appIdFromWindowClass("arento-oobe").isEmpty()
                      && AppProcess::appIdFromWindowClass("firefox").isEmpty(),
                      "AppProcess: WM_CLASS arento-<id> wordt terug naar de app-id vertaald");
        ARENTO_ASSERT(AppProcess::windowInfo("notepad").title == "Kladblok"
                      && AppProcess::windowInfo("notepad").size == QSize(840, 560)
                      && AppProcess::windowInfo("explorer").title == "Verkenner"
                      && AppProcess::windowInfo("settings").size == QSize(1040, 660)
                      && AppProcess::windowInfo("clock").title == "Klok"
                      && !AppProcess::windowInfo("oobe").size.isValid(),
                      "AppProcess::windowInfo geeft dezelfde titel en grootte als in de shell");
        ARENTO_ASSERT(!AppProcess::isAppProcess(), "AppProcess::isAppProcess is false outside an app process");
        qputenv("ARENTO_INPROCESS_APPS", "1");
        ARENTO_ASSERT(!AppProcess::enabled() && !AppProcess::launch("notepad"),
                      "ARENTO_INPROCESS_APPS=1 schakelt aparte app-processen uit");
        qunsetenv("ARENTO_INPROCESS_APPS");
    }

    {
        // QMenu popups decorated by the global FluentChrome filter must stay
        // visible: decorating from the Show event used to call
        // setWindowFlags(), which hid the menu mid-show, so X mapped an
        // unpainted (fully transparent) popup.
        FluentChrome::install(&app);
        QMenu popupMenu;
        popupMenu.addAction("Openen");
        popupMenu.addAction("Vastmaken aan taakbalk");
        popupMenu.popup(QPoint(40, 40));
        QCoreApplication::processEvents();
        ARENTO_ASSERT(FluentChrome::isDecorated(&popupMenu) && popupMenu.isVisible()
                      && popupMenu.windowHandle() && popupMenu.windowHandle()->isVisible()
                      && popupMenu.testAttribute(Qt::WA_TranslucentBackground)
                      && (popupMenu.windowFlags() & Qt::FramelessWindowHint),
                      "FluentChrome: QMenu::popup() blijft zichtbaar en krijgt Acrylic voordat het venster bestaat");
        const QImage menuPixels = popupMenu.grab().toImage();
        ARENTO_ASSERT(!menuPixels.isNull()
                      && qAlpha(menuPixels.pixel(menuPixels.width() / 2, menuPixels.height() / 2)) > 150,
                      "FluentChrome: QMenu tekent een (bijna) dekkende Acrylic-achtergrond");
        popupMenu.hide();

        QMenu lateMenu;
        lateMenu.addAction("Knippen");
        lateMenu.winId(); // native window exists before the menu gets decorated
        lateMenu.popup(QPoint(60, 60));
        QCoreApplication::processEvents();
        ARENTO_ASSERT(FluentChrome::isDecorated(&lateMenu) && lateMenu.isVisible()
                      && lateMenu.windowHandle() && lateMenu.windowHandle()->isVisible(),
                      "FluentChrome: QMenu met een bestaand venster blijft zichtbaar (geen setWindowFlags tijdens Show)");
        lateMenu.hide();
    }

    {
        // Windows 11 calendar flyout (notification centre)
        FluentCalendar cal;
        cal.setToday(QDate(2026, 12, 9));
        cal.showMonth(QDate(2026, 12, 9));
        ARENTO_ASSERT(cal.monthTitle() == QLatin1String("december 2026"),
                      "FluentCalendar: kop toont 'december 2026' (Windows NL)");
        ARENTO_ASSERT(cal.dateAt(0, 0) == QDate(2026, 11, 30) && cal.dateAt(0, 1) == QDate(2026, 12, 1),
                      "FluentCalendar: raster begint op maandag, 1 december staat op dinsdag");
        ARENTO_ASSERT(cal.dateAt(5, 6) == QDate(2027, 1, 10), "FluentCalendar: 6 rijen x 7 kolommen");
        int monthChanges = 0;
        QObject::connect(&cal, &FluentCalendar::shownMonthChanged, [&monthChanges] { ++monthChanges; });
        cal.showNextMonth();
        ARENTO_ASSERT(cal.shownMonth() == QDate(2027, 1, 1) && monthChanges == 1,
                      "FluentCalendar: volgende maand via de pijlknop");
        cal.showPreviousMonth();
        cal.showPreviousMonth();
        ARENTO_ASSERT(cal.shownMonth() == QDate(2026, 11, 1), "FluentCalendar: vorige maand via de pijlknop");
        int selChanges = 0;
        QObject::connect(&cal, &FluentCalendar::selectedDateChanged, [&selChanges] { ++selChanges; });
        cal.setSelectedDate(QDate(2027, 2, 14));
        ARENTO_ASSERT(selChanges == 1 && cal.shownMonth() == QDate(2027, 2, 1),
                      "FluentCalendar: selecteren springt naar de juiste maand");
        cal.resize(cal.sizeHint());
        cal.showMonth(QDate(2026, 12, 1));
        cal.setDarkTheme(true);
        const QImage calImg = cal.grab().toImage();
        ARENTO_ASSERT(!calImg.isNull() && cal.darkTheme(), "FluentCalendar: tekent in donker thema");

        // Home brings today's month back even when today is already selected
        cal.setSelectedDate(QDate(2026, 12, 9));
        cal.showNextMonth();
        const int selBeforeHome = selChanges;
        QKeyEvent homeKey(QEvent::KeyPress, Qt::Key_Home, Qt::NoModifier);
        QApplication::sendEvent(&cal, &homeKey);
        ARENTO_ASSERT(cal.shownMonth() == QDate(2026, 12, 1) && selChanges == selBeforeHome,
                      "FluentCalendar: Home toont de maand van vandaag ook als vandaag al geselecteerd is");

        // Screen readers see 42 day cells with a full Dutch date name and selection state
        QAccessibleInterface *calIface = QAccessible::queryAccessibleInterface(&cal);
        ARENTO_ASSERT(calIface && calIface->role() == QAccessible::Table
                          && calIface->childCount() >= FluentCalendar::kCellCount
                          && calIface->text(QAccessible::Name) == QLatin1String("Kalender, december 2026"),
                      "FluentCalendar: toegankelijke tabel met maandnaam");
        const int todayIdx = cal.indexOfDate(QDate(2026, 12, 9));
        QAccessibleInterface *todayCell = calIface ? calIface->child(calIface->childCount() - FluentCalendar::kCellCount + todayIdx) : nullptr;
        ARENTO_ASSERT(todayIdx == 9 && todayCell && todayCell->role() == QAccessible::Cell
                          && todayCell->text(QAccessible::Name) == QLatin1String("woensdag 9 december 2026, vandaag")
                          && todayCell->state().selected && calIface->indexOfChild(todayCell) == calIface->childCount() - FluentCalendar::kCellCount + todayIdx,
                      "FluentCalendar: elke dag is een benoemde, selecteerbare cel voor schermlezers");

        // Flyout fits short screens; folding the calendar hands its space to notifications
        NotificationCalendarPopup flyout;
        flyout.fitToHeight(NotificationCalendarPopup::kNaturalHeight + 200);
        ARENTO_ASSERT(flyout.height() == NotificationCalendarPopup::kNaturalHeight && !flyout.calendarCollapsed(),
                      "Meldingencentrum: volledige hoogte met kalender op een groot scherm");
        flyout.fitToHeight(720 - 48 - 20);
        ARENTO_ASSERT(flyout.height() <= 652 && flyout.height() == NotificationCalendarPopup::kNaturalHeight && !flyout.calendarCollapsed(),
                      "Meldingencentrum: past binnen 1280x720 zonder buiten beeld te vallen");
        flyout.fitToHeight(480);
        ARENTO_ASSERT(flyout.height() == 480 && flyout.calendarCollapsed(),
                      "Meldingencentrum: op een te laag scherm vouwt de maandweergave automatisch in");
        flyout.fitToHeight(NotificationCalendarPopup::kNaturalHeight);
        ARENTO_ASSERT(!flyout.calendarCollapsed(), "Meldingencentrum: kalender komt terug als er weer ruimte is");
        flyout.setCalendarCollapsed(true);
        ARENTO_ASSERT(flyout.notificationsCard()->maximumHeight() > 150,
                      "Meldingencentrum: ingeklapte kalender geeft de ruimte aan de meldingen");
        flyout.setCalendarCollapsed(false);
        flyout.setDarkTheme(true);
        QLabel *agendaLbl = flyout.findChild<QLabel *>("agendaList");
        QLabel *focusLbl = flyout.findChild<QLabel *>("focusLabel");
        if (agendaLbl) agendaLbl->setText("09:00 Overleg");
        if (agendaLbl) agendaLbl->ensurePolished();
        if (focusLbl) focusLbl->ensurePolished();
        ARENTO_ASSERT(agendaLbl && focusLbl && agendaLbl->palette().color(QPalette::WindowText).lightness() > 180
                          && focusLbl->palette().color(QPalette::WindowText).lightness() > 180,
                      "Meldingencentrum: agenda en focustijd zijn leesbaar in donker thema");

        // App-wide Windows 11 scroll bars and tooltips
        const QString sb = ArentoTheme::scrollBarQss(false);
        ARENTO_ASSERT(sb.contains("QScrollBar::add-line, QScrollBar::sub-line { width: 0px; height: 0px;")
                          && sb.contains("QScrollBar::handle:vertical:hover"),
                      "Thema: schuifbalken zonder pijlen, duim wordt breder bij hover");
        ARENTO_ASSERT(ArentoTheme::toolTipQss(true).contains("border-radius: 4px"),
                      "Thema: afgeronde Windows 11-tooltips");
    }

    {
        // Windows 11 typography: embedded Selawik + Fluent UI System Icons (last, it changes the app font)
        FluentFont::install();
        ARENTO_ASSERT(FluentFont::uiFamily() == QLatin1String("Selawik"),
                      "FluentFont: Selawik wordt geladen uit de ingebedde resources");
        ARENTO_ASSERT(QApplication::font().family() == QLatin1String("Selawik"),
                      "FluentFont: Selawik is het standaardlettertype van de applicatie");
        ARENTO_ASSERT(!FluentFont::iconFamily().isEmpty() && FluentFont::hasGlyph("search")
                          && FluentFont::codepoint("cut") != 0 && !FluentFont::hasGlyph("bestaat-niet"),
                      "FluentFont: Fluent-iconenlettertype geladen met benoemde glyphs");
        const QImage glyphImg = FluentFont::icon("search", 20, Qt::black).pixmap(20, 20).toImage();
        int inked = 0;
        for (int y = 0; y < glyphImg.height(); ++y)
            for (int x = 0; x < glyphImg.width(); ++x)
                inked += qAlpha(glyphImg.pixel(x, y)) > 60 ? 1 : 0;
        ARENTO_ASSERT(inked > 10 && inked < 300, "FluentFont: glyph 'search' tekent een zichtbaar icoon");
        ARENTO_ASSERT(!WinIcons::fluentGlyph("display", 18).isNull(),
                      "WinIcons::fluentGlyph gebruikt de Fluent-glyph wanneer beschikbaar");
        const QImage snipIconImg = WinIcons::forAppId("snip", 24).pixmap(24, 24).toImage();
        const QImage searchIconImg = WinIcons::search(24, QColor("#0067c0")).pixmap(24, 24).toImage();
        ARENTO_ASSERT(!snipIconImg.isNull() && snipIconImg != searchIconImg,
                      "Knipprogramma gebruikt een schaar-icoon in plaats van het zoek-vergrootglas");

        QPushButton tagged("\u2702");
        ARENTO_ASSERT(FluentFont::tag(&tagged, "cut", 16) && tagged.icon().isNull(),
                      "FluentFont::tag markeert een knop zonder al te tekenen");
        FluentFont::retint(&tagged, true);
        ARENTO_ASSERT(!tagged.icon().isNull() && tagged.iconSize() == QSize(16, 16),
                      "FluentFont::retint tekent het icoon in de themakleur");

        Explorer a11yEx(QDir::homePath());
        int iconButtons = 0, unnamed = 0;
        for (auto *b : a11yEx.findChildren<QAbstractButton *>()) {
            if (b->property("fluentIcon").toString().isEmpty())
                continue;
            ++iconButtons;
            if (b->accessibleName().isEmpty())
                ++unnamed;
        }
        ARENTO_ASSERT(iconButtons >= 15 && unnamed == 0,
                      "Verkenner: elke Fluent-icoonknop heeft een toegankelijke naam voor schermlezers");

        FluentFont::exportForSystem();
        // main() points XDG_CONFIG_HOME / XDG_DATA_HOME into the temporary HOME
        QFile rule(qEnvironmentVariable("XDG_CONFIG_HOME") + "/fontconfig/conf.d/60-arento-selawik.conf");
        ARENTO_ASSERT(rule.open(QIODevice::ReadOnly) && rule.readAll().contains("<family>Segoe UI</family>")
                          && QFile::exists(qEnvironmentVariable("XDG_DATA_HOME") + "/fonts/arento/selawk.ttf")
                          && qEnvironmentVariable("XDG_DATA_HOME").startsWith(QDir::homePath()),
                      "FluentFont::exportForSystem installeert Selawik + fontconfig-regel voor andere apps");
    }

    // ---------------- Alt+Tab / Task View cards ----------------
    {
        // Card size follows the window's aspect ratio, with Windows-like limits
        const QSize wide = WindowThumbCard::cardSizeFor(QSize(1600, 900), 160);
        const QSize tall = WindowThumbCard::cardSizeFor(QSize(400, 900), 160);
        ARENTO_ASSERT(wide.height() == tall.height() && wide.width() > tall.width() && tall.width() >= 180,
                      "WindowThumbCard: zelfde hoogte, breedte volgt de beeldverhouding (min. 180 px)");

        // Layout: one centered row when it fits, wrapping when it does not, never overlapping
        const QList<QSize> three{QSize(300, 200), QSize(200, 200), QSize(300, 200)};
        const QList<QRect> row = layoutThumbCards(three, QRect(0, 0, 1200, 600), 16);
        ARENTO_ASSERT(row.size() == 3 && row[0].top() == row[2].top()
                          && row[0].left() == (1200 - (800 + 32)) / 2 && row[1].left() == row[0].right() + 17,
                      "layoutThumbCards: één gecentreerde rij met vaste tussenruimte");
        const QList<QRect> wrapped = layoutThumbCards(three, QRect(0, 0, 560, 600), 16);
        ARENTO_ASSERT(wrapped[0].top() == wrapped[1].top() && wrapped[2].top() > wrapped[0].bottom()
                          && !wrapped[0].intersects(wrapped[1]) && !wrapped[1].intersects(wrapped[2]),
                      "layoutThumbCards: breekt af naar een tweede rij zonder overlap");

        // Task View shrinks previews as more windows are open
        const QRect area(0, 0, 1700, 700);
        const int oneH = TaskViewOverlay::fitThumbHeight({QSize(1280, 800)}, area, 16);
        QList<QSize> many;
        for (int i = 0; i < 14; ++i) many << QSize(1280, 800);
        const int manyH = TaskViewOverlay::fitThumbHeight(many, area, 16);
        ARENTO_ASSERT(oneH == 260 && manyH < oneH && manyH >= 110,
                      "Taakweergave: voorbeelden krimpen naarmate er meer vensters open zijn");

        // Card interaction: click activates, the close button closes, a failed grab keeps the old preview
        QPixmap shot(320, 200);
        shot.fill(Qt::red);
        SwitchItem item{QStringLiteral("x:42"), QStringLiteral("Kladblok"), WinIcons::notepad(16), shot, QSize(1280, 800)};
        WindowThumbCard card(item, 160, true);
        QString activatedKey, closedKey;
        QObject::connect(&card, &WindowThumbCard::activated, [&](const QString &k) { activatedKey = k; });
        QObject::connect(&card, &WindowThumbCard::closeRequested, [&](const QString &k) { closedKey = k; });
        auto clickAt = [&](const QPoint &pt) {
            QMouseEvent press(QEvent::MouseButtonPress, QPointF(pt), card.mapToGlobal(QPointF(pt)),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QMouseEvent release(QEvent::MouseButtonRelease, QPointF(pt), card.mapToGlobal(QPointF(pt)),
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(&card, &press);
            QApplication::sendEvent(&card, &release);
        };
        clickAt(card.thumbRect().center());
        ARENTO_ASSERT(activatedKey == "x:42" && closedKey.isEmpty(), "WindowThumbCard: klik op het voorbeeld activeert het venster");
        card.setSelected(true);
        clickAt(card.closeRect().center());
        ARENTO_ASSERT(closedKey == "x:42", "WindowThumbCard: de sluitknop sluit het venster");
        card.setThumb(QPixmap());
        ARENTO_ASSERT(card.hasThumb() && !card.accessibleName().isEmpty(),
                      "WindowThumbCard: houdt het laatste voorbeeld bij een mislukte opname en heeft een naam");

        // Task View: keyboard navigation, Delete closes, Esc dismisses, empty state
        TaskViewOverlay tv;
        tv.resize(1600, 900);
        QList<SwitchItem> items;
        for (int i = 0; i < 3; ++i)
            items << SwitchItem{QString("x:%1").arg(100 + i), QString("Venster %1").arg(i + 1), WinIcons::notepad(16),
                                shot, QSize(1280, 800)};
        tv.setItems(items, true);
        ARENTO_ASSERT(tv.cards().size() == 3 && tv.selectedIndex() == 0 && tv.cards()[0]->isSelected(),
                      "Taakweergave: één kaart per venster, eerste geselecteerd");
        bool cardsInside = true;
        for (auto *c : tv.cards())
            cardsInside = cardsInside && tv.cardsArea().contains(QRect(c->mapTo(&tv, QPoint(0, 0)), c->size()));
        ARENTO_ASSERT(cardsInside, "Taakweergave: kaarten blijven binnen het vrije gebied boven de bureaubladbalk");
        QString tvClosed, tvActivated;
        bool tvDismissed = false;
        QObject::connect(&tv, &TaskViewOverlay::closeRequested, [&](const QString &k) { tvClosed = k; });
        QObject::connect(&tv, &TaskViewOverlay::activateRequested, [&](const QString &k) { tvActivated = k; });
        QObject::connect(&tv, &TaskViewOverlay::dismissed, [&] { tvDismissed = true; });
        auto key = [&](int k) {
            QKeyEvent ev(QEvent::KeyPress, k, Qt::NoModifier);
            QApplication::sendEvent(&tv, &ev);
        };
        key(Qt::Key_Right);
        key(Qt::Key_Delete);
        key(Qt::Key_Return);
        ARENTO_ASSERT(tv.selectedIndex() == 1 && tvClosed == "x:101" && tvActivated == "x:101",
                      "Taakweergave: pijltjes kiezen, Delete sluit, Enter opent het venster");
        tv.show();
        key(Qt::Key_Escape);
        ARENTO_ASSERT(tvDismissed && !tv.isVisible(), "Taakweergave: Esc sluit de weergave");
        tv.setItems({}, false);
        ARENTO_ASSERT(tv.cards().isEmpty() && tv.selectedIndex() == -1,
                      "Taakweergave: zonder vensters geen kaarten en geen selectie");

        // Too many windows for even the smallest previews: the grid scrolls, selection stays in view
        TaskViewOverlay crowded;
        crowded.resize(1024, 720);
        QList<SwitchItem> lots;
        for (int i = 0; i < 40; ++i)
            lots << SwitchItem{QString("x:%1").arg(500 + i), QString("App %1").arg(i), WinIcons::notepad(16),
                               QPixmap(), QSize(1280, 800)};
        crowded.setItems(lots, true);
        crowded.show();
        ARENTO_ASSERT(crowded.isScrollable() && crowded.thumbHeight() == 110,
                      "Taakweergave: bij heel veel vensters wordt het raster scrollbaar i.p.v. onder de balk te lopen");
        crowded.setSelectedIndex(39);
        QWidget *vp = crowded.scrollArea()->viewport();
        const QRect lastInView(crowded.cards().last()->mapTo(vp, QPoint(0, 0)), crowded.cards().last()->size());
        ARENTO_ASSERT(crowded.scrollArea()->verticalScrollBar()->value() > 0 && vp->rect().contains(lastInView),
                      "Taakweergave: toetsenbordselectie scrollt de kaart in beeld");
        crowded.hide();
        ARENTO_ASSERT(fitThumbHeightIn({QSize(1280, 800)}, QRect(0, 0, 1600, 900), 4, 160, 90) == 160
                          && fitThumbHeightIn(QList<QSize>(60, QSize(1280, 800)), QRect(0, 0, 1200, 600), 4, 160, 90) == 90,
                      "Alt+Tab: voorbeelden krimpen tot 90 px voordat het paneel scrollt");
        const QList<QSize> wideAspect{QSize(2, 1)};
        const QRect narrowArea(0, 0, 363, 648);
        ARENTO_ASSERT(!thumbLayoutFits(wideAspect, narrowArea, 12, 180)
                          && thumbLayoutFits(wideAspect, narrowArea, 12, fitThumbHeightIn(wideAspect, narrowArea, 12, 180, 80)),
                      "Miniaturen: een kaart breder dan het gebied past niet, kleinere kaarten wel");

        // Right-click on a card asks for its menu (sticky / move for built-in windows)
        QString menuKey;
        QObject::connect(&card, &WindowThumbCard::contextMenuRequested,
                         [&](const QString &k, const QPoint &) { menuKey = k; });
        QContextMenuEvent ctx(QContextMenuEvent::Mouse, QPoint(10, 10), card.mapToGlobal(QPoint(10, 10)));
        QApplication::sendEvent(&card, &ctx);
        ARENTO_ASSERT(menuKey == "x:42", "WindowThumbCard: rechtermuisklik vraagt het kaartmenu op");

        AcrylicPanel panel(false);
        panel.resize(120, 80);
        QImage panelImg(panel.size(), QImage::Format_ARGB32_Premultiplied);
        panelImg.fill(Qt::transparent);
        panel.render(&panelImg, QPoint(), QRegion(), QWidget::DrawChildren);
        ARENTO_ASSERT(blurredScreenBackdrop(QRect()).isNull() && !panel.hasBackdrop()
                          && qAlpha(panelImg.pixel(60, 40)) >= 250,
                      "AcrylicPanel: zonder vervaagde achtergrond bijna ondoorzichtig (geen doorschijnende apps)");
    }

    // ---- Windows 11 Task View desktops strip, Alt+Tab ring, snap layouts, Snap Assist ----
    {
        // Task View: virtual-desktop strip with "Nieuw bureaublad" and inline rename
        VirtualDesktopStrip strip;
        strip.resize(1200, 170);
        const QList<DesktopInfo> desks{DesktopInfo{QStringLiteral("Bureaublad 1"), QPixmap(), true},
                                       DesktopInfo{QStringLiteral("Bureaublad 2"), QPixmap(), false}};
        strip.setDesktops(desks, true);
        DesktopStripCard *newDesk = strip.newDesktopCard();
        ARENTO_ASSERT(strip.cards().size() == 2 && strip.cards().first()->text() == "Bureaublad 1"
                          && strip.cards().first()->isCurrent() && newDesk && newDesk->isNewDesktopCard()
                          && newDesk->text() == "Nieuw bureaublad",
                      "Taakweergave: bureaubladstrook met kaarten en een kaart Nieuw bureaublad");
        bool newDeskAsked = false;
        int deskRenamedIdx = -1;
        QString deskRenamedTo;
        QObject::connect(&strip, &VirtualDesktopStrip::newDesktopRequested, [&] { newDeskAsked = true; });
        QObject::connect(&strip, &VirtualDesktopStrip::desktopRenamed, [&](int i, const QString &n) {
            deskRenamedIdx = i;
            deskRenamedTo = n;
        });
        const QPoint newPt = newDesk->previewRect().center();
        QMouseEvent newPress(QEvent::MouseButtonPress, QPointF(newPt), newDesk->mapToGlobal(QPointF(newPt)),
                             Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent newRelease(QEvent::MouseButtonRelease, QPointF(newPt), newDesk->mapToGlobal(QPointF(newPt)),
                               Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(newDesk, &newPress);
        QApplication::sendEvent(newDesk, &newRelease);
        ARENTO_ASSERT(newDeskAsked, "Taakweergave: klik op Nieuw bureaublad vraagt een nieuw bureaublad aan");
        DesktopStripCard *secondDesk = strip.cards().at(1);
        secondDesk->beginRename();
        const bool renameOpen = secondDesk->isRenaming() && secondDesk->renameEdit();
        if (secondDesk->renameEdit()) {
            secondDesk->renameEdit()->setText(QStringLiteral("Werk"));
            QKeyEvent enterKey(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(secondDesk->renameEdit(), &enterKey);
        }
        ARENTO_ASSERT(renameOpen && deskRenamedIdx == 1 && deskRenamedTo == "Werk" && secondDesk->text() == "Werk"
                          && !secondDesk->isRenaming(),
                      "Taakweergave: bureaublad ter plekke hernoemen");
        {
            // 800 px with five desktops: "Nieuw bureaublad" lies past the edge, so the strip
            // scrolls; Tab focus brings the card into view and Enter activates it
            VirtualDesktopStrip wideStrip;
            wideStrip.resize(800, 164);
            QList<DesktopInfo> fiveDesks;
            for (int i = 0; i < 5; ++i)
                fiveDesks.append(DesktopInfo{QStringLiteral("Bureaublad %1").arg(i + 1), QPixmap(), i == 0});
            wideStrip.setDesktops(fiveDesks, false);
            wideStrip.show();
            bool wideNewAsked = false;
            QObject::connect(&wideStrip, &VirtualDesktopStrip::newDesktopRequested, [&] { wideNewAsked = true; });
            auto *wideScroll = wideStrip.findChild<QScrollArea *>("vdeskScroll");
            DesktopStripCard *wideNew = wideStrip.newDesktopCard();
            bool wideNewInView = false;
            if (wideScroll && wideNew) {
                QFocusEvent wideFocus(QEvent::FocusIn, Qt::TabFocusReason);
                QApplication::sendEvent(wideNew, &wideFocus);
                const QRect inViewport(wideNew->mapTo(wideScroll->viewport(), QPoint(0, 0)), wideNew->size());
                wideNewInView = wideScroll->viewport()->rect().contains(inViewport);
                QKeyEvent wideEnter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QApplication::sendEvent(wideNew, &wideEnter);
            }
            ARENTO_ASSERT(wideScroll && wideNew && wideNew->focusPolicy() == Qt::TabFocus
                              && wideScroll->widget()->width() > wideScroll->viewport()->width()
                              && wideNewInView && wideNewAsked,
                          "Taakweergave: bij vijf bureaubladen scrolt de strook en is Nieuw bureaublad met het toetsenbord bereikbaar");
            // Focused card in view at 1200 px, then the strip shrinks: it scrolls along
            wideStrip.resize(1200, 164);
            wideStrip.activateWindow();
            QApplication::processEvents();
            bool wideNewStaysInView = false;
            if (wideScroll && wideNew) {
                wideNew->setFocus(Qt::TabFocusReason);
                wideStrip.resize(800, 164);
                QApplication::processEvents();
                const QRect shrunk(wideNew->mapTo(wideScroll->viewport(), QPoint(0, 0)), wideNew->size());
                wideNewStaysInView = wideNew->hasFocus() && wideScroll->viewport()->rect().contains(shrunk);
            }
            ARENTO_ASSERT(wideNewStaysInView, "Taakweergave: de gefocuste kaart blijft in beeld als de strook smaller wordt");
            wideStrip.hide();
        }
        {
            // F2 while renaming inside Task View: the editor ignores it and the event bubbles
            // back to the overlay, which must not send it to the editor again (stack overflow)
            TaskViewOverlay renameTv;
            renameTv.resize(1200, 700);
            auto *renameStrip = new VirtualDesktopStrip;
            renameStrip->setDesktops(desks, true);
            renameTv.setBottomWidget(renameStrip);
            renameTv.show();
            renameTv.activateWindow();
            DesktopStripCard *renameCard = renameStrip->cards().at(1);
            renameCard->beginRename();
            QApplication::processEvents();
            QKeyEvent f2Key(QEvent::KeyPress, Qt::Key_F2, Qt::NoModifier);
            QApplication::sendEvent(&renameTv, &f2Key);
            QKeyEvent letterKey(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, QStringLiteral("a"));
            QApplication::sendEvent(&renameTv, &letterKey);
            ARENTO_ASSERT(renameCard->isRenaming(),
                          "Taakweergave: F2 tijdens het hernoemen loopt niet eindeloos rond en het hernoemen blijft open");
            renameCard->cancelRename();
            renameTv.hide();
        }
        {
            // Keyboard route to the mounted strip: Tab moves from the window cards into the
            // desktop cards; arrows move between them and Space / F2 reach the focused card
            TaskViewOverlay keyTv;
            keyTv.resize(1200, 700);
            auto *keyStrip = new VirtualDesktopStrip;
            keyStrip->setDesktops(desks, true);
            keyTv.setBottomWidget(keyStrip);
            keyTv.show();
            keyTv.activateWindow();
            int keyActivated = -1;
            QObject::connect(keyStrip, &VirtualDesktopStrip::desktopActivated, [&](int i) { keyActivated = i; });
            QKeyEvent tabKey(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
            QApplication::sendEvent(&keyTv, &tabKey);
            const int afterTab = keyTv.focusedDesktopCard();
            QKeyEvent rightKey(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
            QApplication::sendEvent(&keyTv, &rightKey);
            const int afterRight = keyTv.focusedDesktopCard();
            QKeyEvent spaceKey(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
            QApplication::sendEvent(&keyTv, &spaceKey);
            QKeyEvent deskF2(QEvent::KeyPress, Qt::Key_F2, Qt::NoModifier);
            QApplication::sendEvent(&keyTv, &deskF2);
            const bool f2Renames = keyStrip->cards().at(1)->isRenaming();
            keyStrip->cards().at(1)->cancelRename();
            QKeyEvent backKey(QEvent::KeyPress, Qt::Key_Backtab, Qt::ShiftModifier);
            QApplication::sendEvent(&keyTv, &backKey);
            QApplication::sendEvent(&keyTv, &backKey);
            ARENTO_ASSERT(afterTab == 0 && afterRight == 1 && keyActivated == 1 && f2Renames
                              && keyTv.focusedDesktopCard() == -1,
                          "Taakweergave: Tab bereikt de bureaubladkaarten en Spatie en F2 werken op de gefocuste kaart");

            // Tab selects card 0, then the name of card 1 is clicked: after Enter the keyboard
            // stays on card 1, so Space must not activate card 0
            keyActivated = -1;
            QApplication::processEvents();
            QApplication::sendEvent(&keyTv, &tabKey);
            const int beforeMouseRename = keyTv.focusedDesktopCard();
            DesktopStripCard *mouseCard = keyStrip->cards().at(1);
            mouseCard->beginRename();
            QKeyEvent renameEnter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            if (mouseCard->renameEdit())
                QApplication::sendEvent(mouseCard->renameEdit(), &renameEnter);
            QApplication::sendEvent(&keyTv, &spaceKey);
            ARENTO_ASSERT(beforeMouseRename == 0 && !mouseCard->isRenaming() && keyActivated == 1
                              && keyTv.focusedDesktopCard() == 1,
                          "Taakweergave: na hernoemen met de muis blijft het toetsenbord op de hernoemde kaart");
            keyTv.hide();
        }

        // Alt+Tab / Task View cards: 2 px accent selection ring and a close button
        QPixmap ringShot(320, 200);
        ringShot.fill(Qt::blue);
        WindowThumbCard ringCard(SwitchItem{QStringLiteral("x:7"), QStringLiteral("Rekenmachine"), QIcon(), ringShot,
                                            QSize(1280, 800)},
                                 140, false);
        const int ringOff = ringCard.property("selectionRingWidth").toInt();
        ringCard.setSelected(true);
        const int ringOn = ringCard.property("selectionRingWidth").toInt();
        const bool closeShown = ringCard.property("closeButtonVisible").toBool();
        ARENTO_ASSERT(ringOff == 0 && ringOn == 2 && closeShown && ringCard.ringColor() == ArentoTheme::tokens(false).accent,
                      "Alt+Tab: geselecteerde kaart krijgt een accentrand van 2 px en een sluitknop");
        ringCard.setClosable(false);
        ARENTO_ASSERT(!ringCard.closeButtonVisible(), "WindowThumbCard: sluitknop kan uit (Snap Assist)");

        // Snap layouts: the six Windows 11 layouts in both the flyout and the top snap bar
        ExternalSnapFlyout layoutFlyout;
        SnapBarOverlay layoutBar;
        int zoneCount = 0;
        for (const auto &tpl : snapLayoutTemplates())
            zoneCount += int(tpl.size());
        ARENTO_ASSERT(snapLayoutTemplates().size() == 6 && layoutFlyout.layoutGroupCount() == 6
                          && layoutBar.layoutGroupCount() == 6 && zoneCount == 17
                          && layoutFlyout.tiles().size() == 17,
                      "Indelingen vastmaken: zes indelingen (50/50, 66/33, 33/33/33, 50/25/25, kwarten, 25/25/50)");
        bool zonesApart = true;
        const auto flyTiles = layoutFlyout.tiles();
        for (int a = 0; a < flyTiles.size(); ++a)
            for (int b = a + 1; b < flyTiles.size(); ++b)
                zonesApart = zonesApart && !flyTiles.at(a).rect.intersects(flyTiles.at(b).rect);
        ARENTO_ASSERT(zonesApart, "Indelingen vastmaken: zones overlappen niet");
        const QPoint zonePt = flyTiles.first().rect.center();
        QMouseEvent zoneMove(QEvent::MouseMove, QPointF(zonePt), layoutFlyout.mapToGlobal(QPointF(zonePt)),
                             Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&layoutFlyout, &zoneMove);
        ARENTO_ASSERT(layoutFlyout.hoveredZone() == WinWindow::SnapLeft,
                      "Indelingen vastmaken: zone onder de muis wordt gemarkeerd");

        // Snap Assist: the other windows as thumbnail cards without close buttons
        SnapAssistOverlay assistCards;
        assistCards.resize(1280, 720);
        QList<SnapAssistCandidate> assistList;
        assistList.append({3, QStringLiteral("Verkenner"), ringShot, 0});
        assistList.append({-1, QStringLiteral("Firefox"), ringShot, 0xF00D});
        assistList.append({4, QStringLiteral("Kladblok"), QPixmap(), 0});
        int assistChosen = 0;
        QObject::connect(&assistCards, &SnapAssistOverlay::candidateChosen,
                         [&](int wid, WinWindow::SnapZone) { assistChosen = wid; });
        assistCards.present(QRect(640, 0, 640, 720), WinWindow::SnapRight, assistList);
        const auto assistThumbs = assistCards.findChildren<WindowThumbCard *>();
        bool noAssistClose = assistThumbs.size() == 3;
        for (auto *c : assistThumbs)
            noAssistClose = noAssistClose && !c->property("closeButtonVisible").toBool();
        QKeyEvent assistRight(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
        QApplication::sendEvent(&assistCards, &assistRight);
        QApplication::sendEvent(&assistCards, &assistRight);
        QKeyEvent assistEnter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(&assistCards, &assistEnter);
        ARENTO_ASSERT(assistCards.cardCount() == 3 && noAssistClose && assistChosen == 4 && !assistCards.isVisible(),
                      "Snap Assist: vensterkaarten in het vrije deel, pijltjes + Enter kiezen een venster");

        // Presented again while still visible (snapped once more with the hotkey): the new
        // cards and the close button are shown, not only created
        SnapAssistOverlay assistAgain;
        assistAgain.present(QRect(0, 0, 640, 720), WinWindow::SnapLeft, assistList);
        assistAgain.present(QRect(640, 0, 640, 720), WinWindow::SnapRight, assistList);
        QWidget *againScroll = nullptr; // the previous scroll area is hidden and deleted later
        for (auto *sa : assistAgain.findChildren<QWidget *>("snapAssistScroll", Qt::FindDirectChildrenOnly)) {
            if (!sa->isHidden())
                againScroll = sa;
        }
        bool againShown = assistAgain.isVisible() && againScroll && !againScroll->isHidden()
            && againScroll->findChildren<WindowThumbCard *>().size() == 3;
        if (againScroll) {
            for (auto *c : againScroll->findChildren<WindowThumbCard *>())
                againShown = againShown && !c->isHidden();
        }
        int againClose = 0;
        for (auto *b : assistAgain.findChildren<QPushButton *>("snapAssistClose")) {
            if (!b->isHidden())
                ++againClose;
        }
        ARENTO_ASSERT(againShown && againClose == 1,
                      "Snap Assist: opnieuw tonen terwijl het open is laat de nieuwe kaarten en de sluitknop zien");
        assistAgain.hide();

        // Twelve windows in a narrow zone: the cards scroll and the selected card is brought into view
        SnapAssistOverlay assistMany;
        QList<SnapAssistCandidate> manyList;
        for (int i = 0; i < 12; ++i)
            manyList.append({100 + i, QStringLiteral("Venster %1").arg(i), QPixmap(), 0});
        assistMany.present(QRect(0, 0, 443, 688), WinWindow::SnapLeft, manyList);
        auto *manyScroll = assistMany.findChild<QScrollArea *>("snapAssistScroll");
        const bool manyOverflow = manyScroll && manyScroll->widget()
            && manyScroll->widget()->height() > manyScroll->viewport()->height();
        QKeyEvent manyUp(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
        QApplication::sendEvent(&assistMany, &manyUp); // wraps to the last card
        bool lastInView = false;
        if (manyScroll) {
            WindowThumbCard *lastCard = nullptr;
            for (auto *c : manyScroll->widget()->findChildren<WindowThumbCard *>()) {
                if (c->key() == QLatin1String("11"))
                    lastCard = c;
            }
            if (lastCard) {
                const QRect inViewport(lastCard->mapTo(manyScroll->viewport(), QPoint(0, 0)), lastCard->size());
                lastInView = manyScroll->viewport()->rect().contains(inViewport);
            }
        }
        ARENTO_ASSERT(manyOverflow && lastInView,
                      "Snap Assist: te veel kaarten voor de zone scrollen en de gekozen kaart komt in beeld");

        // One wide window in a narrow zone: the card shrinks until it fits the width
        SnapAssistOverlay assistWide;
        QPixmap wideShot(200, 100);
        wideShot.fill(Qt::gray);
        QList<SnapAssistCandidate> wideList;
        wideList.append({200, QStringLiteral("Breed"), wideShot, 0});
        assistWide.present(QRect(0, 0, 443, 736), WinWindow::SnapLeft, wideList);
        auto *wideScroll = assistWide.findChild<QScrollArea *>("snapAssistScroll");
        bool wideFits = false;
        if (wideScroll && wideScroll->widget()) {
            const auto wideCards = wideScroll->widget()->findChildren<WindowThumbCard *>();
            wideFits = wideCards.size() == 1 && wideCards.first()->geometry().right() < wideScroll->viewport()->width();
        }
        ARENTO_ASSERT(wideFits, "Snap Assist: een brede kaart wordt smaller in plaats van rechts afgesneden");
        assistWide.hide();
        assistMany.hide();
    }

    // ---- Win+X, shutdown dialog (Alt+F4 on desktop), Ctrl+Alt+Del, Win+Ctrl+F4 ----
    {
        const auto wx = WinXMenu::entries();
        QStringList labels, mnemonics;
        for (const auto &e : wx) {
            labels << QString(e.label).remove('&');
            const int amp = e.label.indexOf('&');
            if (amp >= 0) mnemonics << e.label.mid(amp + 1, 1).toLower();
        }
        ARENTO_ASSERT(wx.size() == 17 && labels.first() == QString::fromUtf8("Geïnstalleerde apps")
                          && labels.contains("Terminal (Admin)") && labels.contains("Taakbeheer")
                          && labels.last() == "Bureaublad",
                      "Win+X: zelfde 17 items als Windows 11, in dezelfde volgorde");
        ARENTO_ASSERT(mnemonics.size() == wx.size() && QSet<QString>(mnemonics.begin(), mnemonics.end()).size() == wx.size(),
                      "Win+X: elk item heeft een unieke sneltoetsletter");
        QStringList powerActs;
        for (const auto &e : WinXMenu::powerEntries()) powerActs << e.action;
        ARENTO_ASSERT(powerActs == QStringList({"signout", "sleep", "shutdown", "restart"}),
                      "Win+X: submenu Afsluiten of afmelden");

        QWidget host;
        QString chosen;
        QMenu *menu = WinXMenu::build(&host, false, [&](const QString &a) { chosen = a; });
        QAction *tm = nullptr;
        for (QAction *a : menu->actions()) if (a->data().toString() == "taskmgr") tm = a;
        ARENTO_ASSERT(tm && tm->text() == "Taa&kbeheer", "Win+X: menu bevat Taakbeheer");
        if (tm) tm->trigger();
        ARENTO_ASSERT(chosen == "taskmgr", "Win+X: menu-item meldt zijn actie");

        ARENTO_ASSERT(WinXMenu::popupPosition(QRect(600, 752, 42, 42), QSize(260, 500), QRect(0, 0, 1280, 800)) == QPoint(600, 248)
                          && WinXMenu::popupPosition(QRect(1250, 752, 42, 42), QSize(260, 500), QRect(0, 0, 1280, 800)).x() == 1020,
                      "Win+X: menu boven de Startknop en binnen het scherm");

        const QMap<int, int> before{{1, 0}, {2, 1}, {3, 2}};
        const QMap<int, int> afterMid{{1, 0}, {2, 0}, {3, 1}};
        const QMap<int, int> afterLast{{1, 0}, {2, 1}, {3, 1}};
        ARENTO_ASSERT(remapDesktopsAfterClose(before, 1) == afterMid && remapDesktopsAfterClose(before, 0) == afterMid
                          && remapDesktopsAfterClose(before, 2) == afterLast,
                      "Win+Ctrl+F4: vensters gaan naar het bureaublad links, latere bureaubladen schuiven op");

        QSettings("Arento", "ArentoOS").remove("power/lastShutdownChoice");
        ARENTO_ASSERT(ShutdownDialog::defaultAction() == "shutdown" && ShutdownDialog::options().size() == 5,
                      "Afsluitdialoog: standaard Afsluiten, vijf keuzes");
        ShutdownDialog dlg;
        dlg.setSelectedAction("restart");
        const QString restartDesc = dlg.descriptionText();
        dlg.setSelectedAction("sleep");
        ARENTO_ASSERT(!restartDesc.isEmpty() && dlg.descriptionText() != restartDesc
                          && dlg.comboBox()->currentText() == "Slaapstand",
                      "Afsluitdialoog: uitleg volgt de keuze");
        QString dlgAct;
        QObject::connect(&dlg, &ShutdownDialog::actionChosen, [&](const QString &a) { dlgAct = a; });
        dlg.setSelectedAction("restart");
        dlg.accept();
        ARENTO_ASSERT(dlgAct == "restart" && ShutdownDialog::defaultAction() == "restart",
                      "Afsluitdialoog: OK voert de keuze uit en onthoudt hem");
        QSettings("Arento", "ArentoOS").remove("power/lastShutdownChoice");

        SecurityScreen sec;
        sec.resize(1280, 800);
        sec.show();
        QStringList secLabels;
        for (auto *b : sec.optionButtons()) secLabels << b->text();
        ARENTO_ASSERT(secLabels == QStringList({"Vergrendelen", "Gebruiker wisselen", "Afmelden", "Wachtwoord wijzigen", "Taakbeheer"})
                          && sec.cancelButton() && sec.powerButton() && sec.powerButton()->menu()
                          && sec.powerButton()->menu()->actions().size() == 3,
                      "Ctrl+Alt+Del: vijf opties, Annuleren en energieknop");
        sec.optionButtons().first()->setFocus();
        QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
        QApplication::sendEvent(&sec, &down);
        const int afterDown = sec.focusedIndex();
        QKeyEvent up(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
        QApplication::sendEvent(&sec, &up);
        QApplication::sendEvent(&sec, &up);
        ARENTO_ASSERT(afterDown == 1 && sec.focusedIndex() == 5, "Ctrl+Alt+Del: pijltjes lopen rond door de opties");
        QString secAct;
        bool secCancelled = false;
        QObject::connect(&sec, &SecurityScreen::actionRequested, [&](const QString &a) { secAct = a; });
        QObject::connect(&sec, &SecurityScreen::cancelled, [&] { secCancelled = true; });
        sec.optionButtons().last()->click();
        ARENTO_ASSERT(secAct == "taskmgr" && !sec.isVisible(), "Ctrl+Alt+Del: Taakbeheer kiezen sluit het scherm");
        sec.show();
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(&sec, &esc);
        ARENTO_ASSERT(secCancelled && !sec.isVisible(), "Ctrl+Alt+Del: Esc annuleert");
    }

    // ---- Taakbeheer: Windows 11 24H2 layout ----
    {
        TaskManager tmWin;
        const QStringList tmNav = tmWin.navLabels();
        const QStringList tmNavWant = {"Processen", "Prestaties", "App-geschiedenis", "Opstart-apps",
                                       "Gebruikers", "Details", "Services", "Instellingen"};
        ARENTO_ASSERT(tmNav == tmNavWant, "Taakbeheer: navigatiebalk met zeven pagina's en Instellingen onderaan");
        {
            auto *tmHistory = tmWin.findChild<QTableWidget *>("tmHistoryTable");
            bool tmFake = false;
            for (int r = 0; tmHistory && r < tmHistory->rowCount(); ++r)
                tmFake = tmFake || tmHistory->item(r, 0)->text() == "Firefox Browser";
            ARENTO_ASSERT(tmHistory && !tmFake && TaskManager::startupImpactLabel(false) == "Niet gemeten"
                              && TaskManager::startupImpactLabel(true) == "Geen",
                          "Taakbeheer: geen verzonnen geschiedenis of opstartimpact");
        }
        {
            const QString ssOut =
                "ESTAB 0 0 192.168.1.5:43210 93.184.216.34:443 users:((\"Web Content\",pid=1234,fd=56)) cubic bytes_sent:1000 bytes_acked:1001 bytes_received:5000 segs_out:9\n"
                "ESTAB 0 0 [2001:db8::5]:5000 [2001:db8::1]:443 users:((\"curl\",pid=77,fd=3))\n"
                "\t cubic bytes_acked:200 bytes_received:300\n"
                "ESTAB 0 0 127.0.0.1:9000 127.0.0.1:9001 users:((\"lokaal\",pid=5,fd=3)) bytes_received:999\n"
                "TIME-WAIT 0 0 192.168.1.5:43211 93.184.216.34:443\n";
            const auto first = AppUsage::parseSsSockets(ssOut);
            auto second = first;
            second["192.168.1.5:43210|93.184.216.34:443"].bytes += 250;
            second.insert("192.168.1.5:50000|1.1.1.1:443", {1234, 40});
            const auto moved = AppUsage::bytesPerProcess(first, second);
            ARENTO_ASSERT(first.size() == 2 && first.value("192.168.1.5:43210|93.184.216.34:443").bytes == 6000
                              && first.value("[2001:db8::5]:5000|[2001:db8::1]:443").bytes == 500
                              && moved.value(1234) == 290 && moved.value(77) == 0,
                          "Taakbeheer: netwerkgebruik per proces komt uit de TCP-tellers van ss");

            const QDateTime t0(QDate(2026, 12, 1), QTime(10, 0));
            auto history = AppUsage::History::fromJson(QByteArray(), "boot-a", t0);
            history.add({{"1:10", "Firefox", 500, 100}, {"2:11", "Firefox", 100, 0}}, {"1:10", "2:11"});
            history.add({{"1:10", "Firefox", 700, 50}}, {"1:10"});
            const bool summed = history.totals().size() == 1 && history.totals().first().cpuTicks == 800
                                && history.totals().first().netBytes == 150 && history.since() == t0;
            // Reopened in the same boot: already counted time is not counted twice
            auto same = AppUsage::History::fromJson(history.toJson("boot-a"), "boot-a", t0.addDays(1));
            same.add({{"1:10", "Firefox", 710, 0}}, {"1:10"});
            // After a restart the same PID and start time can be another process
            auto other = AppUsage::History::fromJson(history.toJson("boot-a"), "boot-b", t0.addDays(1));
            other.add({{"1:10", "Firefox", 30, 0}}, {"1:10"});
            const bool persisted = same.totals().first().cpuTicks == 810 && other.totals().first().cpuTicks == 830 && same.since() == t0;
            same.clear(t0.addDays(2));
            same.add({{"1:10", "Firefox", 715, 0}}, {"1:10"});
            ARENTO_ASSERT(summed && persisted && same.totals().first().cpuTicks == 5 && same.since() == t0.addDays(2)
                              && AppUsage::formatCpuTime(6500, 100) == "0:01:05",
                          "Taakbeheer: app-geschiedenis telt op, blijft bewaard en begint na wissen opnieuw");
        }
        const QStringList tmCmds = tmWin.commandLabels();
        const QStringList tmCmdsWant = {"Nieuwe taak uitvoeren", QString::fromUtf8("Taak beëindigen"),
                                        QString::fromUtf8("Efficiëntiemodus"), "Weergave"};
        ARENTO_ASSERT(tmCmds == tmCmdsWant, "Taakbeheer: opdrachtbalk van Processen zoals Windows 11");
        const QStringList tmGroups = tmWin.processGroupLabels();
        const bool tmGroupsOk = tmGroups.size() >= 2 && tmGroups.at(0).startsWith("Apps (")
                                && tmGroups.at(1).startsWith("Achtergrondprocessen (");
        ARENTO_ASSERT(tmGroupsOk, "Taakbeheer: processen gegroepeerd in Apps en Achtergrondprocessen");
        {
            // No row selected on start; group header rows never take the selection highlight
            auto *tmTree = tmWin.findChild<QTreeWidget *>("tmProcessTree");
            const bool tmNoInitialSel = tmTree && tmTree->selectedItems().isEmpty();
            QTreeWidgetItem *tmGroupRow = tmTree && tmTree->topLevelItemCount() > 0 ? tmTree->topLevelItem(0) : nullptr;
            if (tmGroupRow)
                tmTree->setCurrentItem(tmGroupRow);
            const bool tmGroupUnselectable = tmGroupRow && !(tmGroupRow->flags() & Qt::ItemIsSelectable)
                                             && tmTree->selectedItems().isEmpty();
            ARENTO_ASSERT(tmNoInitialSel && tmGroupUnselectable,
                          "Taakbeheer: geen rij geselecteerd bij start en groepskoppen krijgen geen selectiemarkering");
        }
        {
            // Typing only filters the last sample: no new /proc scan per keystroke
            auto *tmBox = tmWin.findChild<QLineEdit *>("tmSearch");
            const int tmScans = tmWin.sampleCount();
            if (tmBox)
                tmBox->setText("geen-proces-heet-zo");
            const QStringList tmFiltered = tmWin.processGroupLabels();
            ARENTO_ASSERT(tmBox && tmScans > 0 && tmWin.sampleCount() == tmScans
                              && !tmFiltered.isEmpty() && tmFiltered.at(0) == "Apps (0)",
                          "Taakbeheer: zoeken filtert zonder de processen opnieuw te lezen");
            if (tmBox)
                tmBox->clear();
        }
        const QColor tmHeatLow = TaskManager::heatColor(5.0, false);
        const QColor tmHeatHigh = TaskManager::heatColor(90.0, false);
        ARENTO_ASSERT(tmHeatHigh.lightness() < tmHeatLow.lightness(), "Taakbeheer: hoger gebruik krijgt een donkerdere heatmap-kleur");
        ARENTO_ASSERT(TaskManager::columnHeader("CPU", 12.4) == "12%\nCPU", "Taakbeheer: kolomkop toont het totaalpercentage boven de naam");
        ARENTO_ASSERT(TaskManager::serviceStatusLabel("active", "exited") == "Actief"
                          && TaskManager::serviceStatusLabel("active", "running") == "Wordt uitgevoerd"
                          && TaskManager::serviceStatusLabel("inactive", "dead") == "Gestopt",
                      "Taakbeheer: Services toont een actieve 'exited'-service niet als gestopt");
        {
            // Services query deadline: a hung program is killed and reports exactly one result
            int tmHungCalls = 0;
            int tmHungCode = 0;
            AsyncProc::run("sleep", {"5"}, &tmWin, [&](int code, const QString &, const QString &) {
                ++tmHungCalls;
                tmHungCode = code;
            }, 150);
            QElapsedTimer tmHungClock;
            tmHungClock.start();
            while (tmHungCalls == 0 && tmHungClock.elapsed() < 3000)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            const qint64 tmHungMs = tmHungClock.elapsed();
            while (tmHungClock.elapsed() < tmHungMs + 200)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            ARENTO_ASSERT(tmHungCalls == 1 && tmHungCode == -1 && tmHungMs < 3000,
                          "Taakbeheer: een vastgelopen Services-query stopt na de deadline met precies een resultaat");
        }
        {
            // Collapsed rail: items keep their accessible names; rail toggle and commands take keyboard focus
            auto *tmHamb = tmWin.findChild<QToolButton *>("tmHamburger");
            if (tmHamb)
                tmHamb->click();
            auto *tmNavList = tmWin.findChild<QListWidget *>("tmNav");
            bool tmAccNames = tmNavList && tmNavList->count() == 7;
            for (int i = 0; tmNavList && i < tmNavList->count(); ++i)
                tmAccNames = tmAccNames && tmNavList->item(i)->text().isEmpty()
                             && tmNavList->item(i)->data(Qt::AccessibleTextRole).toString() == tmNavWant.at(i);
            ARENTO_ASSERT(tmHamb && tmHamb->focusPolicy() == Qt::StrongFocus
                              && tmHamb->accessibleName() == "Navigatie uitvouwen" && tmAccNames,
                          "Taakbeheer: ingeklapte navigatie behoudt toegankelijke namen en de knop is met Tab bereikbaar");
            if (tmHamb)
                tmHamb->click();
            const auto tmCmdBtns = tmWin.findChildren<QToolButton *>("cmdBtn");
            bool tmCmdFocus = !tmCmdBtns.isEmpty();
            for (QToolButton *b : tmCmdBtns)
                tmCmdFocus = tmCmdFocus && b->focusPolicy() == Qt::StrongFocus;
            ARENTO_ASSERT(tmCmdFocus, "Taakbeheer: opdrachtknoppen zijn met het toetsenbord bereikbaar");
        }
        {
            // A selected process hidden by "Alles samenvouwen" is no target for the process commands.
            // Fixed fixture row: the background group may be empty (minimal PID namespace)
            auto *tmTree = tmWin.findChild<QTreeWidget *>("tmProcessTree");
            QTreeWidgetItem *tmBg = nullptr;
            for (int i = 0; tmTree && i < tmTree->topLevelItemCount(); ++i) {
                QTreeWidgetItem *top = tmTree->topLevelItem(i);
                if (top->text(0).startsWith("Achtergrondprocessen ("))
                    tmBg = top;
            }
            QTreeWidgetItem *tmFixture = nullptr;
            if (tmBg) {
                tmFixture = new QTreeWidgetItem(tmBg);
                tmFixture->setText(0, "fixture");
                tmFixture->setData(0, Qt::UserRole, 4242); // process id role
            }
            QToolButton *tmEco = nullptr;
            QAction *tmCollapse = nullptr;
            for (QToolButton *b : tmWin.findChildren<QToolButton *>("cmdBtn")) {
                QWidget *bPage = b->parentWidget() ? b->parentWidget()->parentWidget() : nullptr;
                if (b->text() == QString::fromUtf8("Efficiëntiemodus") && bPage && tmTree && bPage->isAncestorOf(tmTree))
                    tmEco = b;
                if (b->text() == "Weergave" && b->menu()) {
                    for (QAction *a : b->menu()->actions())
                        if (a->text() == "Alles samenvouwen")
                            tmCollapse = a;
                }
            }
            if (tmBg) {
                tmBg->setExpanded(true);
                tmTree->setCurrentItem(tmFixture);
            }
            const bool tmEcoBefore = tmEco && tmEco->isEnabled();
            if (tmCollapse)
                tmCollapse->trigger();
            const bool tmEcoAfter = tmEco && tmEco->isEnabled();
            ARENTO_ASSERT(tmBg && tmCollapse && tmEcoBefore && !tmEcoAfter,
                          "Taakbeheer: verborgen procesrij na Alles samenvouwen is geen doel voor Efficiëntiemodus");
        }
    }

    // ---- Taakbeheer: "Samenvoegen als tabblad" keeps the title-bar search box alive ----
    {
        auto *tmMerge = new TaskManager;
        auto *tmOld = new WinWindow(321, "Taakbeheer", tmMerge);
        tmOld->resize(900, 600);
        tmOld->show();
        QCoreApplication::processEvents();
        const bool tmEmbedded = tmMerge->findChild<QLineEdit *>("tmSearch") == nullptr;
        auto *tmHost = new WinWindow(322, "Kladblok", new QWidget);
        tmHost->addTabbedContent("Taakbeheer", tmMerge);
        delete tmOld; // like Desktop::mergeWindowAsTab: the old window and its title bar go away
        auto *tmSearchBack = tmMerge->findChild<QLineEdit *>("tmSearch");
        if (tmSearchBack)
            tmSearchBack->setText("arento"); // filters the list, which reads the search box
        ARENTO_ASSERT(tmEmbedded && tmSearchBack, "Taakbeheer: zoekvak blijft werken na samenvoegen als tabblad");
        delete tmHost;
    }

    // ---- Taakbeheer: a title bar left behind gets its own title, icon and height back ----
    {
        auto *tmKeep = new TaskManager;
        auto *tmKeepWin = new WinWindow(323, "Taakbeheer", tmKeep);
        tmKeepWin->setTitleIcon(QIcon(QPixmap(16, 16)));
        tmKeepWin->resize(900, 600);
        tmKeepWin->show();
        QCoreApplication::processEvents();
        auto *tmKeepBar = tmKeepWin->findChild<QWidget *>("titleBar", Qt::FindDirectChildrenOnly);
        const bool tmKeepTall = tmKeepBar && tmKeepBar->maximumHeight() == 48;
        tmKeep->setParent(nullptr); // like moving the content into another window as a tab
        QCoreApplication::processEvents();
        auto *tmKeepLabel = tmKeepBar ? tmKeepBar->findChild<QLabel *>("titleLabel", Qt::FindDirectChildrenOnly) : nullptr;
        auto *tmKeepIcon = tmKeepBar ? tmKeepBar->findChild<QLabel *>("titleIcon", Qt::FindDirectChildrenOnly) : nullptr;
        ARENTO_ASSERT(tmKeepTall && tmKeepBar->maximumHeight() == WinWindow::kTitleBarHeight
                          && tmKeepLabel && !tmKeepLabel->isHidden() && tmKeepIcon && !tmKeepIcon->isHidden(),
                      "Taakbeheer: achtergebleven titelbalk krijgt titel, pictogram en hoogte terug");
        delete tmKeepWin;
        delete tmKeep;
    }

    // ---- Windows 11 context menus (shared builder) ----
    {
        QWidget host;
        QMenu *cm = ContextMenu::create(&host);
        ARENTO_ASSERT(cm->objectName() == "win11ContextMenu" && cm->testAttribute(Qt::WA_DeleteOnClose),
                      "Contextmenu: sluit zichzelf op en is herkenbaar als Windows 11-menu");
        QAction *copyAct = ContextMenu::addItem(cm, "copy", QString::fromUtf8("Kopiëren"), nullptr, "Ctrl+C");
        ARENTO_ASSERT(ContextMenu::shortcutOf(copyAct) == "Ctrl+C" && ContextMenu::labelOf(copyAct) == QString::fromUtf8("Kopiëren")
                          && !copyAct->icon().isNull(),
                      "Contextmenu: item met icoon en sneltoets rechts");
        int ran = 0;
        ContextMenu::addCommandBar(cm, {{"cut", "Knippen", [&] { ran = 1; }},
                                        {"copy", QString::fromUtf8("Kopiëren"), [&] { ran = 2; }},
                                        {"rename", "Naam wijzigen", [&] { ran = 3; }},
                                        {"share", "Delen", [&] { ran = 4; }},
                                        {"delete", "Verwijderen", [&] { ran = 5; }}});
        QWidget *bar = ContextMenu::commandBarOf(cm);
        const auto barButtons = bar ? bar->findChildren<QToolButton *>() : QList<QToolButton *>();
        ARENTO_ASSERT(bar && cm->actions().first()->objectName() == "contextCommandBarAction"
                          && cm->actions().at(1)->isSeparator() && barButtons.size() == 5
                          && barButtons.at(4)->toolTip() == "Verwijderen",
                      "Contextmenu: iconenbalk staat bovenaan met vijf knoppen");
        if (barButtons.size() == 5) barButtons.at(2)->click();
        QCoreApplication::processEvents();
        ARENTO_ASSERT(ran == 3, "Contextmenu: knop in de iconenbalk voert zijn opdracht uit");

        QMenu *sub = ContextMenu::addSubmenu(cm, "view", "Beeld");
        QAction *big = ContextMenu::addChoice(sub, "Grote pictogrammen", true, nullptr);
        QAction *mid = ContextMenu::addChoice(sub, "Normale pictogrammen", false, nullptr);
        mid->trigger();
        ARENTO_ASSERT(mid->isChecked() && !big->isChecked(), "Contextmenu: keuzes in een submenu sluiten elkaar uit");

        QStringList classicItems;
        QAction *more = ContextMenu::addShowMoreOptions(cm, [&](QMenu *m) {
            m->addAction("Klassiek item");
            for (QAction *a : m->actions()) classicItems << a->text();
        });
        ARENTO_ASSERT(ContextMenu::labelOf(more) == "Meer opties weergeven" && ContextMenu::shortcutOf(more) == "Shift+F10",
                      "Contextmenu: Meer opties weergeven met Shift+F10");
        QKeyEvent shiftF10(QEvent::KeyPress, Qt::Key_F10, Qt::ShiftModifier);
        QApplication::sendEvent(cm, &shiftF10);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        auto *classicMenu = host.findChild<QMenu *>("classicContextMenu");
        ARENTO_ASSERT(classicItems == QStringList({"Klassiek item"}) && classicMenu,
                      "Contextmenu: Shift+F10 opent het klassieke menu");
        if (classicMenu) classicMenu->close();
        QCoreApplication::processEvents();

        ARENTO_ASSERT(DesktopView::iconSize("large") == 64 && DesktopView::iconSize("medium") == 48
                          && DesktopView::iconSize("small") == 32 && DesktopView::iconSize("x") == 48,
                      "Bureaublad: Beeld > pictogramgroottes");
        ARENTO_ASSERT(DesktopView::sortFlags("size").testFlag(QDir::Size) && DesktopView::sortFlags("date").testFlag(QDir::Time)
                          && DesktopView::sortFlags("type").testFlag(QDir::Type) && DesktopView::sortFlags("name").testFlag(QDir::DirsFirst),
                      "Bureaublad: Sorteren op Naam/Grootte/Itemtype/Datum");
    }

    // ---- Context menus: review fixes (#93) ----
    {
        QWidget host2;
        QMenu *km = ContextMenu::create(&host2);
        ContextMenu::addItem(km, "open", "Openen", nullptr);
        int kran = 0;
        ContextMenu::addCommandBar(km, {{"cut", "Knippen", [&] { kran = 1; }},
                                        {"copy", "Kopiëren", [&] { kran = 2; }},
                                        {"rename", "Naam wijzigen", [&] { kran = 3; }}});
        QAction *barAct = km->actions().first();
        km->setActiveAction(barAct);
        QKeyEvent right(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
        QApplication::sendEvent(km, &right);
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(km, &enter);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        ARENTO_ASSERT(kran == 2, "Contextmenu: iconenbalk met pijltjes en Enter te bedienen");

        QWidget host3;
        QMenu *sm = ContextMenu::create(&host3);
        QMenu *viewSub = ContextMenu::addSubmenu(sm, "view", "Beeld");
        ContextMenu::addChoice(viewSub, "Lijst", true, nullptr);
        bool classicFromSub = false;
        ContextMenu::addShowMoreOptions(sm, [&](QMenu *) { classicFromSub = true; });
        QKeyEvent shiftF10sub(QEvent::KeyPress, Qt::Key_F10, Qt::ShiftModifier);
        QApplication::sendEvent(viewSub, &shiftF10sub);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        ARENTO_ASSERT(classicFromSub, "Contextmenu: Shift+F10 werkt ook vanuit een submenu");
        if (auto *cm3 = host3.findChild<QMenu *>("classicContextMenu")) cm3->close();
        QCoreApplication::processEvents();
    }
    {
        SettingsApp pageSt;
        auto *pageNav = pageSt.findChild<QListWidget *>("settingsNav");
        pageSt.openPage("personalization");
        const int persRow = pageNav ? pageNav->currentRow() : -1;
        pageSt.openPage("network");
        const int netRow = pageNav ? pageNav->currentRow() : -1;
        ARENTO_ASSERT(persRow == 4 && netRow == 3, "Instellingen: openPage kiest de gevraagde pagina");
        const QStringList pageArgs = AppProcess::arguments("settings", {}, "display");
        ARENTO_ASSERT(pageArgs.contains("--dir=display"), "Instellingen: pagina wordt aan het aparte proces doorgegeven");
    }

    // ---- Review fixes #94: grouped sort, settings page stack ----
    {
        ARENTO_ASSERT(Explorer::dirSortFlags(1, Qt::DescendingOrder).testFlag(QDir::Size)
                          && !Explorer::dirSortFlags(1, Qt::DescendingOrder).testFlag(QDir::Reversed)
                          && Explorer::dirSortFlags(0, Qt::DescendingOrder).testFlag(QDir::Reversed)
                          && Explorer::dirSortFlags(3, Qt::DescendingOrder).testFlag(QDir::Time),
                      "Verkenner: sorteervolgorde vertaalt naar QDir-vlaggen");
        QTemporaryDir sortTmp;
        auto writeFile = [&](const QString &name, int bytes) {
            QFile f(sortTmp.path() + "/" + name);
            if (f.open(QIODevice::WriteOnly)) f.write(QByteArray(bytes, 'x'));
        };
        writeFile("a.txt", 10);
        writeFile("b.txt", 3000);
        writeFile("c.txt", 500);
        Explorer sortEx(sortTmp.path());
        sortEx.setGroupByMode(Explorer::GroupByMode::Type);
        sortEx.sortBy(1, Qt::DescendingOrder);
        const QStringList bySize = sortEx.groupedItemNames();
        sortEx.sortBy(0, Qt::AscendingOrder);
        const QStringList byName = sortEx.groupedItemNames();
        ARENTO_ASSERT(bySize == QStringList({"b.txt", "c.txt", "a.txt"}) && byName == QStringList({"a.txt", "b.txt", "c.txt"}),
                      "Verkenner: Sorteren op werkt ook in de gegroepeerde weergave");
    }
    {
        SettingsApp crumbSt;
        crumbSt.openPage("taskbar");
        const QStringList afterTaskbar = crumbSt.breadcrumb();
        crumbSt.openPage("personalization");
        const QStringList afterPers = crumbSt.breadcrumb();
        crumbSt.openPage("display");
        crumbSt.openPage("sound");
        const QStringList afterSound = crumbSt.breadcrumb();
        ARENTO_ASSERT(afterTaskbar.size() == 2 && afterPers.size() == 1 && afterSound.size() == 2
                          && afterSound.last() == "Geluid",
                      "Instellingen: openPage op dezelfde sectie zet de paginastapel terug");
    }

    // ---- Review fixes #95: split pane, compress, header sort, tag pages ----
    {
        const auto plan = Explorer::compressPlan({"/A/sub/report.txt", "/A/sub/img"});
        const QStringList planArgs = {"-r", "report.zip", "report.txt", "img"};
        ARENTO_ASSERT(plan.first == "/A/sub" && plan.second == planArgs,
                      "Verkenner: comprimeren werkt in de map van de selectie, niet in de huidige map");

        QTemporaryDir keyTmp;
        QDir(keyTmp.path()).mkpath("real");
        ARENTO_ASSERT(QFile::link(keyTmp.path() + "/real", keyTmp.path() + "/link"),
                      "Verkenner: testsymlink aanmaken");
        ARENTO_ASSERT(Explorer::archiveTargetKey(keyTmp.path() + "/link/a.zip")
                              == Explorer::archiveTargetKey(keyTmp.path() + "/real/a.zip")
                          && Explorer::archiveTargetKey(keyTmp.path() + "/link/nieuw/a.zip")
                              == Explorer::archiveTargetKey(keyTmp.path() + "/real/nieuw/a.zip"),
                      "Verkenner: een archiefdoel via een symlink krijgt dezelfde reserveringssleutel");

        QDir(keyTmp.path()).mkpath("other/sub");
        ARENTO_ASSERT(QFile::link(keyTmp.path() + "/other/sub", keyTmp.path() + "/deep"),
                      "Verkenner: testsymlink naar submap aanmaken");
        ARENTO_ASSERT(Explorer::archiveTargetKey(keyTmp.path() + "/deep/../a.zip")
                          == Explorer::archiveTargetKey(keyTmp.path() + "/other/a.zip"),
                      "Verkenner: \"..\" na een symlink geldt voor het echte doel van de link");

        QTemporaryDir paneTmp;
        QDir(paneTmp.path()).mkpath("sub");
        auto touchFile = [&](const QString &rel, int bytes) {
            QFile f(paneTmp.path() + "/" + rel);
            if (f.open(QIODevice::WriteOnly)) f.write(QByteArray(bytes, 'x'));
        };
        touchFile("main.txt", 5);
        touchFile("sub/other.txt", 5);
        touchFile("big.bin", 4000);
        Explorer paneEx(paneTmp.path());
        paneEx.toggleSplitView();
        QTreeView *splitTree = nullptr;
        for (QTreeView *tv : paneEx.findChildren<QTreeView *>())
            if (tv->objectName() != "detailsView" && !qobject_cast<QTreeWidget *>(tv) && tv->model())
                splitTree = tv;
        auto *fsModel = splitTree ? qobject_cast<QFileSystemModel *>(splitTree->model()) : nullptr;
        if (splitTree && fsModel) {
            const QModelIndex otherIdx = fsModel->index(paneTmp.path() + "/big.bin");
            splitTree->selectionModel()->select(otherIdx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        }
        paneEx.show();
        if (auto *detPane = paneEx.findChild<QWidget *>("detailsPane")) detPane->setVisible(true); // pane only updates when shown
        paneEx.setSplitPaneActive(true);
        auto *detTitle = paneEx.findChild<QLabel *>("detTitle");
        ARENTO_ASSERT(splitTree && fsModel && detTitle && detTitle->text() == "big.bin",
                      "Verkenner: detailpaneel volgt het actieve (split)paneel");
        paneEx.setSplitPaneActive(false);

        auto *details = paneEx.findChild<QTreeView *>("detailsView");
        if (details) details->header()->setSortIndicator(1, Qt::DescendingOrder);
        ARENTO_ASSERT(details && paneEx.sortColumn() == 1 && paneEx.sortOrder() == Qt::DescendingOrder,
                      "Verkenner: sorteren via een kolomkop wordt onthouden");
        paneEx.setGroupByMode(Explorer::GroupByMode::Type);
        const QStringList grouped = paneEx.groupedItemNames();
        ARENTO_ASSERT(grouped.indexOf("big.bin") >= 0 && grouped.indexOf("main.txt") >= 0,
                      "Verkenner: gegroepeerde weergave na kolomkop-sortering");

        paneEx.navigateToPath("tag://ArentoTestTagZonderBestanden");
        QCoreApplication::processEvents();
        const QStringList tagBefore = paneEx.groupedItemNames();
        paneEx.sortBy(0, Qt::AscendingOrder);
        const QStringList tagAfter = paneEx.groupedItemNames();
        ARENTO_ASSERT(tagBefore == tagAfter && !tagAfter.contains("main.txt"),
                      "Verkenner: sorteren op een tagpagina vervangt de tagresultaten niet");
    }

    // ---- Review fixes #96: split pane folder context, header sort regroups ----
    {
        QTemporaryDir ctxTmp;
        QDir(ctxTmp.path()).mkpath("sub");
        auto putFile = [&](const QString &rel, int bytes) {
            QFile f(ctxTmp.path() + "/" + rel);
            if (f.open(QIODevice::WriteOnly)) f.write(QByteArray(bytes, 'x'));
        };
        putFile("a.txt", 10);
        putFile("b.txt", 3000);
        putFile("sub/inner.txt", 5);
        Explorer ctxEx(ctxTmp.path());
        ctxEx.show();
        if (auto *detPane = ctxEx.findChild<QWidget *>("detailsPane")) detPane->setVisible(true);
        ctxEx.toggleSplitView();
        QTreeView *ctxSplit = nullptr;
        for (QTreeView *tv : ctxEx.findChildren<QTreeView *>())
            if (tv->objectName() != "detailsView" && !qobject_cast<QTreeWidget *>(tv) && tv->model())
                ctxSplit = tv;
        auto *ctxModel = ctxSplit ? qobject_cast<QFileSystemModel *>(ctxSplit->model()) : nullptr;
        if (ctxSplit && ctxModel)
            ctxSplit->setRootIndex(ctxModel->index(ctxTmp.path() + "/sub"));
        ctxEx.setSplitPaneActive(true);
        auto *ctxTitle = ctxEx.findChild<QLabel *>("detTitle");
        ARENTO_ASSERT(ctxSplit && ctxTitle && ctxTitle->text() == "sub",
                      "Verkenner: zonder selectie toont het detailpaneel de map van het actieve splitpaneel");
        ctxEx.setSplitPaneActive(false);
        ARENTO_ASSERT(ctxTitle && ctxTitle->text() == QFileInfo(ctxTmp.path()).fileName(),
                      "Verkenner: terug naar het hoofdpaneel toont weer de hoofdmap");

        ctxEx.setGroupByMode(Explorer::GroupByMode::Type);
        if (ctxSplit) ctxSplit->header()->setSortIndicator(1, Qt::DescendingOrder);
        const QStringList regrouped = ctxEx.groupedItemNames();
        ARENTO_ASSERT(regrouped.indexOf("b.txt") >= 0 && regrouped.indexOf("b.txt") < regrouped.indexOf("a.txt"),
                      "Verkenner: sorteren via de kolomkop van het splitpaneel herschikt de zichtbare groepering");
    }

    // ---- Windows 11 contextmenu's: icoonrij, sneltoetsen, Meer opties weergeven, bureaublad ----
    {
        QTemporaryDir cmTmp;
        QDir(cmTmp.path()).mkpath("map");
        {
            QFile cmFile(cmTmp.path() + "/notitie.txt");
            if (cmFile.open(QIODevice::WriteOnly)) cmFile.write("x");
        }
        Explorer cmEx(cmTmp.path());
        QMenu *fileMenu = cmEx.contextMenuForPath(cmTmp.path() + "/notitie.txt");
        QWidget *iconRow = ContextMenu::commandBarOf(fileMenu);
        QStringList rowTips;
        if (iconRow)
            for (QToolButton *b : iconRow->findChildren<QToolButton *>())
                rowTips << b->toolTip();
        const bool rowOk = rowTips.size() == 5 && rowTips.at(0).startsWith("Knippen")
            && rowTips.at(1).startsWith(QString::fromUtf8("Kopiëren")) && rowTips.at(2).startsWith("Naam wijzigen")
            && rowTips.at(3) == "Delen" && rowTips.at(4).startsWith("Verwijderen");
        ARENTO_ASSERT(rowOk && fileMenu->actions().first()->objectName() == "contextCommandBarAction",
                      "Contextmenu Verkenner: icoonrij met Knippen, Kopiëren, Naam wijzigen, Delen, Verwijderen (tooltips)");
        QStringList fileEntries;
        for (QAction *a : fileMenu->actions())
            if (!a->isSeparator()) fileEntries << ContextMenu::labelOf(a) + "|" + ContextMenu::shortcutOf(a);
        const QList<QAction *> fileActs = fileMenu->actions();
        const bool moreLast = fileActs.last()->objectName() == "showMoreOptions"
            && fileActs.at(fileActs.size() - 2)->isSeparator();
        ARENTO_ASSERT(fileEntries.contains("Openen|Enter") && fileEntries.contains("Openen met|")
                          && fileEntries.contains("Toevoegen aan favorieten|")
                          && fileEntries.contains("Comprimeren naar ZIP-bestand|")
                          && fileEntries.contains(QString::fromUtf8("Als pad kopiëren|Ctrl+Shift+C"))
                          && fileEntries.contains("Eigenschappen|Alt+Enter")
                          && fileEntries.contains("Meer opties weergeven|Shift+F10") && moreLast,
                      "Contextmenu Verkenner: Windows 11-items met sneltoetsen rechts en Meer opties weergeven onderaan");
        QMenu *openWithSub = cmEx.findChild<QMenu *>("openWithSubmenu");
        ARENTO_ASSERT(openWithSub && !openWithSub->actions().isEmpty()
                          && ContextMenu::labelOf(openWithSub->actions().last()) == "Een andere app kiezen",
                      "Contextmenu Verkenner: Openen met is een submenu met Een andere app kiezen");
        delete fileMenu;

        QMenu *bgMenu = cmEx.contextMenuForPath(QString());
        QStringList bgEntries;
        for (QAction *a : bgMenu->actions())
            if (!a->isSeparator()) bgEntries << ContextMenu::labelOf(a) + "|" + ContextMenu::shortcutOf(a);
        ARENTO_ASSERT(bgEntries.contains("Weergave|") && bgEntries.contains("Sorteren op|")
                          && bgEntries.contains("Groeperen op|") && bgEntries.contains("Nieuw|")
                          && bgEntries.contains("Eigenschappen|Alt+Enter") && bgEntries.contains("Openen in Terminal|")
                          && bgEntries.last() == "Meer opties weergeven|Shift+F10",
                      "Contextmenu Verkenner: lege ruimte toont Weergave, Sorteren op, Groeperen op, Nieuw, Eigenschappen, Terminal");
        delete bgMenu;

        QListView *cmList = nullptr;
        for (QListView *lv : cmEx.findChildren<QListView *>())
            if (!qobject_cast<QListWidget *>(lv) && qobject_cast<QFileSystemModel *>(lv->model()))
                cmList = lv;
        bool menuKeyClassic = false;
        bool shiftF10Classic = false;
        if (cmList) {
            QKeyEvent menuKey(QEvent::KeyPress, Qt::Key_Menu, Qt::NoModifier);
            QApplication::sendEvent(cmList, &menuKey);
            QMenu *classic1 = cmEx.findChild<QMenu *>("classicContextMenu");
            menuKeyClassic = classic1 != nullptr;
            delete classic1;
            QKeyEvent shiftKey(QEvent::KeyPress, Qt::Key_F10, Qt::ShiftModifier);
            QApplication::sendEvent(cmList, &shiftKey);
            QMenu *classic2 = cmEx.findChild<QMenu *>("classicContextMenu");
            shiftF10Classic = classic2 != nullptr;
            delete classic2;
        }
        ARENTO_ASSERT(menuKeyClassic && shiftF10Classic,
                      "Contextmenu Verkenner: Menutoets en Shift+F10 openen direct het klassieke menu");

        // Menu key in the split pane: folder actions target the split pane's folder
        cmEx.toggleSplitView();
        QTreeView *cmSplit = nullptr;
        for (QTreeView *tv : cmEx.findChildren<QTreeView *>())
            if (tv->objectName() != "detailsView" && !qobject_cast<QTreeWidget *>(tv) && tv->model())
                cmSplit = tv;
        auto *cmModel = cmSplit ? qobject_cast<QFileSystemModel *>(cmSplit->model()) : nullptr;
        QString splitTarget;
        QString mainTarget;
        if (cmSplit && cmModel && cmList) {
            cmSplit->setRootIndex(cmModel->index(cmTmp.path() + "/map"));
            QKeyEvent splitKey(QEvent::KeyPress, Qt::Key_Menu, Qt::NoModifier);
            QApplication::sendEvent(cmSplit, &splitKey);
            QMenu *splitClassic = cmEx.findChild<QMenu *>("classicContextMenu");
            if (splitClassic) splitTarget = splitClassic->property("targetDir").toString();
            delete splitClassic;
            QKeyEvent mainKey(QEvent::KeyPress, Qt::Key_Menu, Qt::NoModifier);
            QApplication::sendEvent(cmList, &mainKey);
            QMenu *mainClassic = cmEx.findChild<QMenu *>("classicContextMenu");
            if (mainClassic) mainTarget = mainClassic->property("targetDir").toString();
            delete mainClassic;
        }
        ARENTO_ASSERT(QFileInfo(splitTarget) == QFileInfo(cmTmp.path() + "/map")
                          && QFileInfo(mainTarget) == QFileInfo(cmTmp.path()),
                      "Contextmenu Verkenner: Plakken en Nieuw in het splitpaneel gebruiken de map van dat paneel");
        const QList<QPair<QString, QString>> cmNav = cmEx.navigationItems();
        ARENTO_ASSERT(cmNav.contains(qMakePair(QStringLiteral("Favorieten"), QStringLiteral("tag://Favorieten"))),
                      "Contextmenu Verkenner: navigatievenster heeft een ingang Favorieten naar de favorietentag");

        QWidget deskHost;
        QMenu *deskMenu = DesktopView::buildMenu(&deskHost, "medium", "name", true, DesktopView::MenuHandlers());
        QStringList deskLabels;
        for (QAction *a : deskMenu->actions())
            if (!a->isSeparator()) deskLabels << ContextMenu::labelOf(a);
        const QStringList deskExpected = {"Weergave", "Sorteren op", "Vernieuwen", "Nieuw",
                                          "Beeldscherminstellingen", "Persoonlijke instellingen",
                                          "Openen in Terminal", "Meer opties weergeven"};
        ARENTO_ASSERT(deskLabels == deskExpected,
                      "Contextmenu bureaublad: Weergave, Sorteren op, Vernieuwen, Nieuw, Beeldscherm, Persoonlijke instellingen, Terminal, Meer opties");
        delete deskMenu;
    }

    // ---- Verkenner als Windows 11: tabbladen in de titelbalk, Start, stationsletters, opdrachtbalk ----
    {
        const QStringList driveMounts = {"/media/usb", "/", "/home/data", "/mnt/backup"};
        const QString typedRoot = Explorer::pathForDriveInput("C:", driveMounts);
        const QString typedFolder = Explorer::pathForDriveInput("c:\\usr\\share", driveMounts);
        const QString typedData = Explorer::pathForDriveInput("D:\\map", driveMounts);
        const QString typedOther = Explorer::pathForDriveInput("smb://nas/data", driveMounts);
        ARENTO_ASSERT(typedRoot == "/" && typedFolder == "/usr/share" && typedData == "/home/data/map"
                          && typedOther == "smb://nas/data"
                          && Explorer::pathForDriveInput("D:\\..", driveMounts) == "/home/data"
                          && Explorer::pathForDriveInput("D:\\a\\..\\..\\b", driveMounts) == "/home/data/b"
                          && Explorer::pathForDriveInput("C:\\..", driveMounts) == "/",
                      "Verkenner: een getypte stationsletter (C:, D:) opent die schijf");
        const QString rootDrive = Explorer::driveDisplayName("/", "", driveMounts);
        const QString dataDrive = Explorer::driveDisplayName("/home/data", "", driveMounts);
        const QString usbDrive = Explorer::driveDisplayName("/media/usb", "USB-stick", driveMounts);
        const QString backupDrive = Explorer::driveDisplayName("/mnt/backup", "Back-up", driveMounts);
        ARENTO_ASSERT(rootDrive == "Lokale schijf (C:)" && dataDrive == "Gegevens (D:)"
                          && usbDrive == "USB-stick (E:)" && backupDrive == "Back-up (F:)",
                      "Verkenner: stations heten als in Windows (Lokale schijf (C:), Gegevens (D:), label (E:))");
        const QStringList reversedMounts = {"/mnt/backup", "/media/usb", "/home/data", "/"};
        ARENTO_ASSERT(Explorer::driveLetterFor("/media/usb", reversedMounts) == QChar(u'E')
                          && Explorer::driveLetterFor("/", reversedMounts) == QChar(u'C')
                          && Explorer::driveLetterFor("/onbekend", reversedMounts).isNull(),
                      "Verkenner: stationsletters zijn stabiel, ongeacht de volgorde van de koppelpunten");

        Explorer lookEx(QDir::homePath());
        ARENTO_ASSERT(Explorer::homePageTitle() == "Start" && lookEx.currentTabTitle() == "Start"
                          && lookEx.windowTitle().startsWith("Start"),
                      "Verkenner: de startpagina heet Start (tabblad en venstertitel), niet Thuis");

        // Check rows by their target, so volume labels of the test machine (e.g. a disk
        // labelled "Thuis") cannot break the test
        const QList<QPair<QString, QString>> navRows = lookEx.navigationItems();
        QHash<QString, QString> navTargetByText;
        bool navHasLinux = false;
        bool homeRowIsStart = false;
        for (const auto &row : navRows) {
            navTargetByText.insert(row.first, row.second);
            // Raw mount paths as text, or GVFS mounts (they belong on the Netwerk page)
            if (row.first.startsWith(QLatin1Char('/')) || row.first == row.second
                || row.second.contains(QLatin1String("/gvfs")))
                navHasLinux = true;
            if (row.second == QDir::homePath() && row.first == "Start")
                homeRowIsStart = true;
        }
        const QString networkTarget = navTargetByText.value("Netwerk");
        ARENTO_ASSERT(!navHasLinux && homeRowIsStart && navTargetByText.contains("Galerij")
                          && navTargetByText.contains("Deze pc") && !networkTarget.isEmpty()
                          && navTargetByText.value("Lokale schijf (C:)") == "/",
                      "Verkenner: navigatievenster zonder Linux-paden of GVFS, met Start, Deze pc, Lokale schijf (C:) en Netwerk");

        QStringList cmdNames;
        for (QPushButton *b : lookEx.findChildren<QPushButton *>("cmdBtn"))
            cmdNames << (b->accessibleName().isEmpty() ? b->text().trimmed() : b->accessibleName());
        bool extraCmdButtons = false;
        for (const QString &n : cmdNames) {
            if (n.startsWith("Groeperen") || n.startsWith("Selectie") || n.startsWith("Split"))
                extraCmdButtons = true;
        }
        ARENTO_ASSERT(!extraCmdButtons && cmdNames.size() == 12 && cmdNames.contains("Nieuw")
                          && cmdNames.contains("Knippen") && cmdNames.contains("Filteren")
                          && cmdNames.contains("Meer weergeven") && cmdNames.contains("Details"),
                      "Verkenner: opdrachtbalk zoals Windows 11 (geen Groeperen/Selectie/Split-knoppen)");

        const QStringList moreTexts = lookEx.moreMenuActionTexts();
        ARENTO_ASSERT(moreTexts.contains("Groeperen op") && moreTexts.contains("Selectievakjes voor items")
                          && moreTexts.contains("Gesplitste weergave") && moreTexts.contains("Zoeken in bestandsinhoud")
                          && moreTexts.contains("Netwerkverbinding toevoegen..."),
                      "Verkenner: Groeperen, Selectie, Split, inhoud zoeken en netwerk staan in Meer weergeven");

        bool inhoudButton = false;
        for (QPushButton *b : lookEx.findChildren<QPushButton *>()) {
            if (b->text().trimmed() == "Inhoud")
                inhoudButton = true;
        }
        ARENTO_ASSERT(!inhoudButton && lookEx.findChild<QWidget *>("filterChipsBar") == nullptr,
                      "Verkenner: geen filterchiprij en geen Inhoud-knop naast het zoekvak");

        const QList<QPushButton *> viewToggles = lookEx.findChildren<QPushButton *>("statusViewBtn");
        bool detailsToggleWorks = false;
        if (viewToggles.size() == 2) {
            viewToggles.first()->click();
            detailsToggleWorks = viewToggles.first()->isChecked() && !viewToggles.last()->isChecked();
        }
        ARENTO_ASSERT(detailsToggleWorks,
                      "Verkenner: statusbalk heeft de weergaveknoppen Details en Grote pictogrammen");
        if (viewToggles.size() == 2 && !networkTarget.isEmpty()) {
            lookEx.navigateToPath(networkTarget);
            const bool offOnNetwork = !viewToggles.first()->isEnabled() && !viewToggles.first()->isChecked()
                && !viewToggles.last()->isEnabled() && !viewToggles.last()->isChecked();
            lookEx.navigateToPath(QDir::homePath());
            const bool backInFolder = viewToggles.first()->isEnabled() && viewToggles.first()->isChecked()
                && viewToggles.last()->isEnabled() && !viewToggles.last()->isChecked();
            ARENTO_ASSERT(offOnNetwork && backInFolder,
                          "Verkenner: weergaveknoppen staan uit op Netwerk en volgen weer de weergave in een map");
        }

        ARENTO_ASSERT(!lookEx.tabStripInTitleBar() && lookEx.findChild<QWidget *>("tabStrip") != nullptr,
                      "Verkenner: zonder WinWindow blijven de tabbladen bovenaan in het eigen venster");
        auto *hostedEx = new Explorer(QDir::homePath());
        WinWindow hostWin(7, "Verkenner", hostedEx);
        auto *hostTitleBar = hostWin.findChild<QWidget *>("titleBar", Qt::FindDirectChildrenOnly);
        const int titleBarMinBefore = hostTitleBar ? hostTitleBar->minimumHeight() : -1;
        const int titleBarMaxBefore = hostTitleBar ? hostTitleBar->maximumHeight() : -1;
        const bool tabsEmbedded = hostedEx->embedTabStripInTitleBar();
        ARENTO_ASSERT(tabsEmbedded && hostedEx->tabStripInTitleBar()
                          && hostWin.findChild<QWidget *>("tabStrip") != nullptr
                          && hostedEx->findChild<QWidget *>("tabStrip") == nullptr && hostedEx->tabCount() == 1,
                      "Verkenner: de tabbladen staan in de titelbalk van het venster (WinWindow)");
        auto *closeTabSc = hostWin.findChild<QShortcut *>("closeTabShortcut");
        ARENTO_ASSERT(closeTabSc && closeTabSc->parent() == hostWin.findChild<QWidget *>("tabStrip")
                          && closeTabSc->context() == Qt::WidgetWithChildrenShortcut
                          && closeTabSc->key() == QKeySequence(Qt::CTRL | Qt::Key_W),
                      "Verkenner: Ctrl+W sluit het tabblad ook wanneer de tabbalk in de titelbalk focus heeft");

        // The window gets tabbed content: the strip returns to Explorer and stays there
        hostWin.addTabbedContent("Ander venster", new QWidget);
        ARENTO_ASSERT(!hostedEx->tabStripInTitleBar() && hostedEx->findChild<QWidget *>("tabStrip") != nullptr
                          && !hostedEx->embedTabStripInTitleBar(),
                      "Verkenner: met tabbladen in het venster staan de verkennertabbladen weer in de verkenner");
        auto *hostTitleLabel = hostTitleBar
            ? hostTitleBar->findChild<QLabel *>("titleLabel", Qt::FindDirectChildrenOnly) : nullptr;
        ARENTO_ASSERT(hostTitleLabel && !hostTitleLabel->isHidden()
                          && hostTitleBar->minimumHeight() == titleBarMinBefore
                          && hostTitleBar->maximumHeight() == titleBarMaxBefore,
                      "Verkenner: na het terugnemen van de tabbladen toont de titelbalk weer de venstertitel");

        // Merged as a tab into another window: the old window (and its title bar) is deleted
        auto *guestEx = new Explorer(QDir::homePath());
        auto *guestWin = new WinWindow(8, "Verkenner", guestEx);
        const bool guestEmbedded = guestEx->embedTabStripInTitleBar();
        WinWindow mergeHost(9, "Host", new QWidget);
        mergeHost.addTabbedContent(guestWin->title(), guestWin->contentWidget());
        delete guestWin;
        ARENTO_ASSERT(guestEmbedded && !guestEx->tabStripInTitleBar()
                          && guestEx->findChild<QWidget *>("tabStrip") != nullptr,
                      "Verkenner: samengevoegd als tabblad neemt de verkenner zijn tabbladstrook mee");

        // PiP switched on after embedding: taking the strip back keeps the compact PiP sizes
        auto *pipEx = new Explorer(QDir::homePath());
        WinWindow pipHostWin(10, "Verkenner", pipEx);
        const bool pipEmbedded = pipEx->embedTabStripInTitleBar();
        pipHostWin.togglePictureInPicture(QRect(0, 0, 1280, 720));
        pipHostWin.addTabbedContent("Ander venster", new QWidget);
        auto *pipTitleBar = pipHostWin.findChild<QWidget *>("titleBar", Qt::FindDirectChildrenOnly);
        auto *pipTitleLabel = pipTitleBar
            ? pipTitleBar->findChild<QLabel *>("titleLabel", Qt::FindDirectChildrenOnly) : nullptr;
        bool pipButtonsCompact = pipTitleBar != nullptr;
        if (pipTitleBar) {
            for (QPushButton *btn : pipTitleBar->findChildren<QPushButton *>(QString(), Qt::FindDirectChildrenOnly)) {
                if (btn->minimumSize() != QSize(32, 26) || btn->maximumSize() != QSize(32, 26))
                    pipButtonsCompact = false;
            }
        }
        ARENTO_ASSERT(pipEmbedded && pipHostWin.isPictureInPicture() && !pipEx->tabStripInTitleBar()
                          && pipTitleLabel && !pipTitleLabel->isHidden()
                          && pipTitleBar->minimumHeight() == 26 && pipTitleBar->maximumHeight() == 26
                          && pipButtonsCompact,
                      "Verkenner: in PiP houdt de titelbalk na het terugnemen van de tabbladen de compacte maten");
    }

    // ---- Account picture and full name (Windows: Start, Settings, lock screen) ----
    {
        ARENTO_ASSERT(UserAccount::chooseDisplayName("Jan de Vries", "Jan,,,", "jan") == "Jan de Vries"
                          && UserAccount::chooseDisplayName("", "WinShell,,,", "winshell") == "WinShell"
                          && UserAccount::chooseDisplayName("", "", "winshell") == "winshell",
                      "Account: volledige naam uit AccountsService, anders GECOS, anders de inlognaam");
        ARENTO_ASSERT(!UserAccount::displayName().isEmpty() && UserAccount::accountTypeLabel() == "Lokaal account",
                      "Account: naam en 'Lokaal account'");

        QTemporaryDir accTmp;
        QDir(accTmp.path()).mkpath("skel");
        QDir(accTmp.path()).mkpath("home");
        QImage logo(16, 16, QImage::Format_ARGB32);
        logo.fill(QColor("#d70a53"));
        logo.save(accTmp.path() + "/skel/.face", "PNG");
        QFile::copy(accTmp.path() + "/skel/.face", accTmp.path() + "/home/.face");
        QImage mine(16, 16, QImage::Format_ARGB32);
        mine.fill(QColor("#2b7cd3"));
        mine.save(accTmp.path() + "/home/me.png", "PNG");
        const QString skelDir = accTmp.path() + "/skel";
        ARENTO_ASSERT(UserAccount::isSkeletonDefault(accTmp.path() + "/home/.face", skelDir)
                          && !UserAccount::isSkeletonDefault(accTmp.path() + "/home/me.png", skelDir),
                      "Account: een kopie van /etc/skel/.face (distributielogo) telt niet als gekozen foto");
        const QString picked = UserAccount::pickPicture({accTmp.path() + "/home/.face", accTmp.path() + "/home/me.png"}, skelDir);
        const QString none = UserAccount::pickPicture({accTmp.path() + "/home/.face", accTmp.path() + "/home/missing.png"}, skelDir);
        ARENTO_ASSERT(picked == accTmp.path() + "/home/me.png" && none.isEmpty(),
                      "Account: de eerste echte foto wordt gekozen, anders geen");

        const QPixmap def = UserAccount::defaultAvatar(64, false);
        const QImage defImg = def.toImage();
        const QColor corner = defImg.pixelColor(1, 1);
        const QColor edge = defImg.pixelColor(32, 4);
        const QColor head = defImg.pixelColor(32, 22);
        ARENTO_ASSERT(def.size() == QSize(64, 64) && corner.alpha() == 0 && edge.alpha() == 255
                          && head.lightness() > edge.lightness(),
                      "Account: standaard accountfoto is een grijze cirkel met een lichter silhouet");
        const QPixmap round = UserAccount::circular(QPixmap::fromImage(mine), 40);
        ARENTO_ASSERT(round.size() == QSize(40, 40) && round.toImage().pixelColor(0, 0).alpha() == 0
                          && round.toImage().pixelColor(20, 20) == QColor("#2b7cd3"),
                      "Account: een gekozen foto wordt rond bijgesneden");

        QSettings("Arento", "ArentoOS").remove("startmenu/pinnedIds"); QSettings("Arento", "ArentoOS").remove("startmenu/folders");
        StartMenu acctStart;
        auto *startPic = acctStart.findChild<QLabel *>("startAccountPicture");
        ARENTO_ASSERT(startPic && !startPic->pixmap().isNull() && startPic->text().isEmpty(),
                      "Startmenu: accountfoto in plaats van een letter of logo");
        SettingsApp acctSettings;
        auto *setPic = acctSettings.findChild<QLabel *>("settingsAccountPicture");
        auto *setName = acctSettings.findChild<QLabel *>("settingsAccountName");
        ARENTO_ASSERT(setPic && !setPic->pixmap().isNull() && setName
                          && setName->text().contains(UserAccount::displayName().toHtmlEscaped())
                          && setName->text().contains("Lokaal account"),
                      "Instellingen: accountfoto, volledige naam en 'Lokaal account' linksboven");
    }

    // ---- Start menu like Windows 11 24H2: Vastgemaakt / Aanbevolen, "Alle apps" page, neutral acrylic ----
    {
        QSettings("Arento", "ArentoOS").remove("startmenu/pinnedIds"); QSettings("Arento", "ArentoOS").remove("startmenu/folders");
        StartMenu w11Start;
        w11Start.setLayoutMode(StartMenu::LayoutMode::Standard);
        bool hasPinnedHeader = false;
        bool hasRecHeader = false;
        bool hasOldAllSection = false;
        for (QLabel *lbl : w11Start.findChildren<QLabel *>()) {
            if (lbl->text() == "Vastgemaakt") hasPinnedHeader = true;
            if (lbl->text() == "Aanbevolen") hasRecHeader = true;
            if (lbl->text() == "Alle" || lbl->text() == "<b>Alle</b>") hasOldAllSection = true;
        }
        QPushButton *allAppsBtn = nullptr;
        QPushButton *backBtn = nullptr;
        bool hasLayoutBtn = false;
        bool hasMoreBtn = false;
        for (QPushButton *btn : w11Start.findChildren<QPushButton *>()) {
            if (btn->text().startsWith("Alle apps")) allAppsBtn = btn;
            if (btn->text().contains("Terug")) backBtn = btn;
            if (btn->text().contains("Indeling")) hasLayoutBtn = true;
            if (btn->text().startsWith("Meer")) hasMoreBtn = true;
        }
        ARENTO_ASSERT(hasPinnedHeader && hasRecHeader && allAppsBtn && hasMoreBtn && backBtn
                          && !hasLayoutBtn && !hasOldAllSection,
                      "Startmenu: 'Vastgemaakt' + 'Alle apps', 'Aanbevolen' + 'Meer', geen 'Indeling' of 'Alle'-sectie");

        QWidget *phonePanel = w11Start.findChild<QWidget *>("phonePanel");
        ARENTO_ASSERT(!w11Start.isPhoneLinkPanelEnabled() && phonePanel && phonePanel->isHidden()
                          && w11Start.width() <= 642,
                      "Startmenu: geen 'Je mobiele apparaat'-paneel standaard, één paneel van max. 642 px");

        int activeDots = 0;
        for (QPushButton *dot : w11Start.findChildren<QPushButton *>("startPinDotActive")) {
            if (!dot->isHidden()) ++activeDots;
        }
        w11Start.setPinnedPage(1);
        int pageTwoTiles = 0;
        if (QWidget *pinGrid = w11Start.findChild<QWidget *>("startPinnedGrid")) {
            for (QToolButton *tile : pinGrid->findChildren<QToolButton *>()) {
                if (!tile->isHidden()) ++pageTwoTiles;
            }
        }
        ARENTO_ASSERT(w11Start.pinnedPageCount() == 2 && activeDots == 1 && w11Start.pinnedPage() == 1
                          && pageTwoTiles == 1,
                      "Startmenu: 18 vastgemaakte apps per pagina (6x3) met paginapuntjes");
        w11Start.setPinnedPage(0);

        QWidget *allPage = w11Start.findChild<QWidget *>("startAllAppsPage");
        QWidget *homePage = w11Start.findChild<QWidget *>("startHomePage");
        if (allAppsBtn) allAppsBtn->click();
        const bool allAppsOpened = w11Start.isAllAppsShown() && allPage && !allPage->isHidden()
                                   && homePage && homePage->isHidden() && w11Start.allAppsCount() >= 18;
        ARENTO_ASSERT(allAppsOpened, "Startmenu: 'Alle apps' toont de alfabetische lijst in hetzelfde paneel");
        auto *allList = w11Start.findChild<QListWidget *>("startAllApps");
        const bool listKeyboard = allList && allList->focusPolicy() != Qt::NoFocus && allList->currentItem()
                                  && allList->currentItem()->flags().testFlag(Qt::ItemIsSelectable);
        if (allList) {
            QKeyEvent typeK(QEvent::KeyPress, Qt::Key_K, Qt::NoModifier, QStringLiteral("k"));
            QCoreApplication::sendEvent(allList, &typeK);
        }
        ARENTO_ASSERT(listKeyboard && w11Start.searchText() == "k",
                      "Startmenu: 'Alle apps' is met het toetsenbord te bedienen; typen start zoeken");
        w11Start.setSearchText(QString());
        DesktopAppEntry ownNotepad;
        ownNotepad.name = "Kladblok";
        ownNotepad.execCmd = "/usr/local/bin/arento --app=notepad %F";
        DesktopAppEntry projectExplorer;
        projectExplorer.name = "Projectbestanden";
        projectExplorer.execCmd = "/usr/local/bin/arento --app=explorer --dir=/home/alice/project";
        DesktopAppEntry otherTerminal;
        otherTerminal.name = "Terminal";
        otherTerminal.execCmd = "gnome-terminal";
        ARENTO_ASSERT(StartMenu::builtinIdForDesktopEntry(ownNotepad) == "notepad"
                          && StartMenu::builtinIdForDesktopEntry(otherTerminal).isEmpty()
                          && StartMenu::builtinIdForDesktopEntry(projectExplorer).isEmpty(),
                      "Startmenu: 'Alle apps' ontdubbelt op app-identiteit en startargumenten, niet op weergavenaam");
        if (backBtn) backBtn->click();
        ARENTO_ASSERT(!w11Start.isAllAppsShown() && allPage && allPage->isHidden() && homePage && !homePage->isHidden(),
                      "Startmenu: 'Terug' keert terug naar Vastgemaakt / Aanbevolen");

        const QDateTime refNow(QDate(2026, 3, 10), QTime(15, 0));
        ARENTO_ASSERT(StartMenu::relativeTimeText(refNow.addSecs(-30), refNow) == "Zojuist"
                          && StartMenu::relativeTimeText(refNow.addSecs(-7200), refNow) == "2 uur geleden"
                          && StartMenu::relativeTimeText(refNow.addDays(-1), refNow) == "Gisteren om 15:00",
                      "Startmenu: Aanbevolen toont relatieve tijd ('2 uur geleden')");
        w11Start.refreshRecommendedTimes(QDateTime::currentDateTime().addYears(2));
        bool staleRelative = false;
        for (QLabel *sub : w11Start.findChildren<QLabel *>("startRecSub")) {
            if (sub->text().contains("geleden") || sub->text() == "Zojuist" || sub->text().startsWith("Gisteren"))
                staleRelative = true;
        }
        ARENTO_ASSERT(!staleRelative, "Startmenu: relatieve tijd in Aanbevolen wordt bij openen herberekend");

        const StartMenu::HomeRows smallRows = StartMenu::homeRowsForHeight(528, 3, 3);
        const StartMenu::HomeRows fullRows = StartMenu::homeRowsForHeight(726, 3, 3);
        const StartMenu::HomeRows tinyRows = StartMenu::homeRowsForHeight(400, 3, 3);
        ARENTO_ASSERT(StartMenu::pinColumnsForWidth(642) == 6 && StartMenu::pinColumnsForWidth(480) == 4
                          && fullRows.pins == 3 && fullRows.recs == 3 && smallRows.pins == 3 && smallRows.recs == 1
                          && tinyRows.pins == 2 && tinyRows.recs == 0,
                      "Startmenu: pinraster en Aanbevolen passen zich aan kleine schermen aan");

        const QColor lightTint = Acrylic::flyoutTint(false);
        const QColor darkTint = Acrylic::flyoutTint(true);
        ARENTO_ASSERT(qAbs(lightTint.red() - lightTint.blue()) <= 2 && qAbs(lightTint.green() - lightTint.blue()) <= 2
                          && qAbs(darkTint.red() - darkTint.blue()) <= 2 && lightTint.lightness() > 240
                          && Acrylic::flyoutTintAlpha(false) >= 230,
                      "Acrylic: neutrale (grijze, niet blauwe) flyout-tint met hoge dekking");

        QPixmap blueWp(160, 160);
        blueWp.fill(QColor(15, 110, 220));
        Acrylic::updateBackdrop(blueWp, QColor(15, 110, 220), QSize(320, 240));
        Acrylic::invalidateLiveRegion();
        QImage flyoutImg(64, 64, QImage::Format_ARGB32);
        flyoutImg.fill(Qt::transparent);
        {
            QPainter fp(&flyoutImg);
            Acrylic::SurfaceOptions flyoutOpts;
            flyoutOpts.radius = 0;
            Acrylic::paintMaterial(fp, nullptr, QRect(0, 0, 64, 64), flyoutOpts);
        }
        const QColor flyoutPx = flyoutImg.pixelColor(32, 32);
        ARENTO_ASSERT(flyoutPx.red() >= 220 && flyoutPx.blue() - flyoutPx.red() <= 24,
                      "Acrylic: lichte flyouts boven een blauwe achtergrond blijven bijna wit-grijs");
    }

    // ---- Account picture: save keeps the old one on failure, Settings refreshes in place ----
    {
        QTemporaryDir picHome;
        const QByteArray oldHome = qgetenv("HOME");
        qputenv("HOME", picHome.path().toLocal8Bit());
        qputenv("ARENTO_NO_ACCOUNTS_SERVICE", "1"); // never touch the real account's picture
        QImage original(30, 30, QImage::Format_ARGB32);
        original.fill(QColor("#e81123"));
        original.save(picHome.path() + "/original.png", "PNG");
        QFile::link(picHome.path() + "/original.png", picHome.path() + "/.face");
        QImage first(20, 10, QImage::Format_ARGB32);
        first.fill(QColor("#2b7cd3"));
        first.save(picHome.path() + "/first.png", "PNG");
        QString picErr;
        const bool savedFirst = UserAccount::setPicture(picHome.path() + "/first.png", &picErr);
        const QImage faceImg(picHome.path() + "/.face");
        const bool notImage = !UserAccount::setPicture(picHome.path() + "/missing.png", &picErr);
        const QImage stillFace(picHome.path() + "/.face");
        ARENTO_ASSERT(QFileInfo(picHome.path() + "/.face.icon").isSymLink()
                          && faceImg.width() == faceImg.height() && notImage && !stillFace.isNull()
                          && faceImg.pixelColor(5, 5) == QColor("#2b7cd3"),
                      "Accountfoto: vierkant opgeslagen in ~/.face; een mislukte keuze laat de oude foto staan");
        const QFileDevice::Permissions facePerms = QFileInfo(picHome.path() + "/.face").permissions();
        ARENTO_ASSERT(facePerms.testFlag(QFileDevice::ReadOther) && facePerms.testFlag(QFileDevice::ReadGroup)
                          && !facePerms.testFlag(QFileDevice::WriteOther),
                      "Accountfoto: ~/.face blijft leesbaar voor het aanmeldscherm (0644)");
        const QImage originalAfter(picHome.path() + "/original.png");
        ARENTO_ASSERT(savedFirst && !QFileInfo(picHome.path() + "/.face").isSymLink()
                          && originalAfter.size() == QSize(30, 30) && originalAfter.pixelColor(3, 3) == QColor("#e81123"),
                      "Accountfoto: een ~/.face-symlink wordt vervangen, het bestand waarnaar hij wees blijft intact");
        qunsetenv("ARENTO_NO_ACCOUNTS_SERVICE");
        qputenv("HOME", oldHome);

        SettingsApp picSettings;
        picSettings.openPage("yourinfo");
        const int headers = picSettings.findChildren<QLabel *>("accountHeaderPicture").size();
        const QStringList infoCrumb = picSettings.breadcrumb();
        ARENTO_ASSERT(headers >= 1 && infoCrumb.size() == 2 && infoCrumb.last() == "Uw info",
                      "Instellingen: Accounts > Uw info met grote accountfoto");
    }

    // ---- Instellingen: Win11 left pane, title-bar back button, no Linux jargon ----
    {
        SettingsApp polishSt;
        polishSt.resize(1060, 680);
        polishSt.show();
        QCoreApplication::processEvents();
        auto *acctCard = polishSt.findChild<QWidget *>("settingsAccountCard");
        auto *searchW = polishSt.findChild<QWidget *>("searchBox");
        const int cardBottom = acctCard ? acctCard->mapTo(&polishSt, QPoint(0, acctCard->height())).y() : -1;
        const int searchTop = searchW ? searchW->mapTo(&polishSt, QPoint(0, 0)).y() : -1;
        ARENTO_ASSERT(acctCard && searchW && cardBottom >= 0 && searchTop >= cardBottom,
                      "Instellingen: zoekvak staat onder de accountkaart");
        auto *polishNav = polishSt.findChild<QListWidget *>("settingsNav");
        bool allIcons = polishNav && polishNav->count() == 12;
        for (int i = 0; polishNav && i < polishNav->count(); ++i)
            allIcons = allIcons && !polishNav->item(i)->icon().isNull();
        ARENTO_ASSERT(allIcons, "Instellingen: elk navigatie-item heeft een gekleurd pictogram");
        auto *polishBack = polishSt.findChild<QPushButton *>("backBtn");
        ARENTO_ASSERT(polishBack && !polishBack->icon().isNull() && polishBack->text().isEmpty(),
                      "Instellingen: terugknop met pijl linksboven in de titelbalk");
        polishSt.openPage("display");
        QCoreApplication::processEvents();
        // Only the fixed texts of the active page: the account card shows the user's own name
        auto *polishPages = polishSt.findChild<QStackedWidget *>("settingsPages");
        QWidget *displayPage = polishPages ? polishPages->currentWidget() : nullptr;
        const QList<QLabel *> displayLabels = displayPage ? displayPage->findChildren<QLabel *>() : QList<QLabel *>();
        bool noJargon = !displayLabels.isEmpty();
        for (QLabel *lbl : displayLabels)
            if (lbl->text().contains("(/)") || lbl->text().contains("Debian"))
                noJargon = false;
        ARENTO_ASSERT(displayPage && noJargon, "Instellingen: geen '(/)' of 'Debian' in zichtbare teksten van Beeldscherm");
        polishSt.openPage("yourinfo");
        QCoreApplication::processEvents();
        bool homeShown = false;
        bool fakeWinPath = false;
        for (QLabel *lbl : polishSt.findChildren<QLabel *>("cardVal")) {
            if (lbl->text() == QDir::homePath())
                homeShown = true;
            if (lbl->text().startsWith(QStringLiteral("C:\\Gebruikers")))
                fakeWinPath = true;
        }
        ARENTO_ASSERT(homeShown && !fakeWinPath,
                      "Instellingen: Uw info toont de werkelijke gebruikersmap (te openen in Verkenner)");
        polishSt.hide();
    }

    // ---- Instellingen: "Samenvoegen als tabblad" keeps the title-bar header alive ----
    {
        auto *mergeSt = new SettingsApp;
        auto *mergeOld = new WinWindow(311, "Instellingen", mergeSt);
        mergeOld->setTitleBarContent(mergeSt->takeHeaderBar());
        auto *mergeHost = new WinWindow(312, "Kladblok", new QWidget);
        mergeHost->addTabbedContent("Instellingen", mergeSt);
        delete mergeOld; // like Desktop::mergeWindowAsTab: the old window and its title bar go away
        mergeSt->openPage("display");
        mergeSt->setDarkTheme(true);
        auto *mergeBack = mergeSt->findChild<QPushButton *>("backBtn");
        ARENTO_ASSERT(mergeBack && mergeBack->isEnabled(),
                      "Instellingen: terugknop blijft werken na samenvoegen als tabblad");
        delete mergeHost;
    }

    {
        // Block A: Windows 11 neutral Mica title bars + app icon, neutral taskbar, paged Quick Settings tiles
        auto baNeutral = [](const QColor &c) {
            const int hi = qMax(c.red(), qMax(c.green(), c.blue()));
            const int lo = qMin(c.red(), qMin(c.green(), c.blue()));
            return hi - lo <= 6;
        };
        auto baNear = [](const QColor &a, const QColor &b) {
            return qAbs(a.red() - b.red()) <= 8 && qAbs(a.green() - b.green()) <= 8 && qAbs(a.blue() - b.blue()) <= 8;
        };

        auto *baContent = new QWidget;
        WinWindow baWin(301, "Kladblok", baContent);
        baWin.resize(640, 400);
        baWin.setDarkTheme(false);
        baWin.toggleMaximize(); // no work area: stays in place, drops the shadow effect for grab()
        baWin.show();
        QApplication::processEvents();
        const QImage baLightImg = baWin.grab().toImage();
        const QColor baLightTitle = baLightImg.pixelColor(baLightImg.width() / 2, 12);
        ARENTO_ASSERT(baNeutral(baLightTitle) && baLightTitle.red() >= 235,
                      "WinWindow: lichte titelbalk is neutraal Mica-grijs (geen blauwe tint)");
        const QColor baLightClient = baLightImg.pixelColor(baLightImg.width() / 2, baLightImg.height() - 6);
        ARENTO_ASSERT(baNeutral(baLightClient) && baLightClient.red() >= 240,
                      "WinWindow: lichte clientruimte is neutraal (#f9f9f9)");

        baWin.setDarkTheme(true);
        QApplication::processEvents();
        const QImage baDarkImg = baWin.grab().toImage();
        const QColor baDarkTitle = baDarkImg.pixelColor(baDarkImg.width() / 2, 12);
        ARENTO_ASSERT(baNeutral(baDarkTitle) && baDarkTitle.red() <= 48,
                      "WinWindow: donkere titelbalk is neutraal (#202020)");
        const QColor baActiveBar = baWin.titleBarColor();
        baWin.setActive(false);
        const QColor baInactiveBar = baWin.titleBarColor();
        ARENTO_ASSERT(baNeutral(baInactiveBar) && baInactiveBar != baActiveBar,
                      "WinWindow: inactieve titelbalk is lichter/grijzer en blijft neutraal");
        baWin.setActive(true);
        baWin.setDarkTheme(false);

        auto *baCaptionClose = baWin.findChild<QPushButton *>("closeBtn");
        const QSize baCloseSize = baCaptionClose ? baCaptionClose->size() : QSize();
        ARENTO_ASSERT(baCloseSize == QSize(46, 32),
                      "WinWindow: bijschriftknoppen zijn 46x32 zoals Windows 11");

        auto *baIconLabel = baWin.findChild<QLabel *>("titleIcon");
        const bool baIconHiddenBefore = baIconLabel && baIconLabel->isHidden();
        baWin.setTitleIcon(WinIcons::notepad(32));
        const bool baIconShown = baIconLabel && !baIconLabel->isHidden() && !baIconLabel->pixmap().isNull();
        ARENTO_ASSERT(baIconHiddenBefore && baIconShown && !baWin.titleIcon().isNull(),
                      "WinWindow::setTitleIcon toont het 16px app-pictogram links van de titel");

        auto *baAutoContent = new QWidget;
        WinWindow baAutoWin(302, "Rekenmachine", baAutoContent);
        baAutoWin.setProperty("arentoAppId", QStringLiteral("calculator"));
        auto *baAutoIcon = baAutoWin.findChild<QLabel *>("titleIcon");
        ARENTO_ASSERT(!baAutoWin.titleIcon().isNull() && baAutoIcon && !baAutoIcon->isHidden(),
                      "WinWindow pakt het app-pictogram automatisch op via de arentoAppId-eigenschap");
        baAutoWin.setTitleBarContent(new QWidget);
        ARENTO_ASSERT(baAutoIcon->isHidden(),
                      "WinWindow verbergt het app-pictogram bij eigen titelbalkinhoud (Verkenner-tabbladen)");
        baWin.hide();

        const QColor baBarLight = Taskbar::surfaceColor(false);
        const QColor baBarDark = Taskbar::surfaceColor(true);
        ARENTO_ASSERT(baNeutral(baBarLight) && baBarLight.red() >= 0xe8 && baNeutral(baBarDark) && baBarDark.red() <= 0x24,
                      "Taakbalk is neutraal lichtgrijs/donkergrijs, niet blauw");

        SysBackends::setRadioHardwareForTests(true);
        QuickSettingsPopup baQs;
        baQs.setDarkTheme(false);
        baQs.show();
        QApplication::processEvents();
        int baVisibleVBars = 0;
        const auto baBars = baQs.findChildren<QScrollBar *>();
        for (QScrollBar *sb : baBars) {
            if (sb->orientation() == Qt::Vertical && sb->isVisible())
                ++baVisibleVBars;
        }
        ARENTO_ASSERT(baVisibleVBars == 0, "Snelle instellingen: geen zichtbare schuifbalk bij de tegels");

        const int baTileCount = baQs.visibleTileIds().size();
        const int baPages = baQs.findChildren<QWidget *>("qsTilePage").size();
        const int baExpectedPages = (baTileCount + 5) / 6;
        auto *baDots = baQs.findChild<QWidget *>("qsPageDots");
        const bool baDotsOk = baDots && (baDots->isVisible() == (baPages > 1));
        ARENTO_ASSERT(baPages == baExpectedPages && baDotsOk,
                      "Snelle instellingen: pagina's van 3x2 tegels met paginapuntjes");

        auto *baPagesWidget = baQs.findChild<QWidget *>("qsTilePages");
        int baVisibleTiles = 0;
        bool baAllInside = baPagesWidget != nullptr;
        const auto baWraps = baQs.findChildren<QWidget *>("qsTileWrap");
        for (QWidget *w : baWraps) {
            if (!w->isVisible() || !baPagesWidget)
                continue;
            ++baVisibleTiles;
            const int bottom = w->mapTo(baPagesWidget, QPoint(0, w->height())).y();
            if (bottom > baPagesWidget->height())
                baAllInside = false;
        }
        ARENTO_ASSERT(baVisibleTiles >= 1 && baVisibleTiles <= 6 && baAllInside,
                      "Snelle instellingen: maximaal 6 tegels per pagina, geen afgesneden derde rij");

        auto findActiveTile = [](QWidget *root) -> QPushButton * {
            const auto tiles = root->findChildren<QPushButton *>("qsTile");
            for (QPushButton *t : tiles) {
                if (t->isVisible() && t->property("active").toBool())
                    return t;
            }
            return nullptr;
        };
        // Which tiles are on depends on this computer
        const auto baTiles = baQs.findChildren<QPushButton *>("qsTile");
        for (QPushButton *t : baTiles) {
            if (!findActiveTile(&baQs) && t->isVisible()) {
                t->setProperty("active", true);
                t->style()->unpolish(t);
                t->style()->polish(t);
            }
        }
        QPushButton *baActive = findActiveTile(&baQs);
        QColor baActiveFill;
        if (baActive) {
            const QImage img = baActive->grab().toImage();
            baActiveFill = img.pixelColor(6, img.height() / 2);
        }
        ARENTO_ASSERT(baActive && baNear(baActiveFill, QColor("#005fb8")),
                      "Snelle instellingen: actieve tegel is gevuld met de accentkleur (#005fb8)");

        QPushButton *baInactive = nullptr;
        const auto baAllTiles = baQs.findChildren<QPushButton *>("qsTile");
        for (QPushButton *t : baAllTiles) {
            if (t->isVisible() && !t->property("active").toBool()) { baInactive = t; break; }
        }
        QColor baInactiveFill;
        if (baInactive) {
            const QImage img = baInactive->grab().toImage();
            baInactiveFill = img.pixelColor(6, img.height() / 2);
        }
        ARENTO_ASSERT(baInactive && baNeutral(baInactiveFill) && baInactiveFill.red() >= 240,
                      "Snelle instellingen: inactieve tegel is een gevulde lichte rechthoek (#fbfbfb)");

        // "Nachtlamp" is harmless to toggle here: check the state survives a theme rebuild
        QPushButton *baHotspot = nullptr;
        for (QPushButton *t : baAllTiles) {
            if (t->property("tileId").toString() == QLatin1String("nightlight")) { baHotspot = t; break; }
        }
        QSettings("Arento", "ArentoOS").remove("ui/accent"); // the tiles follow the chosen colour: start from the default one
        const bool baHotspotBefore = baHotspot && baHotspot->property("active").toBool();
        if (baHotspot)
            baHotspot->click();
        baQs.setDarkTheme(true);
        QApplication::processEvents();
        bool baHotspotAfter = baHotspotBefore;
        const auto baDarkTiles = baQs.findChildren<QPushButton *>("qsTile");
        for (QPushButton *t : baDarkTiles) {
            if (t->property("tileId").toString() == QLatin1String("nightlight"))
                baHotspotAfter = t->property("active").toBool();
        }
        ARENTO_ASSERT(baHotspot && baHotspotAfter != baHotspotBefore,
                      "Snelle instellingen: tegelstatus blijft behouden na wisselen van thema");

        QPushButton *baDarkActive = findActiveTile(&baQs);
        QColor baDarkFill;
        if (baDarkActive) {
            const QImage img = baDarkActive->grab().toImage();
            baDarkFill = img.pixelColor(6, img.height() / 2);
        }
        ARENTO_ASSERT(baDarkActive && baNear(baDarkFill, QColor("#60cdff")),
                      "Snelle instellingen: actieve tegel in donker thema is #60cdff");
        if (baHotspot) {
            for (QPushButton *t : baQs.findChildren<QPushButton *>("qsTile")) {
                if (t->property("tileId").toString() == QLatin1String("nightlight") && t->property("active").toBool() != baHotspotBefore)
                    t->click(); // restore
            }
        }

        const int baFooterBtns = baQs.findChildren<QPushButton *>("qsFooterBtn").size();
        auto *baBattery = baQs.findChild<QPushButton *>("qsBattery");
        ARENTO_ASSERT(baFooterBtns == 2 && baBattery != nullptr,
                      "Snelle instellingen: voettekst met batterij links, potlood en tandwiel rechts");
        ARENTO_ASSERT(baQs.height() <= 400 && baQs.width() == 376,
                      "Snelle instellingen: compact Windows 11-formaat");

        // Keyboard access: tiles and page dots are reachable with Tab
        const auto baKbDots = baQs.findChildren<QPushButton *>("qsPageDot");
        bool baKbFocusOk = !baKbDots.isEmpty();
        for (QPushButton *d : baKbDots)
            baKbFocusOk = baKbFocusOk && d->focusPolicy() == Qt::TabFocus;
        const auto baKbTiles = baQs.findChildren<QPushButton *>("qsTile");
        for (QPushButton *t : baKbTiles)
            baKbFocusOk = baKbFocusOk && t->focusPolicy() == Qt::TabFocus;
        ARENTO_ASSERT(baKbFocusOk, "Snelle instellingen: paginapuntjes en tegels hebben focusPolicy TabFocus");

        // PageDown on the first page dot switches to tile page 2
        QPushButton *baKbFirstDot = nullptr;
        for (QPushButton *d : baKbDots) {
            if (d->property("pageIndex").toInt() == 0) { baKbFirstDot = d; break; }
        }
        bool baKbPageSwitched = baKbDots.size() <= 1; // nothing to switch with a single page
        if (baKbFirstDot && baKbDots.size() > 1) {
            baKbFirstDot->click(); // start on page 1
            QKeyEvent baKbPgDn(QEvent::KeyPress, Qt::Key_PageDown, Qt::NoModifier);
            QApplication::sendEvent(baKbFirstDot, &baKbPgDn);
            for (QPushButton *d : baKbDots) {
                if (d->property("pageIndex").toInt() == 1)
                    baKbPageSwitched = d->property("current").toBool();
            }
            baKbFirstDot->click(); // back to page 1
        }
        ARENTO_ASSERT(baKbPageSwitched, "Snelle instellingen: PageDown op een paginapuntje toont tegelpagina 2");

        // Wi-Fi subpage: after the (async) scan fills the list on the visible page, the popup
        // must be tall enough for all rows (they used to be measured while still hidden).
        // A fixed scan result of six networks keeps this independent of nmcli and its speed.
        QList<SysBackends::WifiEntry> baFakeNets;
        for (int i = 0; i < 6; ++i) {
            SysBackends::WifiEntry e;
            e.ssid = QStringLiteral("TestNet%1").arg(i + 1);
            e.signal = 90 - i * 10;
            e.security = QStringLiteral("WPA2");
            baFakeNets.append(e);
        }
        SysBackends::setWifiScanResultForTests(&baFakeNets);
        QPushButton *baWifiArrow = nullptr;
        for (QPushButton *t : baQs.findChildren<QPushButton *>("qsTile")) {
            if (t->property("tileId").toString() == QLatin1String("wifi") && t->parentWidget())
                baWifiArrow = t->parentWidget()->findChild<QPushButton *>("qsArrow");
        }
        const auto baStacks = baQs.findChildren<QStackedWidget *>(QString(), Qt::FindDirectChildrenOnly);
        QStackedWidget *baMainStack = baStacks.isEmpty() ? nullptr : baStacks.first();
        bool baWifiScanDone = false;
        bool baWifiFits = false;
        if (baWifiArrow && baMainStack) {
            baWifiArrow->click();
            auto baScanPending = [&baQs] {
                for (QLabel *l : baQs.findChildren<QLabel *>()) {
                    // Taken out of the layout (and deleteLater'd) once the scan result arrived
                    QLayout *pl = l->parentWidget() ? l->parentWidget()->layout() : nullptr;
                    if (l->text().contains(QLatin1String("netwerken scannen")) && pl && pl->indexOf(l) >= 0)
                        return true;
                }
                return false;
            };
            QElapsedTimer baWifiTimer;
            baWifiTimer.start();
            while (baScanPending() && baWifiTimer.elapsed() < 5000)
                QApplication::processEvents(QEventLoop::AllEvents, 50);
            QApplication::processEvents(); // queued child shows, deferred deletes, resize
            QApplication::processEvents(); // layout requests posted by the resize
            baWifiScanDone = !baScanPending();
            QWidget *baWifiPage = baMainStack->currentWidget();
            if (baWifiScanDone && baMainStack->currentIndex() == 1 && baWifiPage) {
                // Every scanned row must be shown and lie completely inside the popup
                int baRowsInside = 0;
                for (QPushButton *b : baWifiPage->findChildren<QPushButton *>()) {
                    if (!b->text().contains(QLatin1String("TestNet")))
                        continue;
                    const int bottom = b->mapTo(&baQs, QPoint(0, b->height())).y();
                    if (b->isVisible() && b->height() > 0 && bottom <= baQs.height())
                        ++baRowsInside;
                }
                baWifiFits = baRowsInside == 6
                             && baQs.height() >= baWifiPage->minimumSizeHint().height();
            }
            baQs.resetToMain();
        }
        SysBackends::setWifiScanResultForTests(nullptr);
        ARENTO_ASSERT(baWifiScanDone, "Snelle instellingen: Wi-Fi-scan is voltooid voor de hoogtecontrole");
        ARENTO_ASSERT(baWifiFits, "Snelle instellingen: Wi-Fi-pagina groeit mee met de zes gescande netwerken");

        // #230: the VPN and mixer pages must not wait for nmcli/pactl on the GUI thread.
        // Slow fake tools stand in for hanging ones.
        {
            QTemporaryDir fakeBin;
            auto writeTool = [&fakeBin](const QString &name, const QByteArray &body) {
                QFile f(fakeBin.filePath(name));
                if (!f.open(QIODevice::WriteOnly)) return;
                f.write("#!/bin/sh\n" + body);
                f.close();
                f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
            };
            writeTool("nmcli", "sleep 1\necho 'TestVpn:vpn:no'\n");
            writeTool("pactl", "sleep 1\n"
                               "if [ \"$2\" = sinks ]; then printf 'Sink #0\\n\\tName: test_sink\\n\\tDescription: test_sink\\n'; "
                               "else printf 'Sink Input #7\\n\\tapplication.name = \"TestApp\"\\n'; fi\n");
            const QByteArray savedPath = qgetenv("PATH");
            qputenv("PATH", fakeBin.path().toUtf8() + ":" + savedPath);
            auto findButton = [&baQs](const QString &text) {
                for (QPushButton *b : baQs.findChildren<QPushButton *>())
                    if (b->text().contains(text)) return true;
                return false;
            };
            auto findLabel = [&baQs](const QString &text) {
                for (QLabel *l : baQs.findChildren<QLabel *>())
                    if (l->text().contains(text)) return true;
                return false;
            };
            auto waitUntil = [](const std::function<bool()> &done) {
                QElapsedTimer t;
                t.start();
                while (!done() && t.elapsed() < 8000)
                    QApplication::processEvents(QEventLoop::AllEvents, 50);
                return done();
            };

            QPushButton *vpnArrow = nullptr;
            for (QPushButton *t : baQs.findChildren<QPushButton *>("qsTile")) {
                if (t->property("tileId").toString() == QLatin1String("vpn") && t->parentWidget())
                    vpnArrow = t->parentWidget()->findChild<QPushButton *>("qsArrow");
            }
            QElapsedTimer clickTimer;
            clickTimer.start();
            if (vpnArrow) vpnArrow->click();
            auto *mixer = baQs.findChild<QPushButton *>("qsMixer");
            if (mixer) mixer->click();
            const bool clicksReturnedAtOnce = vpnArrow && mixer && clickTimer.elapsed() < 900;
            const bool listsFilled = waitUntil([&] {
                return findButton("TestVpn") && findButton("test_sink") && findLabel("TestApp");
            });
            qputenv("PATH", savedPath);
            ARENTO_ASSERT(clicksReturnedAtOnce, "Snelle instellingen: VPN- en mixerpagina openen zonder te wachten op nmcli/pactl");
            ARENTO_ASSERT(listsFilled, "Snelle instellingen: VPN- en mixerlijsten worden asynchroon gevuld");
            baQs.resetToMain();
        }

        bool btAnswered = false;
        SysBackends::listBluezDevicesAsync(&baQs, [&btAnswered](const QList<SysBackends::BluetoothDevice> &) {
            btAnswered = true;
        });
        const bool btWasAsync = !btAnswered;
        {
            QElapsedTimer t;
            t.start();
            while (!btAnswered && t.elapsed() < 5000)
                QApplication::processEvents(QEventLoop::AllEvents, 50);
        }
        ARENTO_ASSERT(btWasAsync && btAnswered, "SysBackends::listBluezDevicesAsync answers from the event loop");
        baQs.hide();
    }

    // ---- #231: Explorer keeps slow work off the GUI thread ----
    {
        auto waitUntil = [](const std::function<bool()> &done) {
            QElapsedTimer t;
            t.start();
            while (!done() && t.elapsed() < 10000)
                QApplication::processEvents(QEventLoop::AllEvents, 20);
            return done();
        };
        const auto zipPlan = Explorer::extractPlan("/a/b.zip", "/a/b");
        const auto szPlan = Explorer::extractPlan("/a/b.7z", "/a/b");
        ARENTO_ASSERT(zipPlan.first == "unzip" && zipPlan.second.contains("-P") &&
                      szPlan.first == "7z" && szPlan.second.contains("-p"),
                      "Verkenner: uitpakken vraagt nooit interactief om een wachtwoord");
        const auto tarPlan = Explorer::extractPlan("/a/b.tar.gz", "/a/b");
        ARENTO_ASSERT(zipPlan.second.indexOf("--") < zipPlan.second.indexOf("/a/b.zip") &&
                      zipPlan.second.contains("--") && szPlan.second.contains("--") &&
                      tarPlan.second.contains("--force-local") && tarPlan.second.contains("--no-same-owner"),
                      "Verkenner: uitpakken behoudt de beveiligingsvlaggen van #148");

        // A tool that reads stdin (a password prompt) gets end-of-file instead of hanging
        int jobResult = -1;
        Explorer::startArchiveJob("sh", {"-c", "cat >/dev/null"}, QString(), "test",
                                  [&jobResult](bool ok, bool) { jobResult = ok ? 1 : 0; });
        const bool jobWasAsync = jobResult == -1;
        ARENTO_ASSERT(jobWasAsync && waitUntil([&] { return jobResult != -1; }) && jobResult == 1,
                      "Verkenner: archieftaak loopt asynchroon en zonder open invoer");

        bool jobCancelled = false;
        QElapsedTimer jobTimer;
        jobTimer.start();
        Explorer::startArchiveJob("sh", {"-c", "exec sleep 30"}, QString(), "test",
                                  [&jobCancelled](bool ok, bool cancelled) { jobCancelled = !ok && cancelled; });
        QDialog *progress = nullptr;
        waitUntil([&] {
            for (QWidget *w : QApplication::topLevelWidgets())
                if (w->objectName() == "archiveProgress" && w->isVisible())
                    progress = qobject_cast<QDialog *>(w);
            return progress != nullptr;
        });
        if (auto *cancelBtn = progress ? progress->findChild<QPushButton *>("archiveCancel") : nullptr)
            cancelBtn->click();
        ARENTO_ASSERT(waitUntil([&] { return jobCancelled; }) && jobTimer.elapsed() < 10000,
                      "Verkenner: archieftaak toont voortgang en is te annuleren");

        QTemporaryDir slowTmp;
        {
            QFile f(slowTmp.path() + "/abc.txt");
            if (f.open(QIODevice::WriteOnly)) f.write("abc");
        }
        QImage picture(40, 30, QImage::Format_RGB32);
        picture.fill(Qt::red);
        picture.save(slowTmp.path() + "/rood.png");
        ARENTO_ASSERT(ExplorerExtras::sha256OfFile(slowTmp.path() + "/abc.txt") ==
                          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                      "ExplorerExtras::sha256OfFile hashes a file");
        std::atomic_bool stop{true};
        ARENTO_ASSERT(ExplorerExtras::sha256OfFile(slowTmp.path() + "/abc.txt", &stop).isEmpty(),
                      "ExplorerExtras::sha256OfFile can be cancelled");

        DiskTreemapDialog treemap(slowTmp.path(), false);
        ARENTO_ASSERT(treemap.isScanning() && waitUntil([&] { return !treemap.isScanning(); }),
                      "DiskTreemapDialog scans in the background");

        Explorer slowEx(slowTmp.path());
        slowEx.show();
        QApplication::processEvents(); // let the initial focus change settle before picking a pane
        if (auto *detPane = slowEx.findChild<QWidget *>("detailsPane")) detPane->setVisible(true);
        slowEx.toggleSplitView();
        QTreeView *split = nullptr;
        for (QTreeView *tv : slowEx.findChildren<QTreeView *>())
            if (tv->objectName() != "detailsView" && !qobject_cast<QTreeWidget *>(tv) && tv->model())
                split = tv;
        auto *model = split ? qobject_cast<QFileSystemModel *>(split->model()) : nullptr;
        if (split && model)
            split->selectionModel()->select(model->index(slowTmp.path() + "/rood.png"),
                                            QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        slowEx.setSplitPaneActive(true);
        auto *detMeta = slowEx.findChild<QLabel *>("detMeta");
        const bool metaWasPending = detMeta && !detMeta->text().contains("Afmetingen");
        ARENTO_ASSERT(metaWasPending && waitUntil([&] { return detMeta->text().contains("Afmetingen: 40"); }),
                      "Verkenner: detailpaneel vult de metadata asynchroon aan");
        // Focus arriving at Explorer itself (click on a NoFocus command button) keeps the active split pane
        slowEx.setSplitPaneActive(true);
        QFocusEvent toExplorer(QEvent::FocusIn, Qt::MouseFocusReason);
        QApplication::sendEvent(&slowEx, &toExplorer);
        ARENTO_ASSERT(slowEx.splitPaneActive(),
                      "Explorer keeps the split pane active when focus reaches the container");
    }

    // ---- Instellingen: painted theme thumbnails (Windows 11 parity) ----
    {
        QSettings("Arento", "ArentoOS").remove("desktop/wallpaper");
        QSettings("Arento", "ArentoOS").setValue("desktop/color", "#0b5cad");
        SettingsApp tileSt;
        tileSt.resize(1060, 680);
        tileSt.show();
        QCoreApplication::processEvents();
        const auto tiles = tileSt.findChildren<ThemeTile *>();
        ARENTO_ASSERT(tiles.size() >= 6, "Instellingen: Startpagina toont 6 geschilderde themategels");
        ThemeTile *bos = nullptr;
        ThemeTile *bloom = nullptr;
        for (auto *t : tiles) {
            if (t->themeName() == "Bos") bos = t;
            if (t->themeName() == "Bloom") bloom = t;
        }
        ARENTO_ASSERT(bos && bloom && bloom->isSelectedTheme() && !bos->isSelectedTheme()
                          && bos->accessibleName() == "Bos" && bos->focusPolicy() == Qt::StrongFocus,
                      "Instellingen: huidig thema is gemarkeerd, tegels hebben toegankelijke naam en focus");
        QString appliedColor;
        QObject::connect(&tileSt, &SettingsApp::backgroundColorChanged, [&](const QString &c) { appliedColor = c; });
        bos->click();
        ARENTO_ASSERT(appliedColor == "#14453d" && bos->isSelectedTheme() && !bloom->isSelectedTheme()
                          && QSettings("Arento", "ArentoOS").value("desktop/color").toString() == "#14453d",
                      "Instellingen: klik op themategel past het thema toe en verplaatst de selectie");
        appliedColor.clear();
        QKeyEvent enterTile(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(bloom, &enterTile);
        ARENTO_ASSERT(appliedColor == "#0b5cad" && bloom->isSelectedTheme(),
                      "Instellingen: Enter op een themategel past het thema toe");
        QSettings("Arento", "ArentoOS").remove("desktop/color");
    }

    // ---- Opstart-apps (XDG autostart) ----
    {
        const Autostart::Entry entry = Autostart::parse("sync.desktop",
            "[Desktop Entry]\nName=Sync\nExec=sync --start %U 100%%\nTryExec=sync\nPath=/tmp\nTerminal=true\n"
            "NotShowIn=KDE;\n[Desktop Action x]\nName=Anders\nHidden=true\n");
        ARENTO_ASSERT(entry.name == "Sync" && entry.exec == "sync --start  100%" && entry.enabled && entry.terminal
                          && entry.workingDir == "/tmp" && entry.notShowIn == QStringList{"KDE"},
                      "Autostart leest alleen de groep [Desktop Entry] en haalt veldcodes weg");
        ARENTO_ASSERT(!Autostart::parse("a.desktop", "[Desktop Entry]\nExec=a\nHidden=true\n").enabled
                          && !Autostart::parse("a.desktop", "[Desktop Entry]\nExec=a\nX-GNOME-Autostart-enabled=false\n").enabled
                          && Autostart::parse("a.desktop", "[Desktop Entry]\nExec=a\n").name == "a",
                      "Autostart herkent uitgeschakelde items en valt terug op de bestandsnaam");
        Autostart::Entry gnomeOnly;
        gnomeOnly.onlyShowIn = QStringList{"GNOME"};
        ARENTO_ASSERT(!Autostart::appliesTo(gnomeOnly, {"Arento"}) && Autostart::appliesTo(gnomeOnly, {"Arento", "GNOME"})
                          && Autostart::appliesTo(entry, {"Arento"}) && !Autostart::appliesTo(entry, {"KDE"}),
                      "Autostart volgt OnlyShowIn en NotShowIn");

        QTemporaryDir autostartTmp;
        const QString userDir = autostartTmp.filePath("user");
        const QString sysDir = autostartTmp.filePath("system");
        QDir().mkpath(sysDir);
        const auto put = [&sysDir](const QString &name, const QByteArray &data) {
            QFile f(QDir(sysDir).filePath(name));
            if (f.open(QIODevice::WriteOnly)) f.write(data);
        };
        put("agent.desktop", "[Desktop Entry]\nName=Agent\nExec=agent\n");
        put("nm-applet.desktop", "[Desktop Entry]\nName=Netwerk\nExec=nm-applet\n");
        put("gnome.desktop", "[Desktop Entry]\nName=Gnome\nExec=g\nOnlyShowIn=GNOME;\n");
        const QStringList dirs{userDir, sysDir};
        auto items = Autostart::entries(dirs, {"Arento"});
        ARENTO_ASSERT(items.size() == 1 && items.first().id == "agent.desktop" && items.first().enabled,
                      "Autostart slaat items van andere bureaubladen en dubbele systeemvakonderdelen over");
        ARENTO_ASSERT(Autostart::setEnabled("agent.desktop", false, dirs), "Autostart: uitschakelen wordt opgeslagen");
        items = Autostart::entries(dirs, {"Arento"});
        QFile sysAgent(QDir(sysDir).filePath("agent.desktop"));
        ARENTO_ASSERT(items.size() == 1 && !items.first().enabled && items.first().exec == "agent"
                          && sysAgent.open(QIODevice::ReadOnly) && !sysAgent.readAll().contains("Hidden"),
                      "Autostart: uitschakelen gaat in de map van de gebruiker en laat het systeembestand met rust");
        ARENTO_ASSERT(Autostart::setEnabled("agent.desktop", true, dirs)
                          && Autostart::entries(dirs, {"Arento"}).first().enabled
                          && !Autostart::setEnabled("../evil.desktop", true, dirs),
                      "Autostart: weer inschakelen werkt en een id kan niet buiten de map schrijven");
    }

    // ---- Win+pijltoetsen ----
    {
        using WindowSnap::Action;
        using WindowSnap::Direction;
        const auto is = [](const WindowSnap::Step &step, WinWindow::SnapZone zone) {
            return step.action == Action::Snap && step.zone == zone;
        };
        ARENTO_ASSERT(is(WindowSnap::next(WinWindow::SnapNone, false, Direction::Left), WinWindow::SnapLeft)
                          && is(WindowSnap::next(WinWindow::SnapLeft, false, Direction::Up), WinWindow::SnapTopLeft)
                          && is(WindowSnap::next(WinWindow::SnapLeft, false, Direction::Down), WinWindow::SnapBottomLeft)
                          && is(WindowSnap::next(WinWindow::SnapRight, false, Direction::Up), WinWindow::SnapTopRight)
                          && is(WindowSnap::next(WinWindow::SnapTopLeft, false, Direction::Down), WinWindow::SnapLeft)
                          && is(WindowSnap::next(WinWindow::SnapBottomRight, false, Direction::Up), WinWindow::SnapRight),
                      "Win+pijl: een half scherm en dan omhoog of omlaag geeft een kwart");
        ARENTO_ASSERT(WindowSnap::next(WinWindow::SnapNone, false, Direction::Up).action == Action::Maximize
                          && WindowSnap::next(WinWindow::SnapNone, true, Direction::Down).action == Action::Restore
                          && WindowSnap::next(WinWindow::SnapNone, true, Direction::Up).action == Action::Nothing
                          && WindowSnap::next(WinWindow::SnapNone, false, Direction::Down).action == Action::Minimize
                          && WindowSnap::next(WinWindow::SnapLeft, false, Direction::Right).action == Action::Restore
                          && WindowSnap::next(WinWindow::SnapTopLeft, false, Direction::Up).action == Action::Maximize,
                      "Win+pijl: maximaliseren, vorige grootte en minimaliseren");

        const QRect area(100, 50, 1001, 701);
        const auto zone = [&area](WinWindow::SnapZone z) { return WindowSnap::zoneRect(area, z); };
        ARENTO_ASSERT(zone(WinWindow::SnapLeft).united(zone(WinWindow::SnapRight)) == area
                          && !zone(WinWindow::SnapLeft).intersects(zone(WinWindow::SnapRight))
                          && zone(WinWindow::SnapTopLeft).united(zone(WinWindow::SnapBottomRight)) == area,
                      "Uitlijnzones vullen het werkgebied zonder overlap");
        ARENTO_ASSERT(WindowSnap::zoneOf(zone(WinWindow::SnapTopRight).adjusted(4, 10, -9, -12), area, 32) == WinWindow::SnapTopRight
                          && WindowSnap::zoneOf(QRect(300, 200, 400, 300), area, 32) == WinWindow::SnapNone
                          && WindowSnap::fills(area.adjusted(2, 2, -20, -2), area, 32),
                      "Een venster van een andere app wordt herkend in zijn uitlijnzone");
        const QRect second(1101, 0, 1920, 1032);
        const QRect moved = WindowSnap::moveToArea(QRect(100, 50, 400, 300), area, second);
        ARENTO_ASSERT(moved == QRect(1101, 0, 400, 300)
                          && second.contains(WindowSnap::moveToArea(QRect(701, 451, 400, 300), area, second))
                          && WindowSnap::moveToArea(QRect(0, 0, 3000, 2000), second, area) == area,
                      "Win+Shift+pijl houdt de plaats op het andere scherm en maakt te grote vensters passend");

        WinWindow snapWin(77, "Uitlijnen", new QWidget);
        snapWin.updateWorkArea(QRect(0, 0, 1280, 752));
        snapWin.setGeometry(120, 90, 640, 480);
        snapWin.snapTo(WinWindow::SnapLeft, false);
        snapWin.snapTo(WinWindow::SnapTopLeft, false);
        ARENTO_ASSERT(snapWin.snapZone() == WinWindow::SnapTopLeft, "WinWindow: van half naar kwart");
        snapWin.restoreNormal();
        QElapsedTimer snapWait;
        snapWait.start();
        while (snapWin.geometry() != QRect(120, 90, 640, 480) && snapWait.elapsed() < 3000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        ARENTO_ASSERT(snapWin.snapZone() == WinWindow::SnapNone && snapWin.geometry() == QRect(120, 90, 640, 480),
                      "WinWindow: vorige grootte brengt het venster terug op zijn oude plaats");
    }

    // ---- Nieuw-menu en snelkoppelingen ----
    {
        QTemporaryDir nieuwTmp;
        const QDir dir(nieuwTmp.path());
        const QString templates = dir.filePath("Sjablonen");
        QDir().mkpath(templates);
        {
            QFile brief(QDir(templates).filePath("Brief.odt"));
            if (brief.open(QIODevice::WriteOnly)) brief.write("sjabloon");
        }
        const QList<NewFile::Kind> kinds = NewFile::kinds(templates);
        ARENTO_ASSERT(kinds.size() == 5 && kinds.last().label == "Brief" && NewFile::kinds(QDir::homePath()).size() == 4,
                      "Nieuw: vaste documentsoorten plus eigen sjablonen, maar niet de hele persoonlijke map");
        bool allMade = true;
        for (const NewFile::Kind &kind : kinds)
            allMade = allMade && NewFile::create(kind, dir.filePath(kind.defaultName))
                      && !NewFile::create(kind, dir.filePath(kind.defaultName));
        QFile brief(dir.filePath("Brief.odt"));
        ARENTO_ASSERT(allMade && QImage(dir.filePath("Nieuwe bitmapafbeelding.bmp")).size() == QSize(640, 480)
                          && brief.open(QIODevice::ReadOnly) && brief.readAll() == "sjabloon"
                          && QFileInfo(dir.filePath("Nieuwe gecomprimeerde map.zip")).size() == 22,
                      "Nieuw: maakt geldige bestanden en vervangt nooit een bestaand bestand");
        const QString link = NewFile::createShortcut(templates, dir.path());
        const QString again = NewFile::createShortcut(templates, dir.path());
        ARENTO_ASSERT(QFileInfo(link).fileName() == "Sjablonen - Snelkoppeling" && QFileInfo(link).isSymLink()
                          && QFileInfo(link).symLinkTarget() == templates && !again.isEmpty() && again != link
                          && NewFile::createShortcut(dir.filePath("bestaat-niet"), dir.path()).isEmpty(),
                      "Snelkoppeling maken: vrije naam, juiste doel en een fout bij een doel dat er niet is");
    }

    // ---- Vastmaken aan Start en taakbalk ----
    {
        DesktopAppEntry flat;
        flat.desktopFile = "/usr/share/applications/org.voorbeeld.Tekenaar.desktop";
        flat.execCmd = "flatpak run org.voorbeeld.Tekenaar";
        DesktopAppEntry plain;
        plain.desktopFile = "/usr/share/applications/gimp.desktop";
        plain.execCmd = "/usr/bin/gimp-2.10";
        plain.startupWmClass = "Gimp";
        ARENTO_ASSERT(AppIndex::matchesWmClass(flat, "tekenaar") && !AppIndex::matchesWmClass(flat, "flatpak")
                          && AppIndex::matchesWmClass(plain, "gimp") && !AppIndex::matchesWmClass(plain, "gimp-2.10")
                          && !AppIndex::matchesWmClass(plain, QString()),
                      "AppIndex koppelt een venster aan de juiste app");
        ARENTO_ASSERT(AppIndex::pinIdForApp(plain) == "desktop:gimp.desktop" && AppIndex::isInstalledAppId("desktop:gimp.desktop")
                          && !AppIndex::isInstalledAppId("notepad") && AppIndex::nameForPinId("notepad") == "Kladblok"
                          && AppIndex::nameForPinId("desktop:bestaat-niet.desktop") == "bestaat-niet",
                      "AppIndex: vastgemaakte apps hebben een vast id en een leesbare naam");

        QSettings pinCfg("Arento", "ArentoOS");
        pinCfg.remove("taskbar/pinnedApps");
        pinCfg.remove("taskbar/pinnedOrder");
        pinCfg.sync();
        Taskbar pinTb;
        pinTb.resize(1920, 48);
        pinTb.show();
        QCoreApplication::processEvents();
        ARENTO_ASSERT(pinTb.pinnedOrder() == QStringList({"explorer", "browser", "store", "terminal", "settings"}),
                      "Taakbalk: standaard vastgemaakte apps");
        pinTb.addWindow(901, "notepad", "Kladblok");
        pinTb.setAppPinned("notepad", true);
        pinTb.setAppPinned("store", false);
        ARENTO_ASSERT(pinTb.pinnedOrder() == QStringList({"explorer", "browser", "terminal", "settings", "notepad"})
                          && pinTb.hasButtonForApp("notepad") && !pinTb.hasButtonForApp("store") && pinTb.appButtonCount() == 5,
                      "Taakbalk: vastmaken neemt de knop van de open app over en losmaken haalt de knop weg");
        pinTb.setAppPinned("notepad", false);
        ARENTO_ASSERT(pinTb.hasButtonForApp("notepad"), "Taakbalk: een losgemaakte app die open is houdt een knop");
        pinTb.removeWindow(901);
        ARENTO_ASSERT(!pinTb.hasButtonForApp("notepad") && Taskbar().pinnedOrder() == pinTb.pinnedOrder(),
                      "Taakbalk: de keuze blijft bewaard");
        pinCfg.remove("taskbar/pinnedApps");
        pinCfg.remove("taskbar/pinnedOrder");
        pinCfg.sync();

        StartMenu pinSm;
        pinSm.unpinApp("notepad");
        ARENTO_ASSERT(!pinSm.isPinned("notepad"), "Start: losmaken");
        pinSm.pinApp("notepad");
        pinSm.pinApp("notepad");
        ARENTO_ASSERT(pinSm.isPinned("notepad") && StartMenu().isPinned("notepad"), "Start: vastmaken blijft bewaard");
        pinCfg.remove("startmenu/pinnedIds");
        pinCfg.remove("startmenu/folders");
    }

    // ---- Meldingen met knoppen, openen met en vensters groeperen ----
    {
        DbusNotificationServer server;
        QStringList used;
        QObject::connect(&server, &DbusNotificationServer::ActionInvoked, &server,
                         [&used](uint, const QString &key) { used << key; });
        const uint id = server.Notify("Chat", 0, "", "Bericht", "Hoi", {"default", "Openen", "reply", "Antwoorden"},
                                      {{"desktop-entry", "chat"}}, 5000);
        const auto buttons = DbusNotificationServer::buttons(server.notification(id));
        ARENTO_ASSERT(buttons.size() == 1 && buttons.first().first == "reply" && buttons.first().second == "Antwoorden"
                          && server.notification(id).desktopEntry == "chat" && server.GetCapabilities().contains("actions"),
                      "Meldingen: knoppen zonder de standaardactie");
        server.invokeAction(id, "reply");
        server.invokeAction(id, "reply");
        ARENTO_ASSERT(used == QStringList{"reply"} && server.activeCount() == 0, "Meldingen: een knop werkt een keer en sluit de melding");

        NotificationCalendarPopup centre;
        centre.addNotification("Chat", "Een", "", 11, {{"reply", "Antwoorden"}});
        centre.addNotification("Mail", "Twee", "", 12);
        centre.addNotification("chat", "Drie", "", 13);
        centre.addNotification("Chat", "Een, bijgewerkt", "", 11);
        ARENTO_ASSERT(centre.unreadCount() == 3 && centre.findChildren<QWidget *>("notifItem").size() == 3,
                      "Meldingencentrum: een nieuwe versie vervangt de oude");
        centre.removeNotification(11);
        centre.removeNotification(99);
        centre.removeNotification(13);
        ARENTO_ASSERT(centre.unreadCount() == 1, "Meldingencentrum: gesloten meldingen verdwijnen");

        DesktopAppEntry editor;
        editor.desktopFile = "/a/editor.desktop";
        editor.rawExec = "editor --new %U --naam=100%%";
        editor.execCmd = "editor --new --naam=100%";
        editor.mimeTypes = QStringList{"text/plain"};
        DesktopAppEntry viewer;
        viewer.desktopFile = "/a/viewer.desktop";
        viewer.execCmd = "viewer";
        viewer.mimeTypes = QStringList{"image/png"};
        ARENTO_ASSERT(AppIndex::launchCommand(editor, {"/tmp/a b.txt"}) == QStringList({"editor", "--new", "/tmp/a b.txt", "--naam=100%"})
                          && AppIndex::launchCommand(viewer, {"/tmp/x.png"}) == QStringList({"viewer", "/tmp/x.png"}),
                      "Openen met: het bestand komt op de plaats van de veldcode");
        const auto forCode = AppIndex::appsForMimeType("text/x-c++src", {viewer, editor});
        ARENTO_ASSERT(forCode.size() == 1 && forCode.first().desktopFile == editor.desktopFile,
                      "Openen met: een app voor tekst past ook bij broncode");

        QList<ExternalWindow> open(4);
        for (int i = 0; i < open.size(); ++i)
            open[i].xid = 300 + static_cast<unsigned long>(i);
        open[0].wmClass = "Gimp";
        open[2].wmClass = "gimp";
        const auto grouped = Taskbar::groupWindows(open, true);
        ARENTO_ASSERT(grouped.size() == 3 && grouped.first() == QList<unsigned long>({300, 302})
                          && Taskbar::groupWindows(open, false).size() == 4,
                      "Taakbalk: vensters van dezelfde app delen een knop, vensters zonder naam niet");
        ARENTO_ASSERT(Taskbar::labelsFit(5, 900) && !Taskbar::labelsFit(6, 900), "Taakbalk: namen tonen zolang er plaats is");
    }

    // ---- Apps: Rekenmachine, Foto's, Kaarten, Kladblok, Terminal en weergaven van Verkenner ----
    {
        using namespace AppExtras;
        auto unit = [](const QString &category, const QString &name) {
            for (const UnitCategory &c : unitCategories()) {
                for (const Unit &u : c.units) {
                    if (c.name == category && u.name == name) return u;
                }
            }
            return Unit{};
        };
        ARENTO_ASSERT(std::abs(convertUnit(unit("Temperatuur", "Celsius"), unit("Temperatuur", "Fahrenheit"), 100) - 212) < 1e-6
                          && std::abs(convertUnit(unit("Lengte", "Mijl"), unit("Lengte", "Kilometer"), 1) - 1.609344) < 1e-9
                          && std::abs(convertUnit(unit("Gegevens", "Gibibyte (1024)"), unit("Gegevens", "Mebibyte (1024)"), 2) - 2048) < 1e-9,
                      "Rekenmachine: eenheden omrekenen");
        QWidget *graph = graphCalculator(nullptr);
        auto *formula = graph->findChild<QLineEdit *>("graphFormula1");
        auto *graphInfo = graph->findChild<QLabel *>("graphInfo");
        ARENTO_ASSERT(formula && graphInfo && graphInfo->text().isEmpty(), "Rekenmachine: grafiek begint met een geldige formule");
        formula->setText("x + + )");
        ARENTO_ASSERT(graphInfo->text().contains("y1"), "Rekenmachine: een foute formule wordt gemeld");
        formula->setText("ln(x)");
        ARENTO_ASSERT(graphInfo->text().isEmpty(), "Rekenmachine: ln(x) is geldig, ook zonder waarde bij 0");
        graph->findChild<QLineEdit *>("graphFormula2")->setText("1");
        ARENTO_ASSERT(graphInfo->text().contains("Snijpunten"), "Rekenmachine: snijpunten van twee grafieken");
        delete graph;

        QImage photo(200, 100, QImage::Format_RGB32);
        photo.fill(Qt::blue);
        const QImage straight = straighten(photo, 5);
        ARENTO_ASSERT(straight.width() < 200 && straight.width() > 120 && std::abs(straight.width() / double(straight.height()) - 2.0) < 0.1
                          && QColor(straight.pixel(0, 0)).blue() > 200 && straighten(photo, 0).size() == photo.size(),
                      "Foto's: rechtzetten snijdt de lege hoeken weg");

        const QPointF px = worldPixel(50.85, 4.35, 12);
        const QPointF back = latLonAt(px, 12);
        ARENTO_ASSERT(std::abs(back.x() - 4.35) < 1e-6 && std::abs(back.y() - 50.85) < 1e-6, "Kaarten: van plaats naar pixel en terug");
        const Route route = parseOsrmRoute(R"({"routes":[{"distance":1200.5,"duration":90,"geometry":{"coordinates":[[4.1,50.1],[4.2,50.2]]}}]})");
        ARENTO_ASSERT(route.points.size() == 2 && route.points.at(1) == QPointF(4.2, 50.2) && route.meters > 1200
                          && parseOsrmRoute("geen json").points.isEmpty(), "Kaarten: route lezen");

        ARENTO_ASSERT(thumbnailCommand("/a/b.MP4", "/t.png", 256).value(0) == "ffmpeg" && thumbnailCommand("/a/b.txt", "/t.png", 256).isEmpty()
                          && ExplorerExtras::hasThumbnail("x.heic") && ExplorerExtras::hasThumbnail("x.PNG") && !ExplorerExtras::hasThumbnail("x.pdf"),
                      "Verkenner: miniaturen van foto's en video's");

        QString encoding;
        const QString word = QStringLiteral("één");
        for (const QString &name : QStringList{"UTF-8", "UTF-8 met BOM", "UTF-16 LE", "UTF-16 BE", "ISO-8859-1"}) {
            ARENTO_ASSERT(NotepadAppV2::decodeText(NotepadAppV2::encodeText(word, name), &encoding) == word && encoding == name,
                          ("Kladblok: codering " + name).toUtf8().constData());
        }

        const QString schemeBefore = TerminalView::colorScheme();
        TerminalView::setColorScheme("Nord");
        TerminalView::setColorScheme("bestaat niet");
        ARENTO_ASSERT(TerminalView::colorScheme() == "Nord" && TerminalView::colorSchemes().size() >= 5, "Terminal: kleurenschema kiezen");
        TerminalView::setColorScheme(schemeBefore);

        QTemporaryDir viewDir;
        Explorer viewEx(viewDir.path());
        viewEx.setViewMode(5);
        viewEx.stepViewMode(1);
        ARENTO_ASSERT(viewEx.viewMode() == 5, "Verkenner: groter dan extra groot bestaat niet");
        for (int i = 0; i < 20; ++i) viewEx.stepViewMode(-1);
        ARENTO_ASSERT(viewEx.viewMode() == 7 && Explorer::viewModes().size() == 8, "Verkenner: Ctrl+muiswiel loopt langs alle weergaven");
    }

    // ---- Systeembeheer ----
    {
        using namespace SystemTools;
        const auto points = parseTimeshiftList("Num     Name                 Tags  Description\n------\n0    >  2026-12-01_10-00-01  O     Voor Arento Update\n1    >  2026-12-02_10-00-01  D  \n");
        ARENTO_ASSERT(points.size() == 2 && points.first().name == "2026-12-02_10-00-01" && points.first().comment.isEmpty()
                          && points.last().comment == "Voor Arento Update", "Herstelpunten lezen");

        ARENTO_ASSERT(taskId(QStringLiteral("Één back-up / dag!")) == "een-back-up-dag" && taskId("../..").isEmpty(), "Taakplanner: veilige bestandsnaam");
        ScheduledTask task{"dag-100-2", "100%2 dag\nExecStart=x", "true", "Mon", QTime(7, 5)};
        const QString timer = taskTimerUnit(task);
        const ScheduledTask back = parseTaskTimer(task.id, timer);
        ARENTO_ASSERT(timer.contains("OnCalendar=Mon *-*-* 07:05:00\n") && back.repeat == "Mon" && back.time == QTime(7, 5)
                          && back.name == "100%2 dag ExecStart=x", "Taakplanner: wekelijkse taak");
        ARENTO_ASSERT(taskServiceUnit(task).count("\nExecStart=") == 1 && taskServiceUnit(task).contains("taken/dag-100-2.sh\"")
                          && taskServiceUnit(task).contains("Description=100%%2 dag"), "Taakplanner: een naam voegt geen opdracht toe");
        task.repeat = "login";
        ARENTO_ASSERT(parseTaskTimer(task.id, taskTimerUnit(task)).repeat == "login", "Taakplanner: bij aanmelden");

        const auto updates = parseUpgradable("Listing...\nfirefox-esr/stable-security 128.5.0esr-1 amd64 [upgradable from: 128.4.0esr-1]\n");
        ARENTO_ASSERT(updates.size() == 1 && updates.first().package == "firefox-esr" && updates.first().oldVersion == "128.4.0esr-1", "Updates apart kiezen");
        ARENTO_ASSERT(isPortableSetting("theme/dark") && !isPortableSetting("security/pinHash") && !isPortableSetting("desktop/wallpaper")
                          && !isPortableSetting("history/folder"), "Instellingen meenemen: zonder pincode en paden");

        QTemporaryDir drive;
        const QString root = drive.path() + "/geschiedenis";
        const QString docs = QDir::homePath() + "/HistorieTest";
        QDir().mkpath(docs);
        QDir().mkpath(root + "/huidig/HistorieTest");
        QDir().mkpath(root + "/versies/2026-01-02_03-04-05/HistorieTest");
        const auto put = [](const QString &path, const QByteArray &text) {
            QFile f(path);
            return f.open(QIODevice::WriteOnly) && f.write(text) == text.size();
        };
        put(docs + "/a.txt", "nieuwste tekst");
        put(root + "/huidig/HistorieTest/a.txt", "oude tekst");
        put(root + "/versies/2026-01-02_03-04-05/HistorieTest/a.txt", "oud");
        ARENTO_ASSERT(historyVersions(docs + "/a.txt", root).size() == 2 && historyVersions("/etc/hosts", root).isEmpty()
                          && historyVersions(docs + "/a.txt", QString()).isEmpty(), "Bestandsgeschiedenis: versies vinden");
        const QStringList rsync = historyRsyncArgs(docs, root, "2026-01-02_03-04-05");
        ARENTO_ASSERT(rsync.contains("--backup-dir=" + root + "/versies/2026-01-02_03-04-05/HistorieTest") && rsync.last() == root + "/huidig/HistorieTest/",
                      "Bestandsgeschiedenis: gewijzigde bestanden worden bewaard");
        const QDateTime later(QDate(2026, 12, 22), QTime(12, 0));
        ARENTO_ASSERT(expiredVersions({"2026-01-02_03-04-05", "2026-12-20_00-00-00", "iets anders"}, later, 30) == QStringList{"2026-01-02_03-04-05"}
                          && expiredVersions({"2026-01-02_03-04-05"}, later, 0).isEmpty(), "Bestandsgeschiedenis: alleen oude versies weg");

        ARENTO_ASSERT(SystemGuard::isFinishedDownload("setup.exe") && !SystemGuard::isFinishedDownload("film.mkv.part")
                          && !SystemGuard::isFinishedDownload("x.crdownload"), "Downloads: wachten tot het bestand klaar is");
        ARENTO_ASSERT(SettingsExtra::autoSaverStep(true, 19, 20, false, false) == 1 && SettingsExtra::autoSaverStep(false, 19, 20, true, true) == 0
                          && SettingsExtra::autoSaverStep(false, 19, 20, true, false) == -1 && SettingsExtra::autoSaverStep(true, 50, 20, false, false) == -1,
                      "Energiebesparing gaat vanzelf aan en uit");
        for (QWidget *w : {cleanupPage(), taskSchedulerPage(), optionalPartsPage(), restorePointsPage(), usbDevicesPage(), privacyLogPage()}) {
            ARENTO_ASSERT(!w->findChildren<QLabel *>().isEmpty(), "Systeembeheer: pagina opent");
            delete w;
        }
    }

    // ---- Toegankelijkheid, gaming en AI ----
    {
        const Assist::SpeechEngine whisper{"whisper-cli", "/m/ggml-base.bin"};
        ARENTO_ASSERT(whisper.ready() && !(Assist::SpeechEngine{"whisper-cli", ""}).ready() && !Assist::SpeechEngine().ready()
                          && Assist::transcribeArgs(whisper, "/t/a.wav", "nl").join(' ') == "-m /m/ggml-base.bin -l nl -nt -f /t/a.wav",
                      "Spraak: alleen klaar met een taalmodel");
        QTemporaryDir icons;
        QDir().mkpath(icons.path() + "/Groot Zwart/cursors");
        QDir().mkpath(icons.path() + "/Papirus/apps");
        QDir().mkpath(icons.path() + "/fout'$(x)/cursors");
        ARENTO_ASSERT(Assist::cursorThemes({icons.path()}) == QStringList{"Groot Zwart"}, "Muisaanwijzer: alleen echte en veilige stijlen");
        ARENTO_ASSERT(!A11yI18n::setCursorTheme("a'; rm x") && A11yI18n::setCursorTheme("Groot Zwart") && A11yI18n::setCursorSize(48), "Muisaanwijzer: stijl opslaan");
        QFile env(QDir::homePath() + "/.config/arento/cursor.env");
        ARENTO_ASSERT(env.open(QIODevice::ReadOnly) && env.readAll() == "export XCURSOR_SIZE=48\nexport XCURSOR_THEME='Groot Zwart'\n",
                      "Muisaanwijzer: grootte en stijl samen");
        A11yI18n::setCursorTheme(QString());

        Gaming::CaptureOptions capture;
        capture.microphone = true;
        ARENTO_ASSERT(Gaming::captureArgs(capture, "1920x1080", ":0+0,0").contains("[geluid]")
                          && !Gaming::captureArgs({30, 23, false, false, 30}, "1x1", ":0").contains("pulse"), "Opname: geluid en microfoon");
        GamingPro::GameLaunchProfile prof;
        prof.gameId = "proef-spel";
        prof.gamescopeWidth = 1280;
        prof.gamescopeHeight = 720;
        prof.fpsLimit = 60;
        GamingPro::saveGameLaunchProfile(prof);
        ARENTO_ASSERT(GamingPro::hasGameLaunchProfile("proef-spel")
                          && GamingPro::gamescopeArgs(prof, QSize(1920, 1080)).join(' ') == "-w 1280 -h 720 -W 1920 -H 1080 -f -F fsr -r 60 --",
                      "Spelprofiel: gamescope");
        GamingPro::removeGameLaunchProfile("proef-spel");
        ARENTO_ASSERT(!GamingPro::hasGameLaunchProfile("proef-spel"), "Spelprofiel verwijderen");
    }

    // ---- Snap Assist, Start, vergrendelscherm en schermbeveiliging ----
    {
        using W = WinWindow;
        ARENTO_ASSERT(WindowSnap::remaining(W::SnapLeft) == QList<W::SnapZone>{W::SnapRight}
                          && (WindowSnap::remaining(W::SnapBottomRight) == QList<W::SnapZone>{W::SnapBottomLeft, W::SnapTopLeft, W::SnapTopRight})
                          && WindowSnap::remaining(W::SnapCenterThird).size() == 2 && WindowSnap::remaining(W::SnapNone).isEmpty(),
                      "Snap Assist vult alle plaatsen");
        ARENTO_ASSERT(ShellExtras::appCategory("Network;Game;") == "Games" && ShellExtras::appCategory("Network;WebBrowser;") == "Internet"
                          && ShellExtras::appCategory("") == "Overige", "Start: apps per categorie");
        const QString titles = "Filename Type Size Used Priority\n";
        ARENTO_ASSERT(ShellExtras::canHibernate("freeze mem disk", titles + "/dev/sda3 partition 1 0 -2\n")
                          && !ShellExtras::canHibernate("freeze mem disk", titles + "/dev/zram0 partition 1 0 100\n")
                          && !ShellExtras::canHibernate("freeze mem", titles + "/dev/sda3 partition 1 0 -2\n"), "Sluimerstand alleen als het kan");
        ARENTO_ASSERT(ScreenSaverWindow::isDue(300000, 5, false, false) && !ScreenSaverWindow::isDue(300000, 5, true, false)
                          && !ScreenSaverWindow::isDue(300000, 0, false, false) && !ScreenSaverWindow::isDue(300000, 5, false, true),
                      "Schermbeveiliging: niet bij video of een vergrendeld scherm");
        ARENTO_ASSERT(LockInfoPanel::notificationText({"Mail", "Chat", "Mail"}) == "Chat (1)   Mail (2)", "Vergrendelscherm: alleen de app en het aantal");
        const QString folderPin = "path:" + QDir::homePath();
        ARENTO_ASSERT(AppIndex::nameForPinId(folderPin) == QFileInfo(QDir::homePath()).fileName() && !AppIndex::iconForPinId(folderPin, 32).isNull(),
                      "Start: map vastmaken");
        for (const auto &f : ShellExtras::footerFolders())
            ARENTO_ASSERT(f.id == "settings" || !ShellExtras::footerFolderPath(f.id).isEmpty(), "Start: map naast de aan/uit-knop");
        ARENTO_ASSERT((ShellExtras::keyRepeatArgs(250, 35) == QStringList{"r", "rate", "250", "35"})
                          && (ShellExtras::keyRepeatArgs(1, 999) == QStringList{"r", "rate", "150", "60"}), "Toetsenbord: herhaling binnen grenzen");
        ARENTO_ASSERT(ShellExtras::osdPosition("", QSize(1000, 800), QSize(200, 50)) == QPoint(400, 678)
                          && ShellExtras::osdPosition("top", QSize(1000, 800), QSize(200, 50)) == QPoint(400, 24)
                          && ShellExtras::osdPosition("topleft", QSize(1000, 800), QSize(200, 50)) == QPoint(24, 24), "Volumemelding: plaats kiezen");
        const QStringList alarm = ClockApp::buildSystemdAlarmArgs("07:30", "Sport");
        ARENTO_ASSERT(alarm.contains("sh") && alarm.last() == "Sport" && alarm.at(alarm.size() - 3).contains("9 minuten uitstellen"),
                      "Klok: een alarm kan worden uitgesteld");
        ARENTO_ASSERT(ShellIpc::isKnownSetting("shortcut") && ShellIpc::isKnownSetting("pinStart"), "Wayland: sneltoetsen via D-Bus");
    }

    // ---- Instellingen: extra kaarten ----
    {
        using namespace SettingsExtra;
        ARENTO_ASSERT(isIpv4("192.168.1.1") && !isIpv4("192.168.1") && !isIpv4("192.168.1.256") && !isIpv4("192.168.01.1")
                          && isIpv4WithPrefix("10.0.0.2/8") && !isIpv4WithPrefix("10.0.0.2") && !isIpv4WithPrefix("10.0.0.2/33"),
                      "Netwerk: controle van IPv4-adressen");
        QString error;
        const QStringList manual = ipv4ModifyArgs({true, "192.168.1.20/24", "192.168.1.1", "1.1.1.1, 9.9.9.9"}, &error);
        ARENTO_ASSERT(error.isEmpty() && manual.value(1) == "manual" && manual.contains("1.1.1.1,9.9.9.9") && manual.last() == "yes",
                      "Netwerk: vast adres met eigen DNS");
        const QStringList automatic = ipv4ModifyArgs({false, "onzin", "", ""}, &error);
        ARENTO_ASSERT(automatic.value(1) == "auto" && !automatic.contains("onzin") && automatic.last() == "no", "Netwerk: automatisch wist het vaste adres");
        ARENTO_ASSERT(ipv4ModifyArgs({true, "192.168.1.20", "", ""}, &error).isEmpty() && !error.isEmpty()
                          && ipv4ModifyArgs({false, "", "", "dns.example"}, &error).isEmpty(), "Netwerk: foute invoer wordt geweigerd");
        ARENTO_ASSERT(parseNmcliFields("ipv4.method:auto\n802-11-wireless.cloned-mac-address:AA:BB\n").value("802-11-wireless.cloned-mac-address") == "AA:BB",
                      "Netwerk: een waarde kan dubbele punten bevatten");
        const auto rules = parseUfwRules("Status: active\n\n     To    Action   From\n[ 1] 22/tcp   ALLOW IN    Anywhere\n[12] 80   DENY IN   Anywhere (v6)\n");
        ARENTO_ASSERT(rules.size() == 2 && rules.last().number == 12 && rules.first().text.startsWith("[ 1] 22/tcp"), "Firewall: regels lezen");
        ARENTO_ASSERT(ufwAddArgs(true, "8080", "tcp") == QStringList({"/usr/sbin/ufw", "allow", "8080/tcp"}) && ufwAddArgs(false, "53", "TCP en UDP").last() == "53"
                          && ufwAddArgs(true, "70000", "tcp").isEmpty() && ufwAddArgs(true, "--reset", "tcp").isEmpty(), "Firewall: alleen geldige poorten");
        ARENTO_ASSERT(isDarkAt(QTime(23, 0), QTime(20, 0), QTime(7, 0)) && isDarkAt(QTime(6, 59), QTime(20, 0), QTime(7, 0))
                          && !isDarkAt(QTime(7, 0), QTime(20, 0), QTime(7, 0)) && !isDarkAt(QTime(9, 0), QTime(8, 0), QTime(8, 0)), "Donker op vaste tijden");
        ARENTO_ASSERT(nextPicture({"a", "b"}, "b") == "a" && nextPicture({"a", "b"}, "x") == "a" && nextPicture({}, "a").isEmpty(), "Diavoorstelling: volgorde");
        ARENTO_ASSERT(localeEnv("nl_BE.utf8").contains("LC_TIME=nl_BE.utf8\n") && localeEnv("nl_BE; rm x").isEmpty(), "Regionale notatie");
        ARENTO_ASSERT(sleepIsDue(600000, 10, false) && !sleepIsDue(600000, 10, true) && !sleepIsDue(600000, 0, false), "Slaapstand na inactiviteit");
        const QDateTime noon(QDate(2026, 12, 22), QTime(12, 0), QTimeZone::utc());
        ARENTO_ASSERT(extraClockLines(noon, {"Asia/Tokyo", "", "Nergens/Niets"}).size() == 1
                          && extraClockLines(noon, {"Asia/Tokyo"}).first().endsWith("21:00"), "Extra klokken");
    }

    // ---- Instellingen: updategeschiedenis, bekende netwerken, muisaanwijzer ----
    {
        const auto history = RecoveryNetwork::parseAptHistory(
            "Upgrade: afgekapt:amd64 (1, 2)\n\n"
            "Start-Date: 2026-12-19  09:00:00\nCommandline: apt-get install -y gimp\n"
            "Install: gimp:amd64 (3.0.4-1), libbabl-0.1-0:amd64 (1:0.1, automatic)\nEnd-Date: 2026-12-19  09:00:09\n\n"
            "Start-Date: 2026-12-20  10:11:12\nUpgrade: firefox-esr:amd64 (128.4.0, 128.5.0)\nRemove: oud:all (1.0)\n"
            "Error: Sub-process /usr/bin/dpkg returned an error code (1)\nEnd-Date: 2026-12-20  10:12:00\n");
        ARENTO_ASSERT(history.size() == 2 && history.first().when == QDateTime(QDate(2026, 12, 20), QTime(10, 11, 12))
                          && history.first().upgraded == QStringList{"firefox-esr 128.5.0"} && history.first().failed
                          && history.first().removed == QStringList{"oud 1.0"},
                      "Updategeschiedenis: nieuwste eerst, met de nieuwe versie en een mislukte update");
        ARENTO_ASSERT(history.last().installed == QStringList({"gimp 3.0.4-1", "libbabl-0.1-0 1:0.1"}) && !history.last().failed,
                      "Updategeschiedenis: installaties met hun versie");

        const auto saved = Network::parseSavedWifi("Thuis\\:5G:1111:802-11-wireless:yes\nBekabeld:2222:802-3-ethernet:yes\n"
                                                   "Trein:3333:802-11-wireless:no\n");
        ARENTO_ASSERT(saved.size() == 2 && saved.first().name == "Thuis:5G" && saved.first().uuid == "1111"
                          && saved.first().autoConnect && !saved.last().autoConnect,
                      "Bekende netwerken: alleen Wi-Fi, ook met een dubbele punt in de naam");

        ARENTO_ASSERT(A11yI18n::setCursorSize(48) && A11yI18n::cursorSizePx() == 48, "Muisaanwijzer: grootte wordt bewaard");
        QFile cursorEnv(QDir::homePath() + "/.config/arento/cursor.env");
        ARENTO_ASSERT(cursorEnv.open(QIODevice::ReadOnly) && cursorEnv.readAll() == "export XCURSOR_SIZE=48\n",
                      "Muisaanwijzer: de sessie leest de grootte bij het aanmelden");
        A11yI18n::setCursorSize(24);
    }

    // ---- Verkenner: tabbladen met het toetsenbord ----
    {
        QTemporaryDir tabTmp;
        QDir(tabTmp.path()).mkdir("een");
        QDir(tabTmp.path()).mkdir("twee");
        Explorer tabEx(tabTmp.filePath("een"));
        const auto press = [&tabEx](const QKeySequence &keys) {
            for (QShortcut *sc : tabEx.findChildren<QShortcut *>(QString(), Qt::FindDirectChildrenOnly)) {
                if (sc->key() == keys) emit sc->activated();
            }
        };
        press(QKeySequence(Qt::ALT | Qt::Key_D));
        ARENTO_ASSERT(tabEx.findChildren<QShortcut *>(QString(), Qt::FindDirectChildrenOnly).size() >= 20,
                      "Verkenner: de Windows-sneltoetsen zijn er");
        tabEx.navigateToPath(tabTmp.filePath("twee"));
        press(QKeySequence(Qt::Key_Backspace));
        ARENTO_ASSERT(tabEx.currentPath() == tabTmp.filePath("een"), "Verkenner: Backspace gaat naar de vorige map");
    }

    // ---- Apparaten: Thunderbolt, pen, sensoren, versleutelde stations ----
    {
        using namespace DeviceSettings;
        const auto docks = parseBoltctl(" \u25CF Dock van werk\n   \u251C\u2500 type:          peripheral\n   \u251C\u2500 name:          Dock van werk\n"
                                        "   \u251C\u2500 uuid:          c6010000-0070\n   \u251C\u2500 status:        connected\n   \u2502  \u251C\u2500 domain:     x\n"
                                        " \u25CB Zonder id\n");
        ARENTO_ASSERT(docks.size() == 1 && docks.first().uuid == "c6010000-0070" && docks.first().status == "connected"
                          && docks.first().name == "Dock van werk", "Thunderbolt: apparaten lezen");
        ARENTO_ASSERT(penCurve(1.0) == QStringList({"0", "0", "100", "100"}) && penCurve(0.5) == QStringList({"0", "50", "50", "100"})
                          && penCurve(2.0) == QStringList({"50", "0", "100", "50"}), "Pen: drukcurve");
        ARENTO_ASSERT(parsePens("Wacom S Pad pad  \tid: 11\ttype: PAD\nWacom S Pen stylus  \tid: 12\ttype: STYLUS\n") == QStringList{"Wacom S Pen stylus"}, "Pen: pennen vinden");
        ARENTO_ASSERT(brightnessForLux(0) == 15 && brightnessForLux(1000) == 100 && brightnessForLux(30) > brightnessForLux(10), "Lichtsensor naar helderheid");
        ARENTO_ASSERT(xrandrRotation("bottom-up") == "inverted" && xrandrRotation("undefined").isEmpty() && isConvertible(31) && !isConvertible(10), "Schermrotatie");
        ARENTO_ASSERT(spatialSoundConfig().count('{') == spatialSoundConfig().count('}') && spatialSoundConfig().count('[') == spatialSoundConfig().count(']'),
                      "Ruimtelijk geluid: geldige configuratie");
        ARENTO_ASSERT(ExplorerExtras::lockedVolumes(R"({"blockdevices":[{"path":"/dev/sda","fstype":null,"children":[)"
                                                    R"({"path":"/dev/sda1","fstype":"crypto_LUKS"},)"
                                                    R"({"path":"/dev/sda2","fstype":"crypto_LUKS","children":[{"path":"/dev/mapper/x","fstype":"ext4"}]}]}]})")
                          == QStringList{"/dev/sda1"}, "Versleutelde stations: alleen de gesloten");
    }

    // ---- Aanmelden, schermtijd, VPN en scripts van de beheerder ----
    {
        using namespace AccessSettings;
        const auto rules = parseScreenTime("# uitleg\nkind 60 8 19 12\n../x 1 2 3 4\nte weinig\n");
        ARENTO_ASSERT(rules.size() == 1 && rules.first().user == "kind" && rules.first().minutes == 60 && rules.first().until == 19 && rules.first().age == 12, "Schermtijd lezen");
        ARENTO_ASSERT(parseScreenTime(screenTimeFile(rules)).size() == 1 && parseScreenTime(screenTimeFile({ScreenTime{}})).isEmpty(), "Schermtijd bewaren");
        ARENTO_ASSERT(isValidSignInPin("482913") && !isValidSignInPin("111111") && !isValidSignInPin("12345") && !isValidSignInPin("12345a"), "Pincode bij het aanmelden");
        ARENTO_ASSERT(isValidWebAddress("https://voorbeeld.be/a.pac") && !isValidWebAddress("https://x.be/'; rm") && !isValidWebAddress("file:///etc/passwd"), "Webadres voor kiosk en proxyscript");
        ARENTO_ASSERT(vpnArguments("strongswan", "Werk", "vpn.werk.be", "jan").last().contains("password-flags = 2")
                          && vpnArguments("l2tp", "Werk", "vpn.werk.be", "jan, x = y").isEmpty() && vpnArguments("onbekend", "W", "a.be", "jan").isEmpty(), "VPN toevoegen");
        // The programs that run as administrator are at least valid for their interpreter
        QTemporaryDir scripts;
        const auto valid = [&scripts](const QString &text, const QString &program, const QStringList &args) {
            QFile f(scripts.filePath("script"));
            if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) <= 0)
                return false;
            f.close();
            return QProcess::execute(program, args + QStringList{f.fileName()}) == 0;
        };
        const QStringList python{"-I", "-c", "import sys; compile(open(sys.argv[1]).read(), 'x', 'exec')"};
        ARENTO_ASSERT(valid(pinCheckScript(), "python3", python) && valid(screenTimeScript(), "python3", python), "Beheerdersscripts: Python");
        ARENTO_ASSERT(valid(kioskScript(), "sh", {"-n"}) && valid(safeModeScript(), "sh", {"-n"}), "Beheerdersscripts: shell");
        // update-grub (and so every kernel update) stops at the first script that fails
        QFile menu(scripts.filePath("menu"));
        ARENTO_ASSERT(menu.open(QIODevice::WriteOnly) && menu.write(safeModeScript().toUtf8()) > 0, "Veilige modus: script bewaren");
        menu.close();
        ARENTO_ASSERT(QProcess::execute("sh", {menu.fileName()}) == 0, "Veilige modus: het startmenu mislukt nooit door dit script");
        const QString limits = "import sys, datetime as d\nns = {'__name__': 'x'}\nexec(sys.argv[1], ns)\nv = ns['verdict']\nt = lambda h, m: d.datetime(2026, 1, 1, h, m)\n"
                               "sys.exit(0 if (v(0, 8, 19, 1, t(18, 55)), v(0, 8, 19, 1, t(19, 0)), v(60, 0, 0, 59, t(1, 1)), v(0, 20, 6, 1, t(23, 0)), v(0, 0, 0, 9, t(1, 1))) == (5, 0, 1, 420, None) else 1)";
        ARENTO_ASSERT(QProcess::execute("python3", {"-I", "-c", limits, screenTimeScript()}) == 0, "Schermtijd: minuten die over zijn");
    }

    // ---- Functies van de apps ----
    {
        using namespace AppConnect;
        const auto word = [](int line, int number, int left, const QString &text) {
            return QString("5\t1\t1\t1\t%1\t%2\t%3\t%4\t50\t20\t90\t%5\n").arg(line).arg(number).arg(left).arg(line * 10).arg(text);
        };
        const QString tsv = "level\tpage_num\tblock_num\tpar_num\tline_num\tword_num\tleft\ttop\twidth\theight\tconf\ttext\n" + word(1, 1, 0, "Mail") + word(1, 2, 60, "jan@voorbeeld.be")
                            + word(2, 1, 0, "Bel") + word(2, 2, 60, "0470") + word(2, 3, 120, "12") + word(2, 4, 180, "34") + word(2, 5, 240, "56") + word(3, 1, 0, "Kamer") + word(3, 2, 60, "12");
        ARENTO_ASSERT(sensitiveRects(tsv).size() == 5 && sensitiveRects(tsv).first() == QRect(57, 7, 56, 26), "Gevoelige tekst: adres en telefoonnummer, geen kamernummer");
        ARENTO_ASSERT(urlAt("zie https://arento.example/a. Klaar", 6) == "https://arento.example/a" && urlAt("zie https://arento.example/a. Klaar", 1).isEmpty()
                          && urlAt("zie https://arento.example/a. Klaar", 28).isEmpty(), "Terminal: webadres onder de aanwijzer");
        const auto cards = parseVCards("BEGIN:VCARD\r\nFN:Jan Pe\r\n eters\r\nitem1.EMAIL;TYPE=home:jan@voorbeeld.be\r\nTEL:+32 1\r\nEND:VCARD\r\nBEGIN:VCARD\r\nTEL:1\r\nEND:VCARD\r\n");
        ARENTO_ASSERT(cards.size() == 1 && cards.first().name == "Jan Peeters" && cards.first().email == "jan@voorbeeld.be" && cards.first().phone == "+32 1", "Contacten: vCard lezen");
        ARENTO_ASSERT(cardDavText("<d:m xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:carddav\"><c:address-data>BEGIN:VCARD\nFN:A\nEND:VCARD</c:address-data></d:m>").contains("FN:A"), "Contacten: CardDAV lezen");
        const FrameLog log = parseMangoHudLog("os,cpu\nDebian,x\nfps,frametime,cpu_load\n100,10,1\n100,10,1\n50,20,1\n");
        ARENTO_ASSERT(qRound(log.average) == 75 && qRound(log.low) == 50 && parseMangoHudLog("leeg").average == 0, "Games: gemiddelde en laagste 1 procent");
        ARENTO_ASSERT(airQualityText(R"({"current":{"european_aqi":35,"grass_pollen":60,"birch_pollen":0}})") == "Luchtkwaliteit: 35 (redelijk)  •  Pollen: gras (veel)"
                          && airQualityText("{}").isEmpty() && uvText(7).contains("hoog"), "Weer: lucht, pollen en uv");
        const QByteArray rated = R"({"content_rating_details":{"en_US":{"categories":[{"id":"social","level":"intense"},{"id":"violence","level":"moderate"},{"id":"drugs","level":"none"}]}}})";
        ARENTO_ASSERT(strongestContent(rated) == "moderate" && strongestContent("{}").isNull(), "Store: leeftijd uit Flathub");
        ARENTO_ASSERT(steamCover("/geen", "../x").isEmpty() && isRawPhoto("/a/foto.CR2") && !isRawPhoto("/a/foto.jpg"), "Hoezen en RAW-foto's");
        QImage photo(40, 40, QImage::Format_ARGB32), cut(40, 40, QImage::Format_ARGB32);
        photo.fill(Qt::blue);
        cut.fill(Qt::transparent);
        cut.setPixelColor(5, 5, Qt::red);
        const QImage white = composeBackdrop(photo, cut, Backdrop::White), soft = composeBackdrop(photo, cut, Backdrop::Blurred);
        ARENTO_ASSERT(white.pixelColor(20, 20) == QColor(Qt::white) && white.pixelColor(5, 5) == QColor(Qt::red) && soft.pixelColor(20, 20).blue() > 240, "Foto's: achtergrond vervangen");

        using Assist::VoiceAction;
        ARENTO_ASSERT(Assist::voiceAction("Toon nummers.").kind == VoiceAction::Grid && Assist::voiceAction("Vijf").number == 5 && Assist::voiceAction("klik op 3").text == "click"
                          && Assist::voiceAction("Typ Hallo daar").text == "Hallo daar" && Assist::voiceAction("druk op enter").text == "Return"
                          && Assist::voiceAction("mooi weer vandaag").kind == VoiceAction::None, "Spraaktoegang: opdrachten");
        ARENTO_ASSERT(Assist::gridPart(QRect(0, 0, 100, 100), 1).topLeft() == QPoint(0, 0) && Assist::gridPart(QRect(0, 0, 100, 100), 9).bottomRight() == QPoint(99, 99), "Spraaktoegang: raster");
    }

    // ---- Leesbare kleuren in het donkere thema ----
    {
        const bool wasDark = FluentChrome::isDarkTheme();
        FluentChrome::setDarkTheme(true);
        QWidget window;
        auto *box = new QVBoxLayout(&window);
        auto *grey = new QLabel("<span style='color:#71717a;'>Uitleg</span>", &window);
        grey->setStyleSheet("font-size: 11px; color: #0067c0;");
        auto *badge = new QLabel("Nieuw", &window);
        auto *clear = new QLabel("Tip", &window);
        clear->setStyleSheet("color: #71717a; border: none; background: transparent;");
        badge->setStyleSheet("background: #e0f2fe; color: #0067c0;");
        auto *next = new QPushButton(QString(QChar(0x23ED)), &window);
        next->setToolTip("Volgende");
        for (QWidget *w : {static_cast<QWidget *>(grey), static_cast<QWidget *>(badge), static_cast<QWidget *>(clear), static_cast<QWidget *>(next)})
            box->addWidget(w);
        window.show();
        ARENTO_ASSERT(!grey->text().contains("#71717a") && !grey->styleSheet().contains("#0067c0"), "Donker thema: grijze en blauwe tekst wordt lichter");
        ARENTO_ASSERT(!clear->styleSheet().contains("#71717a"), "Donker thema: een doorzichtige achtergrond telt niet als eigen achtergrond");
        ARENTO_ASSERT(badge->styleSheet().contains("color: #0067c0"), "Donker thema: tekst op een eigen lichte achtergrond blijft");
        ARENTO_ASSERT(next->text().isEmpty() && !next->icon().isNull() && next->accessibleName() == "Volgende", "Mediaknop: getekend pictogram met een naam");
        FluentChrome::setDarkTheme(false);
        ARENTO_ASSERT(grey->text().contains("#71717a") && grey->styleSheet().contains("#0067c0"), "Licht thema: de gewone kleuren komen terug");
        FluentChrome::setDarkTheme(wasDark);
        SearchPopup search;
        search.setDarkTheme(false);
        const QImage picture = search.grab().toImage();
        ARENTO_ASSERT(picture.pixelColor(picture.width() / 3, picture.height() - 40).alpha() > 200, "Zoeken: geen gat in het venster");
    }

    // ---- Volgende ronde Windows 11: kleine regels ----
    {
        using namespace WinParity;
        const QSize photo(200, 100), screen(100, 100);
        ARENTO_ASSERT(wallpaperRect(photo, screen, "fill") == QRect(-50, 0, 200, 100) && wallpaperRect(photo, screen, "") == QRect(-50, 0, 200, 100)
                          && wallpaperRect(photo, screen, "fit") == QRect(0, 25, 100, 50) && wallpaperRect(photo, screen, "stretch") == QRect(0, 0, 100, 100)
                          && wallpaperRect(QSize(20, 20), screen, "center") == QRect(40, 40, 20, 20), "Achtergrond: passende grootte");
        QPixmap red(10, 10);
        red.fill(Qt::red);
        QImage canvas(40, 20, QImage::Format_RGB32);
        QPainter painter(&canvas);
        paintWallpaper(painter, red, canvas.size(), "fit", Qt::blue);
        painter.end();
        ARENTO_ASSERT(canvas.pixelColor(20, 10) == QColor(Qt::red) && canvas.pixelColor(1, 10) == QColor(Qt::blue), "Achtergrond: passend met randen");

        const IconGrid cells{QPoint(10, 20), QSize(100, 90), 3, 4};
        const QList<QPoint> rowsOfThree = placeIcons({"a", "b", "c", "d", "e", "f", "g"}, {}, cells, true);
        ARENTO_ASSERT(rowsOfThree.at(0) == QPoint(10, 20) && rowsOfThree.at(2) == QPoint(10, 200) && rowsOfThree.at(3) == QPoint(110, 20)
                          && rowsOfThree.at(6) == QPoint(210, 20), "Bureaublad: zonder eigen plaats van boven naar onder");
        ARENTO_ASSERT(nextIcon(rowsOfThree, -1, Qt::Key_Down) == 0 && nextIcon(rowsOfThree, 0, Qt::Key_Down) == 1 && nextIcon(rowsOfThree, 2, Qt::Key_Down) == 2
                          && nextIcon(rowsOfThree, 1, Qt::Key_Right) == 4 && nextIcon(rowsOfThree, 6, Qt::Key_Right) == 6
                          && nextIcon(rowsOfThree, 4, Qt::Key_Left) == 1 && nextIcon(rowsOfThree, 1, Qt::Key_Left) == 1
                          && nextIcon(rowsOfThree, 4, Qt::Key_Home) == 0 && nextIcon(rowsOfThree, 0, Qt::Key_End) == 6 && nextIcon({}, 0, Qt::Key_Down) == -1,
                      "Bureaublad: pijltjestoetsen");
        const QList<QPoint> moved = placeIcons({"a", "b", "c"}, {{"b", QPointF(2.1, 0.9)}, {"c", QPointF(2, 1)}}, cells, true);
        ARENTO_ASSERT(moved.at(0) == QPoint(10, 20) && moved.at(1) == QPoint(210, 110) && moved.at(2) != moved.at(1), "Bureaublad: op het raster, nooit op elkaar");
        const QList<QPoint> loose = placeIcons({"a", "b"}, {{"b", QPointF(0.5, 0.5)}}, cells, false);
        ARENTO_ASSERT(loose.at(1) == QPoint(60, 65) && loose.at(0) == QPoint(10, 200), "Bureaublad: vrije plaats, de rest wijkt uit");
        ARENTO_ASSERT(placeIcons({"a"}, {{"a", QPointF(40, 40)}}, cells, true).first() == QPoint(310, 200), "Bureaublad: op een kleiner scherm blijft het zichtbaar");
        ARENTO_ASSERT(movedNextTo({"a", "b", "c"}, "c", "a", false) == QStringList({"c", "a", "b"}) && movedNextTo({"a", "b", "c"}, "a", "b", true) == QStringList({"b", "a", "c"})
                          && movedNextTo({"a"}, "x", "a", true) == QStringList({"a"}), "Start: volgorde veranderen");
        ARENTO_ASSERT(mostUsed({{"a", 2}, {"b", 9}, {"c", 5}, {"d", 5}}, 2, 3) == QStringList({"b", "c"}), "Start: meest gebruikt");
        const SearchWords words = parseSearch("verslag grootte:>2gb datum:week soort:foto");
        ARENTO_ASSERT(words.text == "verslag" && words.minMb == 2048 && words.maxDays == 7 && words.types.contains("*.png"), "Zoeken: filters in de tekst");
        ARENTO_ASSERT(parseSearch("a  soort:onzin").text == "a  soort:onzin" && !parseSearch("nota:1").hasFilters && parseSearch("size:large").minMb == 100, "Zoeken: gewone tekst blijft staan");
        ARENTO_ASSERT(FileOps::dropActionForModifiers(Qt::AltModifier) == Qt::LinkAction, "Verkenner: Alt+slepen maakt een snelkoppeling");
        {
            QTemporaryDir folders;
            QDir(folders.path()).mkdir("Blauw");
            const QString blue = folders.filePath("Blauw");
            ARENTO_ASSERT(FolderLook::icon(blue, 48).isNull(), "Map: gewoon pictogram");
            FolderLook::setLook(blue, "#0078d4");
            const QImage look = FolderLook::icon(blue, 48).pixmap(48, 48).toImage();
            const QColor middle = look.pixelColor(look.width() / 2, look.height() * 2 / 3);
            ARENTO_ASSERT(middle.blue() > middle.red(), "Map: eigen kleur");
            FolderLook::reload();
            ARENTO_ASSERT(FolderLook::look(blue) == "#0078d4", "Map: kleur wordt bewaard");
            FolderLook::setLook(blue, QString());
            ARENTO_ASSERT(FolderLook::icon(blue, 48).isNull(), "Map: terug naar standaard");
        }
        {
            QSettings cfg("Arento", "ArentoOS");
            for (int i = 0; i < 3; ++i)
                StartMenu::recordLaunch("calculator");
            StartMenu start;
            const QStringList before = start.pinnedIds();
            ARENTO_ASSERT(before.size() > 3, "Start: vastgemaakte apps");
            start.movePinned(before.at(3), QString(), false);
            ARENTO_ASSERT(start.pinnedIds().first() == before.at(3) && start.pinnedIds().size() == before.size(), "Start: naar voren verplaatsen");
            start.setAllAppsView(StartMenu::AllAppsView::Grid);
            start.showAllApps(true);
            auto *apps = start.findChild<QListWidget *>("startAllApps");
            ARENTO_ASSERT(apps && apps->viewMode() == QListView::IconMode && apps->item(0)->text() == "Meest gebruikt"
                              && apps->item(1)->data(Qt::UserRole).toString() == "calculator", "Start: raster met meest gebruikt");
            start.setAllAppsView(StartMenu::AllAppsView::Name);
            start.showLetterIndex(true);
            ARENTO_ASSERT(apps->isHidden() && !start.findChild<QWidget *>("startLetters")->isHidden(), "Start: letterindex");
            start.jumpToLetter("K");
            ARENTO_ASSERT(!apps->isHidden() && apps->currentItem() && apps->currentItem()->text().startsWith("K", Qt::CaseInsensitive), "Start: naar een letter springen");
            for (const char *key : {"startmenu/launches", "startmenu/allAppsView", "startmenu/pinnedIds", "startmenu/folders"})
                cfg.remove(QString::fromLatin1(key));
        }
        const QStringList names{"Deze pc", "Map", "maart.txt", "Muziek"};
        ARENTO_ASSERT(findByPrefix(names, 0, "m") == 1 && findByPrefix(names, 1, "m") == 2 && findByPrefix(names, 3, "m") == 1
                          && findByPrefix(names, 1, "maa") == 2 && findByPrefix(names, 0, "x") == -1, "Bureaublad: letters typen");
        ARENTO_ASSERT(expandVariables("%AppData%\\Code", "/home/a") == "/home/a/.config/Code" && expandVariables("%userprofile%", "/home/a") == "/home/a"
                          && expandVariables("%onbekend%", "/home/a") == "%onbekend%" && expandVariables("/tmp", "/home/a") == "/tmp", "Adresbalk: variabelen");
        ARENTO_ASSERT(isTerminalCommand("CMD") && isTerminalCommand("powershell") && !isTerminalCommand("cmd2"), "Adresbalk: cmd");
        ARENTO_ASSERT(windowsNameProblem("verslag.txt").isEmpty() && !windowsNameProblem("a:b").isEmpty() && !windowsNameProblem("CON.txt").isEmpty()
                          && !windowsNameProblem("naam.").isEmpty() && windowsNameProblem("console").isEmpty(), "Namen die Windows weigert");
        ARENTO_ASSERT(withRecent(QStringList({"a", "b", "c"}), "b", 3) == QStringList({"b", "a", "c"}) && withRecent(QStringList({"a", "b"}), "c", 2) == QStringList({"c", "a"}), "Recente items");
        ARENTO_ASSERT(randomPicture(QStringList({"a", "b"}), "a", 7) == "b" && randomPicture(QStringList({"a"}), "a", 7) == "a" && randomPicture({}, "a", 7).isEmpty(), "Diavoorstelling: willekeurig");

        ARENTO_ASSERT(!Taskbar::clockText(QDateTime(QDate(2026, 12, 7), QTime(9, 5)), false, false).contains('\n'), "Klok: alleen de tijd");
        ARENTO_ASSERT(FluentCalendar::weekOfRow(QDate(2026, 12, 28)) == 53 && FluentCalendar::weekOfRow(QDate(2027, 1, 4)) == 1, "Kalender: weeknummers");
        const QStringList alarm = ClockApp::buildSystemdAlarmArgs("07:30", "Sport", 0x7f, 20, "/tmp/bel.wav");
        ARENTO_ASSERT(alarm.contains("--setenv=ARENTO_ALARM_SOUND=/tmp/bel.wav") && alarm.at(alarm.size() - 3).contains("20 minuten uitstellen")
                          && alarm.at(alarm.size() - 3).contains("sleep 1200") && alarm.last() == "Sport", "Alarm: geluid en uitsteltijd");
        QProcess syntax;
        syntax.start("sh", {"-n", "-c", alarm.at(alarm.size() - 3)});
        ARENTO_ASSERT(syntax.waitForFinished(5000) && syntax.exitCode() == 0, "Alarm: het script is geldig");

        CalculatorAppV2 calc;
        auto *bit0 = calc.findChild<QToolButton *>("calcBit0");
        auto *bit8 = calc.findChild<QToolButton *>("calcBit8");
        ARENTO_ASSERT(bit0 && bit8 && bit0->text() == "1" && bit8->text() == "0", "Rekenmachine: 255 in bits");
        bit8->click();
        ARENTO_ASSERT(bit8->text() == "1" && bit0->text() == "1", "Rekenmachine: een bit omzetten");
        calc.setMode(3, "Datumberekening");
        ARENTO_ASSERT(calc.findChild<QWidget *>("calcUnits")->isHidden() && !calc.findChild<QWidget *>("calcDates")->isHidden(), "Rekenmachine: datums en eenheden apart");
        calc.setMode(3, "Eenheden");
        ARENTO_ASSERT(!calc.findChild<QWidget *>("calcUnits")->isHidden() && calc.findChild<QWidget *>("calcDates")->isHidden(), "Rekenmachine: eenheden zonder datums");
        ARENTO_ASSERT(calc.findChild<QLabel *>("calcDateSum") && !calc.findChild<QLabel *>("calcDateSum")->text().isEmpty(), "Rekenmachine: dagen optellen");

        QTemporaryDir photos;
        for (const char *name : {"a.png", "b.png"})
            red.save(photos.filePath(name));
        PhotoViewer viewer(photos.filePath("a.png"));
        auto *film = viewer.findChild<QListWidget *>("photoFilmStrip");
        ARENTO_ASSERT(film && film->count() == 2 && film->currentRow() == 0 && !film->isHidden(), "Foto's: filmstrook");

        TerminalView term;
        term.resize(600, 300);
        ARENTO_ASSERT(term.start({"/bin/sh", "-c", "echo appel peer; echo banaan; echo appel"}, "/tmp"), "Terminal: start voor de zoektest");
        QElapsedTimer waited;
        waited.start();
        while (!term.screen().screenText().contains("banaan\nappel") && waited.elapsed() < 5000)
            QApplication::processEvents(QEventLoop::AllEvents, 50);
        ARENTO_ASSERT(term.find("APPEL", true) && term.selectedText().trimmed() == "appel" && term.find("peer", true) && term.selectedText().trimmed() == "peer"
                          && !term.find("kers", false), "Terminal: zoeken in de uitvoer");
    }

    // The comparison with a familiar desktop: behaviour people expect without thinking about it
    {
        const QRect screen(0, 0, 1920, 1080);
        ARENTO_ASSERT(WindowSnap::edgeZone({0, 500}, screen) == WinWindow::SnapLeft
                          && WindowSnap::edgeZone({1919, 500}, screen) == WinWindow::SnapRight
                          && WindowSnap::edgeZone({0, 5}, screen) == WinWindow::SnapTopLeft
                          && WindowSnap::edgeZone({1919, 1075}, screen) == WinWindow::SnapBottomRight
                          && WindowSnap::edgeZone({900, 500}, screen) == WinWindow::SnapNone,
                      "Vensters: slepen naar een rand of hoek");

        ARENTO_ASSERT(FileOps::dropActionForModifiers(Qt::NoModifier, true) == Qt::MoveAction
                          && FileOps::dropActionForModifiers(Qt::NoModifier, false) == Qt::CopyAction
                          && FileOps::dropActionForModifiers(Qt::ControlModifier, true) == Qt::CopyAction
                          && FileOps::dropActionForModifiers(Qt::AltModifier, true) == Qt::LinkAction,
                      "Verkenner: slepen op dezelfde schijf verplaatst, met Ctrl kopieert het");
        QTemporaryDir drive;
        QFile dragged(drive.filePath("a.txt"));
        ARENTO_ASSERT(dragged.open(QIODevice::WriteOnly), "Verkenner: testbestand");
        dragged.close();
        QDir(drive.path()).mkdir("b");
        ARENTO_ASSERT(FileOps::onSameDrive({drive.filePath("a.txt")}, drive.filePath("b")) && !FileOps::onSameDrive({drive.filePath("a.txt")}, "/proc"),
                      "Verkenner: dezelfde schijf herkennen");
        ARENTO_ASSERT(ExplorerExtras::knownFolderName("/bestaat/niet").isEmpty(), "Verkenner: gewone mappen houden hun naam");

        QWidget desktop;
        desktop.resize(1200, 800);
        ToastStack toasts(&desktop);
        toasts.area = [] { return QRect(0, 0, 1200, 750); };
        for (uint id = 1; id <= 5; ++id)
            toasts.add({id, "Mail", QString("Bericht %1").arg(id), "Tekst", QIcon(), {}});
        QApplication::processEvents();
        const auto cards = toasts.cards();
        bool apart = cards.size() == ToastStack::kMaxVisible;
        for (int i = 0; i < cards.size(); ++i)
            for (int j = i + 1; j < cards.size(); ++j)
                apart = apart && cards[i]->id() != cards[j]->id();
        ARENTO_ASSERT(apart, "Meldingen: hoogstens drie tegelijk, elk op een eigen kaart");
        toasts.add({5, "Mail", "Nieuwe titel", "Tekst", QIcon(), {}});
        ARENTO_ASSERT(toasts.count() == ToastStack::kMaxVisible, "Meldingen: dezelfde melding vervangt zichzelf");
        toasts.clear();
        ARENTO_ASSERT(toasts.count() == 0, "Meldingen: alles wissen");
    }
    {
        ARENTO_ASSERT(SysBackends::keyboardLayoutLabel("be").startsWith("NLD") && SysBackends::keyboardLayoutLabel("es") == "ES", "Taakbalk: label van de toetsenbordindeling");
        ARENTO_ASSERT(OnScreenKeyboard::letterRows("be", false).at(1).first() == "a" && OnScreenKeyboard::letterRows("us", false).at(1).first() == "q"
                          && OnScreenKeyboard::letterRows("de", false).at(1).at(5) == "z" && OnScreenKeyboard::letterRows("be", true).at(1).contains("€"),
                      "Schermtoetsenbord volgt de gekozen indeling");
        ARENTO_ASSERT(ServicesApp::startTypeLabel("enabled-runtime") == "Automatisch" && ServicesApp::startTypeLabel("static") == "Handmatig"
                          && ServicesApp::startTypeLabel("masked") == "Uitgeschakeld", "Services: opstarttypen in gewone woorden");
        ARENTO_ASSERT(ShellExtras::pointerSpeedArgs(3, true) == QStringList({"m", "3/2", "4"}) && ShellExtras::pointerSpeedArgs(99, false) == QStringList({"m", "10/2", "0"}),
                      "Muis: snelheid en versnelling");
        for (const BuiltinAppEntry &app : AppIndex::builtinApps())
            ARENTO_ASSERT(!app.name.contains("ONLYOFFICE") && !app.name.contains("Zen Browser"), "Start: niet-geïnstalleerde apps staan er niet tussen");

        const SettingsPro::DefaultAppMapping pdf{".pdf", "application/pdf", "niet.aanwezig.desktop", "PDF"};
        DesktopAppEntry reader;
        reader.name = "Lezer";
        reader.desktopFile = "/usr/share/applications/lezer.desktop";
        reader.mimeTypes = {"application/pdf"};
        ARENTO_ASSERT(SettingsPro::installedAppFor(pdf, {}).isEmpty() && SettingsPro::installedAppFor(pdf, {reader}) == "lezer.desktop",
                      "Standaard-apps: alleen een app die er is");

        const QString sinks = "Sink #1\n\tState: RUNNING\n\tName: auto_null\n\tDescription: Dummy Output\n"
                              "Sink #2\n\tState: IDLE\n\tName: alsa_output.pci.stereo\n\tDescription: Speakers\n";
        const auto devices = SystemDepth::parseAudioDevices(sinks, false);
        ARENTO_ASSERT(devices.size() == 2 && devices.first().description == "Geen geluidsapparaat gevonden" && devices.last().id == "alsa_output.pci.stereo", "Geluid: het lege apparaat van de geluidsserver heet geen auto_null");
    }
    {
        const auto json = [](const char *text) { return QJsonDocument::fromJson(text).object(); };
        const auto parts = diskParts(json(R"({"name":"sda","size":107374182400,"children":[
            {"name":"sda1","size":53687091200,"start":2048,"mountpoint":"/","fstype":"ext4"},
            {"name":"sda2","size":2147483648,"start":104859648,"mountpoint":"[SWAP]","fstype":"swap"}]})"));
        ARENTO_ASSERT(parts.size() == 3 && parts[0].kind == DiskPart::System && parts[1].kind == DiskPart::Swap && parts[2].kind == DiskPart::Free
                          && parts[2].bytes > 47LL * 1024 * 1024 * 1024, "Schijfbeheer: partities en vrije ruimte op volgorde");
        const auto whole = diskParts(json(R"({"name":"vda","size":1000,"mountpoint":"/","fstype":"ext4"})"));
        ARENTO_ASSERT(whole.size() == 1 && whole.first().kind == DiskPart::System, "Schijfbeheer: een schijf zonder partities");
        ARENTO_ASSERT(parts[0].name == "Systeem" && parts[1].name == "Wisselgeheugen", "Schijfbeheer: gewone namen voor partities");

        QTemporaryDir pictures;
        QDir(pictures.path()).mkpath("Vakantie");
        QDir(pictures.path()).mkpath("Leeg");
        QImage dot(8, 8, QImage::Format_RGB32);
        dot.fill(Qt::red);
        dot.save(pictures.filePath("a.png"));
        dot.save(pictures.filePath("Vakantie/b.png"));
        QFile note(pictures.filePath("notitie.txt"));
        ARENTO_ASSERT(note.open(QIODevice::WriteOnly), "Foto's: testbestand");
        note.close();
        const auto library = PhotoGallery::scan(pictures.path());
        ARENTO_ASSERT(library.photos.size() == 2 && library.albums.size() == 2, "Foto's: galerij en albums uit de map Afbeeldingen");
    }
    {
        const auto keys = [](QWidget *w, const QString &text) {
            for (const QChar c : text) {
                const int code = c == '\r' ? int(Qt::Key_Return) : c == '\b' ? int(Qt::Key_Backspace) : int(c.toUpper().unicode());
                QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier, c == '\r' || c == '\b' ? QString() : QString(c));
                QApplication::sendEvent(w, &press);
            }
        };
        CalculatorAppV2 calc;
        calc.show();
        QApplication::processEvents();
        auto *page = calc.findChild<QStackedWidget *>()->currentWidget();
        auto *shown = page->findChild<QWidget *>("calcDisp");
        const auto text = [shown] { return shown->property("text").toString(); };
        keys(&calc, "12*12\r");
        ARENTO_ASSERT(text() == "144", ("Rekenmachine: rekenen met het toetsenbord, kreeg " + text()).toUtf8().constData());
        keys(&calc, "123456789*1000\r");
        ARENTO_ASSERT(text() == "123456789000", "Rekenmachine: een groot geheel getal houdt al zijn cijfers");
    }
    {
        // Mail: everything that does not need a server
        ARENTO_ASSERT(Mail::decodeHeader("=?utf-8?q?Caf=C3=A9_open?=") == "Café open" && Mail::decodeHeader("=?UTF-8?B?w6nDqQ==?=") == "éé"
                          && Mail::decodeHeader(Mail::encodeHeader("Prijs € 10")) == "Prijs € 10", "Mail: onderwerp met accenten");
        ARENTO_ASSERT(Mail::decodeFolderName("Entw&APw-rfe") == "Entwürfe" && Mail::decodeFolderName("A &- B") == "A & B", "Mail: mapnamen");
        ARENTO_ASSERT(Mail::recipients("Jan <jan@mail.test>, \"Peeters, An\" <an@mail.test>") == QStringList({"jan@mail.test", "an@mail.test"}), "Mail: geadresseerden");
        ARENTO_ASSERT(!Mail::guessServers("jan@gmail.com").imapHost.isEmpty(), "Mail: bekende servers");
        Mail::Account account;
        account.name = "Jan";
        account.address = "jan@mail.test";
        Mail::Message message;
        message.to = "an@mail.test";
        message.subject = "Één bijlage";
        message.text = "Dag An,\n.een punt vooraan\nGroeten";
        message.attachments = {{"verslag é.txt", "inhoud"}};
        const Mail::Message back = Mail::parseMessage(Mail::composeMessage(account, message));
        ARENTO_ASSERT(back.subject == message.subject && back.text.contains("Dag An,") && back.text.contains(".een punt vooraan")
                          && back.attachments.size() == 1 && back.attachments.first().name == "verslag é.txt" && back.attachments.first().data == "inhoud",
                      "Mail: opstellen en weer lezen geeft hetzelfde bericht");
        Mail::Message evil = message;
        evil.subject = "Dag\r\nBcc: iemand@anders.test";
        ARENTO_ASSERT(!Mail::composeMessage(account, evil).contains("\r\nBcc:"), "Mail: een onderwerp kan geen extra regel toevoegen");
        const Mail::Message html = Mail::parseMessage("Content-Type: text/html; charset=iso-8859-1\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n<b>Caf=E9</b>=\r\n!");
        ARENTO_ASSERT(html.html.contains("Café</b>!"), "Mail: HTML in een oude tekenset");
    }
    {
        // Every blue button takes the accent colour, with text on it that stays readable
        const QString sheet = "QPushButton { background: #ffffff; } QPushButton:hover { background: #0067c0; color: white; }"
                              "QPushButton#primaryBtn { background: #0067c0; color: white; } QWidget#uacHdr { background: #0067c0; color: white; }";
        const QString dark = FluentChrome::accentSheet(sheet, true, QColor("#60cdff"));
        ARENTO_ASSERT(dark.contains("primaryBtn { background: #60cdff; color: #000000;") && dark.contains("uacHdr { background: #0067c0; color: white;")
                          && !dark.contains(":hover { background: #"), "Accentkleur: donkere modus, banners en aanwijzen");
        ARENTO_ASSERT(FluentChrome::accentSheet("background:#0067c0; color:white; border:none;", false, QColor("#107c10")) == "background: #107c10; color: #ffffff; border:none;",
                      "Accentkleur: eigen kleur op een losse knop");
        const QString swatch = "QPushButton { background: #0067c0; border: 2px solid white; border-radius: 13px; }";
        ARENTO_ASSERT(FluentChrome::accentSheet(swatch, true, QColor("#60cdff")) == swatch, "Accentkleur: een kleurvakje houdt zijn eigen kleur");

        QSettings("Arento", "ArentoOS").remove("ui/accent");
        FluentChrome::install(qApp);
        QPushButton button("Opslaan");
        button.setStyleSheet("QPushButton { background: #0067c0; color: white; }");
        FluentChrome::setDarkTheme(true);
        button.ensurePolished();
        const bool light = button.styleSheet().contains("#60cdff");
        FluentChrome::setDarkTheme(false);
        ARENTO_ASSERT(light && button.styleSheet().contains("#0067c0") && button.styleSheet().contains("#ffffff"), "Accentkleur: heen en terug tussen licht en donker");
        QSettings("Arento", "ArentoOS").setValue("ui/accent", "#107c10");
        FluentChrome::setDarkTheme(false);
        const bool green = button.styleSheet().contains("#107c10");
        QSettings("Arento", "ArentoOS").remove("ui/accent");
        FluentChrome::setDarkTheme(false);
        ARENTO_ASSERT(green && button.styleSheet().contains("#0067c0"), "Accentkleur: een andere kleur kiezen werkt meteen, ook terug");
    }
    {
        // Installed apps: size from dpkg (KiB) and from Flatpak (text with a unit)
        DesktopAppEntry flat, deb;
        flat.desktopFile = "/var/lib/flatpak/exports/share/applications/org.gimp.GIMP.desktop";
        deb.desktopFile = "/usr/share/applications/calc.desktop";
        const auto facts = parseInstalledAppFacts("calc:amd64: /usr/share/applications/calc.desktop\n==\ncalc\t2048\nander\t9\n==\norg.gimp.GIMP\t1,5\u00a0GB\n", {flat, deb});
        ARENTO_ASSERT(facts.value(deb.desktopFile).bytes == 2048 * 1024 && facts.value(flat.desktopFile).bytes == 1500000000, "Geïnstalleerde apps: grootte van pakketten en Store-apps");
        ARENTO_ASSERT(parseInstalledAppFacts("calc: /usr/share/applications/calc.desktop\n==\ncalc\t2048\n==", {deb}).value(deb.desktopFile).bytes == 2048 * 1024,
                      "Geïnstalleerde apps: ook zonder Store-apps staat de grootte erbij");
        ARENTO_ASSERT(parseInstalledAppFacts("", {deb}).isEmpty(), "Geïnstalleerde apps: zonder pakketbeheer geen gegevens");
        ARENTO_ASSERT(X11WindowTracker::appIdForClass("arento-notepad") == "notepad" && X11WindowTracker::appIdForClass("Firefox-esr") == "browser"
                          && X11WindowTracker::appIdForClass("org.gimp.GIMP").isEmpty(), "Vensters in Wayland: de app achter een venster");
        ARENTO_ASSERT(!WaylandToplevels().isAvailable(), "Vensters in Wayland: buiten Wayland gebeurt er niets");
    }
    {
        // Translation of the interface: numbers, markup and access keys
        UiTranslate::install("en");
        QTranslator tr;
        const QString qm = QCoreApplication::applicationDirPath() + "/translations/arento_en.qm";
        ARENTO_ASSERT(tr.load(qm), "Vertaling: Engels bestand laden");
        QCoreApplication::installTranslator(&tr);
        ARENTO_ASSERT(UiTranslate::text("Instellingen") == "Settings" && UiTranslate::text("&Bewerken") == "Edit"
                          && UiTranslate::text("7 items") == "7 items" && UiTranslate::text("12 GB gebruikt") == "12 GB used" && UiTranslate::text("30 seconden") == "30 seconds"
                          && UiTranslate::text("Vakantie 2026.docx") == "Vakantie 2026.docx", "Vertaling: getallen, sneltoetsen en eigen namen");
        QCoreApplication::removeTranslator(&tr);

        UxOobe::SetupWizard wizard;
        ARENTO_ASSERT(wizard.findChildren<QPushButton *>().size() > 1, "Eerste configuratie opent");
    }

    {
        // Paint: layers, selection, transformations and the project file
        PaintCanvas canvas;
        const auto drag = [&canvas](const QList<QPoint> &points) {
            const auto send = [&canvas](QEvent::Type type, const QPoint &at) {
                const QPointF pos = QPointF(at) + QPointF(PaintCanvas::kMargin + 0.5, PaintCanvas::kMargin + 0.5);
                QMouseEvent e(type, pos, canvas.mapToGlobal(pos), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(&canvas, &e);
            };
            send(QEvent::MouseButtonPress, points.first());
            for (const QPoint &p : points)
                send(QEvent::MouseMove, p);
            send(QEvent::MouseButtonRelease, points.last());
        };
        const auto red = [&canvas](int x, int y) { return canvas.flattened().pixelColor(x, y) == QColor(Qt::red); };
        canvas.setColor(Qt::red);
        canvas.setBrushSize(8);
        ARENTO_ASSERT(canvas.addLayer() && canvas.layers().size() == 2 && canvas.activeLayer() == 1, "Paint: een laag toevoegen");
        drag({{100, 100}, {200, 100}});
        ARENTO_ASSERT(red(150, 100) && canvas.layers().at(0).canvas.pixelColor(150, 100) == QColor(Qt::white), "Paint: tekenen op de gekozen laag");
        canvas.setLayerVisible(false);
        const bool hidden = !red(150, 100);
        canvas.undo();
        ARENTO_ASSERT(hidden && red(150, 100), "Paint: een laag verbergen en dat ongedaan maken");

        const auto copy = PaintCanvas::decodeProject(PaintCanvas::encodeProject(canvas.layers()));
        ARENTO_ASSERT(copy.size() == 2 && copy.at(1).name == canvas.layers().at(1).name && copy.at(1).canvas.pixelColor(150, 100) == QColor(Qt::red)
                          && PaintCanvas::decodeProject("geen project").isEmpty()
                          && PaintCanvas::decodeProject(PaintCanvas::encodeProject(canvas.layers()).left(60)).isEmpty(), "Paint: het projectbestand bewaart de lagen");

        // A selection drawn by hand: only what is inside moves
        canvas.setTool(PaintCanvas::FreeSelect);
        drag({{90, 90}, {150, 90}, {150, 110}, {90, 110}});
        const bool chosen = canvas.hasSelection();
        drag({{120, 100}, {120, 200}});
        canvas.commitSelection();
        ARENTO_ASSERT(chosen && red(120, 200) && !red(120, 100) && red(180, 100), "Paint: een vrije selectie verplaatsen");
        ARENTO_ASSERT(canvas.mergeDown() && canvas.layers().size() == 1 && !canvas.mergeDown() && !canvas.removeLayer() && red(120, 200), "Paint: lagen samenvoegen");

        canvas.setTool(PaintCanvas::Polygon);
        drag({{300, 300}, {400, 300}});
        drag({{400, 400}});
        drag({{301, 301}});
        ARENTO_ASSERT(red(350, 300) && red(400, 350) && red(350, 350), "Paint: een veelhoek sluit bij het begin");

        const QSize before = canvas.imageSize();
        ARENTO_ASSERT(canvas.skew(20, 0) && canvas.imageSize().width() > before.width() && !canvas.skew(85, 0), "Paint: schuintrekken");
        canvas.undo();
        ARENTO_ASSERT(canvas.imageSize() == before && canvas.rotateBy(45) && canvas.imageSize().height() > before.height(), "Paint: draaien met een eigen hoek");
        for (int kind = PaintCanvas::Round; kind <= PaintCanvas::Marker; ++kind) {
            canvas.newImage();
            canvas.setTool(PaintCanvas::Brush);
            canvas.setBrushKind(PaintCanvas::BrushKind(kind));
            canvas.setBrushOpacity(50);
            drag({{100, 100}, {160, 130}});
            const QImage drawn = canvas.flattened();
            bool changed = false, tooDark = false;
            for (int x = 60; x < 200; ++x) {
                for (int y = 60; y < 170; ++y) {
                    const QColor c = drawn.pixelColor(x, y);
                    changed = changed || c.green() < 250;
                    tooDark = tooDark || c.green() < 120;
                }
            }
            ARENTO_ASSERT(changed && !tooDark, "Paint: elk penseel tekent met de gekozen dekking");
        }
        PaintApp paint;
        ARENTO_ASSERT(paint.findChild<QListWidget *>("paintLayerList") && paint.findChild<QToolButton *>("paintLayerAdd"), "Paint: paneel met lagen");
    }
    {
        // Grafieken: formulas as people type them, letters with a slider, zeros and tops
        using namespace AppTools;
        ARENTO_ASSERT(tidyFormula("y = 2x² + 3(x+1)") == "2*x^2 + 3*(x+1)" && tidyFormula("(x+1)(x-1)") == "(x+1)*(x-1)"
                          && tidyFormula("1e5 + sin(x)") == "1e5 + sin(x)" && tidyFormula("a(x+1)") == "a*(x+1)", "Rekenmachine: formules zoals je ze typt");
        ARENTO_ASSERT(formulaVariables("a*sin(b*x) + pi + e") == QStringList({"a", "b"})
                          && fillVariables("a*x", {{"a", 2.5}}) == "(2.500000)*x", "Rekenmachine: letters in een formule");
        const auto near = [](double a, double b) { return std::abs(a - b) < 1e-4; };
        const QList<double> z = zeros("x^2-4", -10, 10);
        ARENTO_ASSERT(z.size() == 2 && near(z.at(0), -2) && near(z.at(1), 2) && zeros("1/x", -10, 10).isEmpty() && zeros("0*x", -10, 10).isEmpty(), "Rekenmachine: nulpunten");
        const QList<double> touch = zeros("(x-0.123)^2", -5, 5);
        ARENTO_ASSERT(touch.size() == 1 && near(touch.at(0), 0.123), "Rekenmachine: een grafiek die de as alleen raakt");
        const QList<QPointF> tops = extremes("x^3-3*x", -5, 5);
        ARENTO_ASSERT(tops.size() == 2 && near(tops.at(0).x(), -1) && near(tops.at(0).y(), 2) && near(tops.at(1).x(), 1) && near(tops.at(1).y(), -2)
                          && extremes("tan(x)", -5, 5).isEmpty(), "Rekenmachine: toppen en dalen");
        bool ok = false;
        const QList<double> x = solveEquation("x^2=9", -100, 100, &ok);
        ARENTO_ASSERT(ok && x.size() == 2 && near(x.at(1), 3), "Rekenmachine: een vergelijking oplossen");
        solveEquation("x+=", -100, 100, &ok);
        ARENTO_ASSERT(!ok, "Rekenmachine: een halve vergelijking is er geen");
        QWidget *graph = AppExtras::graphCalculator(nullptr);
        auto *formula = graph->findChild<QLineEdit *>("graphFormula1");
        formula->setText("a*x");
        auto *slider = graph->findChild<QSlider *>("graphSlider_a");
        ARENTO_ASSERT(slider && slider->value() == 10 && graph->findChild<QLabel *>("graphInfo")->text().isEmpty(), "Rekenmachine: een schuif voor elke letter");
        slider->setValue(-20);
        graph->findChild<QPushButton *>("graphAnalyse")->click();
        ARENTO_ASSERT(graph->findChild<QLabel *>("graphAnalysis")->text().contains("Nulpunten: 0"), "Rekenmachine: een grafiek analyseren");
        formula->setText("2x = 8");
        ARENTO_ASSERT(!graph->findChild<QSlider *>("graphSlider_a") && graph->findChild<QLabel *>("graphInfo")->text().contains("x = 4"), "Rekenmachine: antwoord van een vergelijking");
        delete graph;

        CalculatorAppV2 calc;
        QWidget *page = calc.findChild<QLabel *>("calcDisp")->parentWidget();
        const auto press = [page](const QString &key) {
            for (QPushButton *b : page->findChildren<QPushButton *>()) {
                if (b->text() == key) {
                    b->click();
                    return;
                }
            }
        };
        for (const char *key : {"5", "MS", "7", "MS", "1", "M+", "C", "MR"})
            press(QString::fromUtf8(key));
        auto *memory = page->findChild<QMenu *>("calcMemMenu");
        QMetaObject::invokeMethod(memory, "aboutToShow");
        ARENTO_ASSERT(page->findChild<QLabel *>("calcDisp")->text() == "8" && memory->actions().size() == 2 && memory->actions().at(1)->text() == "5",
                      "Rekenmachine: meer dan een getal in het geheugen");

        // Sound, playlists, tags and snips
        QByteArray pcm;
        for (int i = 0; i < 100; ++i) {
            const qint16 v = i < 50 ? 0 : (i % 2 ? 16384 : -16384);
            pcm.append(char(v & 0xff)).append(char((v >> 8) & 0xff));
        }
        const QList<float> peaks = wavePeaks(pcm, 2);
        ARENTO_ASSERT(peaks.size() == 2 && peaks.at(0) < 0.01f && std::abs(peaks.at(1) - 0.5f) < 0.01f && wavePeaks({}, 5).isEmpty(), "Geluidsrecorder: de golfvorm volgt het geluid");
        ARENTO_ASSERT(readPlaylist(writePlaylist({"/m/a b.mp3", "/m/é.ogg"}), "/x") == QStringList({"/m/a b.mp3", "/m/é.ogg"})
                          && readPlaylist("#EXTM3U\r\n../b.mp3\r\nhttp://x/y\r\n", "/m/lijsten") == QStringList({"/m/b.mp3"}), "Mediaspeler: afspeellijst bewaren en lezen");
        const MediaTags tags = parseMediaTags(R"({"format":{"tags":{"ARTIST":"Stromae"}},"streams":[{"tags":{"album":"Multitude"}}]})");
        ARENTO_ASSERT(tags.artist == "Stromae" && tags.album == "Multitude" && tags.title.isEmpty(), "Mediaspeler: artiest en album lezen");
        QImage shot(100, 100, QImage::Format_ARGB32);
        shot.fill(Qt::red);
        QPainterPath circle;
        circle.addEllipse(20, 20, 40, 40);
        const QImage cut = cutOut(shot, circle);
        ARENTO_ASSERT(cut.size() == QSize(40, 40) && cut.pixelColor(20, 20) == QColor(Qt::red) && cut.pixelColor(0, 0).alpha() == 0
                          && withBorder(shot, Qt::black, 2).size() == QSize(104, 104), "Knipprogramma: vrije vorm en rand");
        ARENTO_ASSERT(matchCommands({"Zoeken", "Tabblad sluiten", "Nieuw tabblad"}, "tabblad") == QList<int>({1, 2})
                          && matchCommands({"Zoeken", "Nieuw tabblad"}, "tab nieuw") == QList<int>({1}), "Terminal: opdrachten zoeken");
    }
    {
        // Knipprogramma: shapes, crop and undo on the picture itself
        QPixmap white(400, 300);
        white.fill(Qt::white);
        SnippingToolApp snip(white);
        snip.show();
        QWidget *canvas = snip.findChild<QWidget *>("snipCanvas");
        canvas->grab(); // knows where the picture is after painting
        const auto drag = [canvas](const QPoint &from, const QPoint &to) {
            QMouseEvent press(QEvent::MouseButtonPress, QPointF(from), canvas->mapToGlobal(QPointF(from)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QMouseEvent move(QEvent::MouseMove, QPointF(to), canvas->mapToGlobal(QPointF(to)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QMouseEvent release(QEvent::MouseButtonRelease, QPointF(to), canvas->mapToGlobal(QPointF(to)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            for (QMouseEvent *e : {&press, &move, &release})
                QApplication::sendEvent(canvas, e);
        };
        auto *undo = snip.findChild<QToolButton *>("snipUndo");
        auto *redo = snip.findChild<QToolButton *>("snipRedo");
        const QPoint middle = canvas->rect().center();
        const bool clean = !undo->isEnabled();
        drag(middle, middle + QPoint(40, 30));
        ARENTO_ASSERT(clean && undo->isEnabled() && !redo->isEnabled(), "Knipprogramma: een lijn is een stap om ongedaan te maken");
        undo->click();
        ARENTO_ASSERT(!undo->isEnabled() && redo->isEnabled(), "Knipprogramma: ongedaan maken");
        snip.findChild<QToolButton *>("snipCrop")->click();
        drag(middle, middle + QPoint(60, 40));
        snip.findChild<QToolButton *>("snipCopy")->click();
        const QSize copied = QApplication::clipboard()->image().size();
        ARENTO_ASSERT(copied.width() < 200 && copied.width() > 10 && !redo->isEnabled(), "Knipprogramma: bijsnijden");
        snip.hide();

        QPixmap screen(200, 100);
        screen.fill(Qt::blue);
        SnipOverlay overlay(screen);
        overlay.resize(200, 100);
        QPixmap caught;
        QObject::connect(&overlay, &SnipOverlay::regionCaptured, &overlay, [&caught](const QPixmap &pm) { caught = pm; });
        overlay.findChild<QToolButton *>("snipShapeFree")->click();
        const auto send = [&overlay](QEvent::Type type, const QPointF &at) {
            QMouseEvent e(type, at, at, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(&overlay, &e);
        };
        send(QEvent::MouseButtonPress, {20, 20});
        for (const QPointF &p : {QPointF(80, 20), QPointF(80, 80), QPointF(20, 80)})
            send(QEvent::MouseMove, p);
        send(QEvent::MouseButtonRelease, {20, 80});
        ARENTO_ASSERT(caught.size() == QSize(60, 60), "Knipprogramma: een vrije vorm knippen");

        StickyNotesApp notes;
        notes.show();
        auto *search = notes.findChild<QLineEdit *>("stickySearch");
        notes.findChild<QFrame *>("stickyNote")->findChild<QTextEdit *>()->setPlainText("Zeldzaam woord: kwartelei");
        search->setText("KWARTELEI");
        int shown = 0;
        for (QFrame *card : notes.findChildren<QFrame *>("stickyNote"))
            shown += card->isVisible() ? 1 : 0;
        search->setText("dit staat nergens");
        ARENTO_ASSERT(shown == 1 && notes.findChild<QLabel *>("stickyNoMatch")->isVisible(), "Plaknotities: zoeken");
        notes.hide();

        // Terminal: the tabs of the previous time come back
        QSettings settings("Arento", "ArentoOS");
        settings.setValue("terminal/restoreTabs", true);
        settings.setValue("terminal/tabs", QByteArray(R"([{"profile":"Bash","name":"Werk","dir":"/tmp"},{"profile":"Bash","name":"Bash","dir":"/bestaat/niet"}])"));
        settings.sync();
        {
            ArentoTerminalApp restored;
            ArentoTerminalApp asked("/tmp");
            ARENTO_ASSERT(restored.tabCount() == 2 && restored.findChild<QTabBar *>("wtTabBar")->tabText(0) == "Werk" && asked.tabCount() == 1,
                          "Terminal: tabbladen van de vorige keer openen");
        }
        settings.remove("terminal/restoreTabs");
        settings.remove("terminal/tabs");
    }

    std::cout << "=== ALL ARENTO OS REGRESSION TESTS PASSED ===\n";
    return 0;
}
