#include "globalhotkeys.h"
#include <QGuiApplication>
#include <QSocketNotifier>
#include <X11/Xlib.h>
#include <X11/XKBlib.h>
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
            // Without detectable auto-repeat X sends Release/Press pairs while Super is held,
            // which would make the "Win key alone" gesture toggle Start repeatedly.
            Bool supported = False;
            XkbSetDetectableAutoRepeat(dpy, True, &supported);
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

    // Win key on its own: grab Super_L / Super_R without modifiers. While Super is held
    // the passive grab turns into an active keyboard grab, so every Super+<key> combo is
    // delivered here; unmatched combos are forwarded via superComboPressed(). Start is
    // toggled on *release* only when no other key was pressed in between (Windows 11).
    {
        auto *dpy = static_cast<Display *>(m_display);
        Window root = DefaultRootWindow(dpy);
        auto prevHandler = XSetErrorHandler(x11IgnoreBadAccess);
        const unsigned int lockMasks[4] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask};
        for (unsigned int ks : {static_cast<unsigned int>(XK_Super_L), static_cast<unsigned int>(XK_Super_R)}) {
            const KeyCode kc = XKeysymToKeycode(dpy, ks);
            if (kc == 0 || m_superKeycodes.contains(kc))
                continue;
            for (unsigned int lm : lockMasks)
                XGrabKey(dpy, kc, lm, root, False, GrabModeAsync, GrabModeAsync);
            m_superKeycodes.append(kc);
        }
        XSync(dpy, False);
        XSetErrorHandler(prevHandler);
    }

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
    for (unsigned int kc : m_superKeycodes) {
        for (unsigned int lm : lockMasks)
            XUngrabKey(dpy, static_cast<int>(kc), lm, root);
    }
    XSync(dpy, False);
    m_grabs.clear();
    m_superKeycodes.clear();
    m_superDown = false;
    m_superUsed = false;
}

static int qtKeyForKeysym(KeySym ks)
{
    if (ks >= XK_a && ks <= XK_z) return Qt::Key_A + static_cast<int>(ks - XK_a);
    if (ks >= XK_A && ks <= XK_Z) return Qt::Key_A + static_cast<int>(ks - XK_A);
    if (ks >= XK_0 && ks <= XK_9) return Qt::Key_0 + static_cast<int>(ks - XK_0);
    switch (ks) {
    case XK_Left:        return Qt::Key_Left;
    case XK_Right:       return Qt::Key_Right;
    case XK_Up:          return Qt::Key_Up;
    case XK_Down:        return Qt::Key_Down;
    case XK_Tab:         return Qt::Key_Tab;
    case XK_period:      return Qt::Key_Period;
    case XK_comma:       return Qt::Key_Comma;
    case XK_plus:
    case XK_KP_Add:      return Qt::Key_Plus;
    case XK_equal:       return Qt::Key_Equal;
    case XK_minus:
    case XK_KP_Subtract: return Qt::Key_Minus;
    case XK_space:       return Qt::Key_Space;
    case XK_Return:      return Qt::Key_Return;
    case XK_Escape:      return Qt::Key_Escape;
    case XK_Home:        return Qt::Key_Home;
    case XK_End:         return Qt::Key_End;
    case XK_Print:       return Qt::Key_Print;
    case XK_Pause:       return Qt::Key_Pause;
    default:             return 0;
    }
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
            const unsigned int kc = ev.xkey.keycode;
            if (m_superKeycodes.contains(kc)) {
                if (!m_superDown) {
                    m_superDown = true;
                    m_superUsed = false;
                }
                continue; // auto-repeat of a held Super key
            }
            if (m_superDown)
                m_superUsed = true;

            const unsigned int cleanMods = ev.xkey.state & (ShiftMask | ControlMask | Mod1Mask | Mod4Mask);
            bool matched = false;
            for (const auto &g : m_grabs) {
                if (g.keycode == kc && g.mods == cleanMods) {
                    emit hotkeyTriggered(g.actionId);
                    matched = true;
                    break;
                }
            }
            if (!matched && (m_superDown || (cleanMods & Mod4Mask))) {
                const int qtKey = qtKeyForKeysym(XLookupKeysym(&ev.xkey, 0));
                if (qtKey != 0) {
                    int qmods = Qt::MetaModifier;
                    if (cleanMods & ShiftMask)   qmods |= Qt::ShiftModifier;
                    if (cleanMods & ControlMask) qmods |= Qt::ControlModifier;
                    if (cleanMods & Mod1Mask)    qmods |= Qt::AltModifier;
                    emit superComboPressed(qtKey, qmods);
                }
            }
        } else if (ev.type == KeyRelease) {
            if (m_superKeycodes.contains(ev.xkey.keycode)) {
                const bool toggle = superTapShouldToggle(m_superDown, m_superUsed, false);
                m_superDown = false;
                m_superUsed = false;
                if (toggle)
                    emit hotkeyTriggered(ActStart);
            }
        } else if (ev.type == ButtonPress && m_superDown) {
            m_superUsed = true;
        }
    }
}
