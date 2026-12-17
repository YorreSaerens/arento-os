#pragma once
// Windows 11 system menus and dialogs:
//  - Win+X / right-click Start: the "power user" quick-link menu
//  - Alt+F4 on the desktop: the "shut down" dialog
//  - Ctrl+Alt+Del: the full-screen security options screen
#include <QDialog>
#include <QList>
#include <QMap>
#include <QPixmap>
#include <QString>
#include <QStringList>
#include <QWidget>
#include <functional>

class QComboBox;
class QLabel;
class QMenu;
class QPushButton;
class QToolButton;

namespace WinXMenu {

struct Entry {
    QString label;            // with '&' mnemonic, like Windows
    QString action;           // action id handled by Desktop::runWinXAction
    bool separatorBefore = false;
};

// Main entries, top to bottom (the power submenu sits between "Uitvoeren" and "Bureaublad").
QList<Entry> entries();
// "Afsluiten of afmelden" submenu.
QList<Entry> powerEntries();
// Builds the menu (owned by parent). onAction receives the action id.
QMenu *build(QWidget *parent, bool dark, const std::function<void(const QString &)> &onAction);
// Top-left position so the menu sits just above the Start button, kept on screen.
QPoint popupPosition(const QRect &startButton, const QSize &menuSize, const QRect &screen);

} // namespace WinXMenu

// Win+Ctrl+F4: window -> desktop map after closing desktop `closed`. Its windows move to the
// desktop on the left (or the new first desktop), higher desktops shift down by one.
QMap<int, int> remapDesktopsAfterClose(const QMap<int, int> &windowDesktop, int closed);

// Alt+F4 with nothing but the desktop focused.
class ShutdownDialog : public QDialog
{
    Q_OBJECT
public:
    struct Option { QString action; QString label; QString description; };
    static QList<Option> options();
    static QString defaultAction(); // last choice, else "shutdown"

    explicit ShutdownDialog(QWidget *parent = nullptr);
    QString selectedAction() const;
    void setSelectedAction(const QString &action);
    QComboBox *comboBox() const { return m_combo; }
    QString descriptionText() const;

    void accept() override; // remembers the choice, then emits actionChosen

signals:
    void actionChosen(const QString &action);


private:
    void updateDescription();
    QComboBox *m_combo = nullptr;
    QLabel *m_desc = nullptr;
};

// Ctrl+Alt+Del: full-screen overlay with Lock / Switch user / Sign out / Change password / Task Manager.
class SecurityScreen : public QWidget
{
    Q_OBJECT
public:
    struct Option { QString action; QString label; };
    static QList<Option> options();

    explicit SecurityScreen(QWidget *parent = nullptr);
    // Shows the screen over `screen`, on a darkened blur of what is there now.
    void open(const QRect &screen);
    void dismiss();
    QList<QPushButton *> optionButtons() const { return m_buttons; }
    QPushButton *cancelButton() const { return m_cancel; }
    QToolButton *powerButton() const { return m_power; }
    int focusedIndex() const;

signals:
    // lock, switchuser, signout, password, taskmgr, sleep, shutdown, restart
    void actionRequested(const QString &action);
    void cancelled();

protected:
    void paintEvent(QPaintEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    void choose(const QString &action);
    void moveFocus(int delta, bool withCorners = false);
    QPixmap m_backdrop;
    QWidget *m_column = nullptr;
    QList<QPushButton *> m_buttons;
    QPushButton *m_cancel = nullptr;
    QToolButton *m_power = nullptr;
    QToolButton *m_network = nullptr;
    QToolButton *m_access = nullptr;
};
