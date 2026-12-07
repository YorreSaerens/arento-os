#pragma once
#include <QObject>
#include <QList>
#include <QString>
#include <QStringList>

class QSocketNotifier;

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
        ActAltTab,
        ActAltShiftTab,
        ActAltF4
    };

signals:
    void hotkeyTriggered(int actionId);

private:
    void processX11Events();

    struct GrabEntry {
        unsigned int keycode = 0;
        unsigned int mods = 0;
        int actionId = 0;
    };
    QList<GrabEntry> m_grabs;
    void *m_display = nullptr; // Display*
    QSocketNotifier *m_notifier = nullptr;
};
