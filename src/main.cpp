#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QIcon>
#include <QCommandLineParser>
#include <QSettings>
#include "desktop.h"
#include "explorer.h"
#include "settings.h"
#include "store.h"
#include "security.h"
#include "hardware.h"
#include "recovery.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("Arento OS");
    app.setOrganizationName("Arento");
    QIcon::setThemeName("Adwaita");
    QIcon::setFallbackThemeName("hicolor");

    // Multi-process standalone app mode: `arento --app=explorer|settings|store|security|drivers`
    // Allows running core Arento apps in isolated OS processes so a single app crash
    // never brings down the taskbar or desktop shell.
    QString standaloneApp;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg.startsWith("--app=")) {
            standaloneApp = arg.mid(6).trimmed().toLower();
            break;
        }
    }

    if (!standaloneApp.isEmpty()) {
        const bool dark = QSettings("Arento", "ArentoOS").value("theme/dark", false).toBool();
        QWidget *w = nullptr;
        if (standaloneApp == "explorer") {
            auto *ex = new Explorer;
            ex->setDarkTheme(dark);
            w = ex;
        } else if (standaloneApp == "settings") {
            auto *st = new SettingsApp;
            st->setDarkTheme(dark);
            w = st;
        } else if (standaloneApp == "store") {
            auto *sr = new StoreAppV2;
            sr->setDarkTheme(dark);
            w = sr;
        } else if (standaloneApp == "security") {
            auto *sc = new SecurityCenterApp;
            sc->setDarkTheme(dark);
            w = sc;
        } else if (standaloneApp == "drivers") {
            auto *dr = new DriverManagerApp;
            dr->setDarkTheme(dark);
            w = dr;
        } else if (standaloneApp == "recovery") {
            w = new RecoveryCenterWidget(dark);
            w->setWindowTitle("Arento Systeemherstel");
            w->resize(820, 560);
        }
        if (w) {
            w->setAttribute(Qt::WA_DeleteOnClose);
            w->show();
            return app.exec();
        }
    }

    Desktop desktop;
    desktop.setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnBottomHint);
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
