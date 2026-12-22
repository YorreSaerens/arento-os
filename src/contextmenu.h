#pragma once
// Windows 11 context menus: compact command bar (Knippen / Kopiëren / Naam wijzigen / Delen /
// Verwijderen) on top, Fluent icons in front of every item, the shortcut right-aligned, and
// "Meer opties weergeven" (Shift+F10) that opens the classic menu with every extra action.
#include <QDir>
#include <QList>
#include <QPoint>
#include <QString>
#include <functional>
#include "newfile.h"

class QAction;
class QMenu;
class QWidget;

namespace ContextMenu {

struct Command {
    QString glyph;              // FluentFont glyph name
    QString tip;                // tooltip + accessible name
    std::function<void()> run;
    bool enabled = true;
};

// Heap menu that deletes itself when closed; marked as a Windows 11 menu.
QMenu *create(QWidget *parent);
// Row of icon buttons as the first entry; a click closes the menu, then runs the command.
QWidget *addCommandBar(QMenu *menu, const QList<Command> &commands);
// Item with a Fluent icon (glyph may be empty) and an optional right-aligned shortcut hint.
QAction *addItem(QMenu *menu, const QString &glyph, const QString &text, std::function<void()> run,
                 const QString &shortcut = QString());
QMenu *addSubmenu(QMenu *menu, const QString &glyph, const QString &text);
// Radio-style choice inside a submenu (the checked one shows a dot / check like Windows).
QAction *addChoice(QMenu *menu, const QString &text, bool checked, std::function<void()> run);
// "Meer opties weergeven  Shift+F10": closes this menu and opens the classic one in its place.
// Shift+F10 while the menu is open does the same.
QAction *addShowMoreOptions(QMenu *menu, std::function<void(QMenu *)> fillClassic);
// Shift+right-click opens the classic menu directly (as in Windows).
bool classicRequested();
QMenu *showClassic(QWidget *parent, const QPoint &globalPos, const std::function<void(QMenu *)> &fillClassic);

// Helpers for tests and callers
QString shortcutOf(const QAction *action);   // the hint after '\t', or empty
QString labelOf(const QAction *action);      // text without the hint and '&'
QWidget *commandBarOf(const QMenu *menu);    // nullptr if the menu has none

} // namespace ContextMenu

namespace DesktopView {
// "Sorteren op" keys: name, size, type, date
QDir::SortFlags sortFlags(const QString &key);
// "Weergave" icon sizes: large 64, medium 48, small 32 (anything else -> 48)
int iconSize(const QString &key);

// Callbacks of the desktop's empty-space menu (any may be empty)
struct MenuHandlers {
    std::function<void(const QString &)> setIconSize;   // "large" / "medium" / "small"
    std::function<void(const QString &)> setSort;       // "name" / "size" / "type" / "date"
    std::function<void(bool)> showIcons;
    bool autoArrange = false;
    bool alignToGrid = true;
    std::function<void(bool)> setAutoArrange;
    std::function<void(bool)> setAlignToGrid;
    std::function<void()> paste;                        // only with files on the clipboard
    std::function<void()> refresh;
    std::function<void()> newFolder;
    std::function<void(const NewFile::Kind &)> newFile;
    std::function<void()> newShortcut;
    std::function<void()> displaySettings;
    std::function<void()> personalization;
    std::function<void()> openTerminal;
    std::function<void()> nextBackground;               // only with a slideshow
    std::function<void(QMenu *)> fillClassic;           // "Meer opties weergeven"
};
// Windows 11 desktop menu: Weergave >, Sorteren op >, Vernieuwen | Nieuw > |
// Beeldscherminstellingen, Persoonlijke instellingen | Openen in Terminal | Meer opties weergeven.
// Not shown; deletes itself when closed.
QMenu *buildMenu(QWidget *parent, const QString &sizeKey, const QString &sortKey, bool iconsShown,
                 const MenuHandlers &handlers);
} // namespace DesktopView
