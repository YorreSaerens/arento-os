#pragma once
#include <QString>

class QApplication;
class QDialog;
class QMenu;
class QWidget;

// Global Fluent Window Chrome & Compositor-Acrylic manager:
//  - Replaces Openbox/WM titlebars on QMessageBox, QFileDialog, QInputDialog & all QDialogs with Arento Fluent titlebars
//  - Upgrades every QMenu context menu to true rounded 8px compositor-Acrylic blur
//  - Generates GTK3/GTK4 Fluent CSD CSS, Openbox no-decor rules, and Wine frameless X11 Driver config
namespace FluentChrome {

void install(QApplication *app);
void setDarkTheme(bool dark);
bool isDarkTheme();

// Explicitly decorate a QDialog or QMenu (also called automatically by the global event filter)
bool decorateDialog(QDialog *dlg, bool dark);
bool decorateMenu(QMenu *menu, bool dark);
bool isDecorated(const QWidget *w);

// External app Fluent CSD configuration generators (pure & unit-testable)
QString generateGtkCss(bool dark);
QString generateOpenboxAppRules();
bool applyWineDecorations(const QString &winePrefix = QString(), bool dark = false);

} // namespace FluentChrome
