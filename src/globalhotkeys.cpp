#include "globalhotkeys.h"
#include <QGuiApplication>
#include <QSocketNotifier>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/XF86keysym.h>

static int x11IgnoreBadAccess(Display *, XErrorEvent *)
{
    return 0;
}

GlobalHotkeyManager::GlobalHotkeyManager(QObject *parent)
    : QObject(parent)
{
    if (QGuiApplication::platformName() == "xcb") {
        auto *dpy = XOpenDisplay(nullptr);
        if (dpy) {
            m_display = dpy;
            m_notifier = new QSocketNotifier(ConnectionNumber(dpy), QSocketNotifier::Read, this);
            connect(m_notifier, &QSocketNotifier::activated, this, &GlobalHotkeyManager::processX11Events);
        }
    }
}

GlobalHotkeyManager::~GlobalHotkeyManager()
{
    unregisterAll();
    if (m_notifier) {
        m_notifier->setEnabled(false);
        delete m_notifier;
        m_notifier = nullptr;
    }
    if (m_display) {
        XCloseDisplay(static_cast<Display *>(m_display));
        m_display = nullptr;
    }
}

bool GlobalHotkeyManager::registerHotkey(int actionId, unsigned int keysym, unsigned int modifiers)
{
    if (!m_display)
        return false;
    auto *dpy = static_cast<Display *>(m_display);
    const KeyCode kc = XKeysymToKeycode(dpy, keysym);
    if (kc == 0)
        return false;

    Window root = DefaultRootWindow(dpy);
    auto prevHandler = XSetErrorHandler(x11IgnoreBadAccess);

    // Grab across all NumLock (Mod2Mask) and CapsLock (LockMask) combinations
    const unsigned int lockMasks[4] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask};
    for (unsigned int lm : lockMasks) {
        XGrabKey(dpy, kc, modifiers | lm, root, False, GrabModeAsync, GrabModeAsync);
    }
    XSync(dpy, False);
    XSetErrorHandler(prevHandler);

    m_grabs.append({static_cast<unsigned int>(kc), modifiers, actionId});
    return true;
}

void GlobalHotkeyManager::registerDefaults()
{
    if (!m_display)
        return;

    const unsigned int Super = Mod4Mask;
    const unsigned int Shift = ShiftMask;
    const unsigned int Ctrl  = ControlMask;

    registerHotkey(ActExplorer,     XK_e,      Super);
    registerHotkey(ActSettings,     XK_i,      Super);
    registerHotkey(ActLock,         XK_l,      Super);
    registerHotkey(ActRun,          XK_r,      Super);
    registerHotkey(ActClipboard,    XK_v,      Super);
    registerHotkey(ActEmoji,        XK_period, Super);
    registerHotkey(ActGameBar,      XK_g,      Super);
    registerHotkey(ActSnip,         XK_s,      Super | Shift);
    registerHotkey(ActColorPicker,  XK_c,      Super | Shift);
    registerHotkey(ActAlwaysOnTop,  XK_t,      Super | Ctrl);
    registerHotkey(ActOsk,          XK_o,      Super | Ctrl);
    registerHotkey(ActCaptions,     XK_l,      Super | Ctrl);
    registerHotkey(ActMagnifierIn,  XK_plus,   Super);
    registerHotkey(ActMagnifierIn,  XK_equal,  Super);
    registerHotkey(ActMagnifierOut, XK_minus,  Super);
    registerHotkey(ActSnapLayouts,  XK_z,      Super);
    registerHotkey(ActSnapLeft,     XK_Left,   Super);
    registerHotkey(ActSnapRight,    XK_Right,  Super);
    registerHotkey(ActSnapUp,       XK_Up,     Super);
    registerHotkey(ActTaskView,     XK_Tab,    Super);
    registerHotkey(ActQuickSettings, XK_a,     Super);
    registerHotkey(ActNotifications, XK_n,     Super);
    registerHotkey(ActWidgets,       XK_w,     Super);

    // Hardware volume & brightness keys
    registerHotkey(ActVolUp,        XF86XK_AudioRaiseVolume,  0);
    registerHotkey(ActVolDown,      XF86XK_AudioLowerVolume,  0);
    registerHotkey(ActVolMute,      XF86XK_AudioMute,         0);
    registerHotkey(ActBrightUp,     XF86XK_MonBrightnessUp,   0);
    registerHotkey(ActBrightDown,   XF86XK_MonBrightnessDown, 0);
}

void GlobalHotkeyManager::unregisterAll()
{
    if (!m_display)
        return;
    auto *dpy = static_cast<Display *>(m_display);
    Window root = DefaultRootWindow(dpy);
    const unsigned int lockMasks[4] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask};
    for (const auto &g : m_grabs) {
        for (unsigned int lm : lockMasks) {
            XUngrabKey(dpy, static_cast<int>(g.keycode), g.mods | lm, root);
        }
    }
    XSync(dpy, False);
    m_grabs.clear();
}

void GlobalHotkeyManager::processX11Events()
{
    if (!m_display)
        return;
    auto *dpy = static_cast<Display *>(m_display);
    while (XPending(dpy) > 0) {
        XEvent ev;
        XNextEvent(dpy, &ev);
        if (ev.type == KeyPress) {
            const unsigned int cleanMods = ev.xkey.state & (ShiftMask | ControlMask | Mod1Mask | Mod4Mask);
            for (const auto &g : m_grabs) {
                if (g.keycode == ev.xkey.keycode && g.mods == cleanMods) {
                    emit hotkeyTriggered(g.actionId);
                    break;
                }
            }
        }
    }
}
