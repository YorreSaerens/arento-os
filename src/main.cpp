#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QIcon>
#include "desktop.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QIcon::setThemeName("Adwaita");
    QIcon::setFallbackThemeName("hicolor");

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
