#pragma once
#include <QObject>
#include <QList>
#include <QString>
#include <QStringList>

class QSocketNotifier;
class QTimer;

// Real X11 root-window global hotkey manager using XGrabKey + QSocketNotifier on X11 fd.
// Works even when Firefox, Terminal, Steam, or a fullscreen game has focus!
class GlobalHotkeyManager : public QObject
{
    Q_OBJECT
public:
    explicit GlobalHotkeyManager(QObject *parent = nullptr);
    ~GlobalHotkeyManager() override;

    void registerDefaults();
    // Window switching keys (Alt+Tab, Alt+Shift+Tab, Alt+F4). Openbox grabs these by default, so the
    // shell first strips them from ~/.config/openbox/rc.xml (Arento session only) and retries the grab.
    void registerWindowSwitchKeys();
    static bool releaseOpenboxWindowKeybinds();
    // Pure helper (unit-testable): removes <keybind key="..."> blocks for the given keys from rc.xml text
    static QString stripOpenboxKeybinds(const QString &rcXml, const QStringList &keys, bool *changed = nullptr);
    bool registerHotkey(int actionId, unsigned int keysym, unsigned int modifiers);
    void unregisterAll();
    int registeredCount() const { return m_grabs.size(); }
    // Physical Escape key state, whichever window has focus
    bool escapeIsDown();

    enum ActionId {
        ActExplorer = 1,
        ActSettings,
        ActLock,
        ActRun,
        ActClipboard,
        ActEmoji,
        ActGameBar,
        ActSnip,
        ActColorPicker,
        ActAlwaysOnTop,
        ActMagnifierIn,
        ActMagnifierOut,
        ActOsk,
        ActCaptions,
        ActVolUp,
        ActVolDown,
        ActVolMute,
        ActBrightUp,
        ActBrightDown,
        ActSnapLayouts,
        ActSnapLeft,
        ActSnapRight,
        ActSnapUp,
        ActTaskView,
        ActQuickSettings,
        ActNotifications,
        ActWidgets,
        ActStart,         // Super pressed and released on its own (Windows: toggle Start)
        ActAltTab,
        ActAltShiftTab,
        ActAltF4,
        ActWinX,
        ActSecurity,      // Ctrl+Alt+Del
        ActTaskManager,   // Ctrl+Shift+Esc
        ActPrintScreen,   // PrtScn: choose a region
        ActPrintWindow    // Alt+PrtScn: active window to the clipboard
    };

    // Pure decision helper for the "Win key alone" gesture (unit-testable without X11):
    // returns true when a Super release should toggle Start.
    static bool superTapShouldToggle(bool superWasDown, bool otherKeyPressed, bool autoRepeat)
    {
        return superWasDown && !otherKeyPressed && !autoRepeat;
    }

signals:
    void hotkeyTriggered(int actionId);
    // A Super+<key> combination that has no dedicated grab. While Super is held the
    // keyboard is actively grabbed by us, so these are forwarded to the shell
    // (qtKey = Qt::Key, qtModifiers = Qt::KeyboardModifiers incl. MetaModifier).
    void superComboPressed(int qtKey, int qtModifiers);

private:
    void processX11Events();
    void notePointerButtons();

    struct GrabEntry {
        unsigned int keycode = 0;
        unsigned int mods = 0;
        int actionId = 0;
    };
    QList<GrabEntry> m_grabs;
    QList<unsigned int> m_superKeycodes;
    bool m_superDown = false;
    bool m_superUsed = false;
    QTimer *m_superPoll = nullptr; // watches the mouse buttons while Super is held
    void *m_display = nullptr; // Display*
    QSocketNotifier *m_notifier = nullptr;
};
