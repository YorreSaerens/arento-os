#include "globalhotkeys.h"
#include <QGuiApplication>
#include <QSocketNotifier>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <X11/Xlib.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <X11/XF86keysym.h>

static bool g_grabFailed = false;

static int x11IgnoreBadAccess(Display *, XErrorEvent *ev)
{
    if (ev && ev->error_code == BadAccess)
        g_grabFailed = true;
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
            // A click in another window never reaches this connection (we only grab keys)
            m_superPoll = new QTimer(this);
            m_superPoll->setInterval(20);
            connect(m_superPoll, &QTimer::timeout, this, &GlobalHotkeyManager::notePointerButtons);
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
    for (const auto &g : m_grabs) {
        if (g.keycode == static_cast<unsigned int>(kc) && g.mods == modifiers)
            return true; // already grabbed successfully
    }
    auto prevHandler = XSetErrorHandler(x11IgnoreBadAccess);
    g_grabFailed = false;

    // Grab across all NumLock (Mod2Mask) and CapsLock (LockMask) combinations
    const unsigned int lockMasks[4] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask};
    for (unsigned int lm : lockMasks) {
        XGrabKey(dpy, kc, modifiers | lm, root, False, GrabModeAsync, GrabModeAsync);
    }
    XSync(dpy, False);
    XSetErrorHandler(prevHandler);
    if (g_grabFailed) {
        // Another client (usually the WM) owns this combination; undo partial grabs so a retry can succeed
        for (unsigned int lm : lockMasks)
            XUngrabKey(dpy, kc, modifiers | lm, root);
        XSync(dpy, False);
        g_grabFailed = false;
        return false;
    }

    m_grabs.append({static_cast<unsigned int>(kc), modifiers, actionId});
    return true;
}

void GlobalHotkeyManager::registerWindowSwitchKeys()
{
    if (!m_display)
        return;
    const bool ok = registerHotkey(ActAltTab, XK_Tab, Mod1Mask)
                  & registerHotkey(ActAltShiftTab, XK_Tab, Mod1Mask | ShiftMask)
                  & registerHotkey(ActAltF4, XK_F4, Mod1Mask);
    if (ok)
        return;
    // Openbox still owns the keys: strip them from its rc.xml, reconfigure, then retry once
    if (releaseOpenboxWindowKeybinds()) {
        QTimer::singleShot(1500, this, [this] {
            registerHotkey(ActAltTab, XK_Tab, Mod1Mask);
            registerHotkey(ActAltShiftTab, XK_Tab, Mod1Mask | ShiftMask);
            registerHotkey(ActAltF4, XK_F4, Mod1Mask);
        });
    }
}

QString GlobalHotkeyManager::stripOpenboxKeybinds(const QString &rcXml, const QStringList &keys, bool *changed)
{
    // Openbox nests <keybind> elements for key chains, so match each opening tag with its own
    // closing tag by counting the depth
    static const QRegularExpression tag(QStringLiteral(R"(<keybind\b[^>]*?(/?)>|</keybind\s*>)"),
                                        QRegularExpression::CaseInsensitiveOption);
    QString out = rcXml;
    bool any = false;
    // Same text with XML comments and CDATA sections blanked out, so commented-out keybinds are not
    // counted and a "<!--" that is plain CDATA text does not hide what follows. Whichever of the two
    // opens first wins (each is plain text inside the other).
    auto masked = [](const QString &s) {
        QString m = s;
        qsizetype i = 0;
        for (;;) {
            const qsizetype comment = s.indexOf(QLatin1String("<!--"), i);
            const qsizetype cdata = s.indexOf(QLatin1String("<![CDATA["), i);
            if (comment < 0 && cdata < 0)
                break;
            const bool isComment = cdata < 0 || (comment >= 0 && comment < cdata);
            i = isComment ? comment : cdata;
            qsizetype e = isComment ? s.indexOf(QLatin1String("-->"), i + 4)
                                    : s.indexOf(QLatin1String("]]>"), i + 9);
            e = e < 0 ? s.size() : e + 3;
            for (qsizetype k = i; k < e; ++k)
                if (m.at(k) != '\n') m[k] = ' ';
            i = e;
        }
        return m;
    };
    for (const QString &key : keys) {
        const QRegularExpression open(
            QStringLiteral(R"(<keybind\s+key="%1"[^>]*>)").arg(QRegularExpression::escape(key)),
            QRegularExpression::CaseInsensitiveOption);
        qsizetype from = 0;
        for (;;) {
            const QString scan = masked(out);
            const auto start = open.match(scan, from);
            if (!start.hasMatch())
                break;
            qsizetype begin = start.capturedStart();
            qsizetype end = -1;
            int depth = 0;
            auto it = tag.globalMatch(scan, begin);
            while (it.hasNext()) {
                const auto m = it.next();
                if (m.captured(0).startsWith(QLatin1String("</")))
                    --depth;
                else if (m.captured(1).isEmpty())
                    ++depth;
                if (depth <= 0) {
                    end = m.capturedEnd();
                    break;
                }
            }
            if (end < 0) { // unbalanced: leave the file as it is
                from = start.capturedEnd();
                continue;
            }
            while (begin > 0 && (out.at(begin - 1) == ' ' || out.at(begin - 1) == '\t'))
                --begin;
            while (end < out.size() && (out.at(end) == ' ' || out.at(end) == '\t'))
                ++end;
            if (end < out.size() && out.at(end) == '\n')
                ++end;
            out.remove(begin, end - begin);
            from = begin;
            any = true;
        }
    }
    if (changed)
        *changed = any;
    return out;
}

bool GlobalHotkeyManager::releaseOpenboxWindowKeybinds()
{
    // Only touch the WM config inside a real Arento X11 session running Openbox
    if (QGuiApplication::platformName() != "xcb")
        return false;
    if (!qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("Arento", Qt::CaseInsensitive))
        return false;
    if (QStandardPaths::findExecutable("openbox").isEmpty())
        return false;

    const QString cfgDir = QDir::homePath() + "/.config/openbox";
    const QString userRc = cfgDir + "/rc.xml";
    QString xml;
    QFile in(QFile::exists(userRc) ? userRc : QStringLiteral("/etc/xdg/openbox/rc.xml"));
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    xml = QString::fromUtf8(in.readAll());
    in.close();

    bool changed = false;
    const QString patched = stripOpenboxKeybinds(
        xml, {QStringLiteral("A-Tab"), QStringLiteral("A-S-Tab"), QStringLiteral("A-F4"), QStringLiteral("W-e")}, &changed);
    if (!changed)
        return false;

    QDir().mkpath(cfgDir);
    QSaveFile out(userRc);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    out.write(patched.toUtf8());
    if (!out.commit())
        return false;
    QProcess::startDetached(QStringLiteral("openbox"), {QStringLiteral("--reconfigure")});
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
    registerHotkey(ActEmoji,        XK_semicolon, Super); // without Shift on a Belgian keyboard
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
    registerHotkey(ActWinX,          XK_x,     Super);
    registerHotkey(ActSecurity,      XK_Delete,    Ctrl | Mod1Mask);
    registerHotkey(ActSecurity,      XK_KP_Delete, Ctrl | Mod1Mask);
    registerHotkey(ActTaskManager,   XK_Escape,    Ctrl | Shift);
    registerHotkey(ActPrintScreen,   XK_Print,     0);
    registerHotkey(ActPrintWindow,   XK_Print,     Mod1Mask);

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

bool GlobalHotkeyManager::escapeIsDown()
{
    if (!m_display)
        return false;
    auto *dpy = static_cast<Display *>(m_display);
    const KeyCode kc = XKeysymToKeycode(dpy, XK_Escape);
    char keys[32] = {0};
    XQueryKeymap(dpy, keys);
    // Xlib may have buffered key events while waiting for the reply: the socket stays quiet then
    if (XEventsQueued(dpy, QueuedAlready) > 0)
        processX11Events();
    return kc != 0 && (keys[kc / 8] & (1 << (kc % 8)));
}

void GlobalHotkeyManager::notePointerButtons()
{
    if (!m_display || !m_superDown)
        return;
    auto *dpy = static_cast<Display *>(m_display);
    Window root = 0, child = 0;
    int rootX = 0, rootY = 0, winX = 0, winY = 0;
    unsigned int mask = 0;
    XQueryPointer(dpy, DefaultRootWindow(dpy), &root, &child, &rootX, &rootY, &winX, &winY, &mask);
    if (mask & (Button1Mask | Button2Mask | Button3Mask))
        m_superUsed = true;
    // XQueryPointer can queue events without waking the socket notifier
    if (XEventsQueued(dpy, QueuedAlready) > 0)
        processX11Events();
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
    if (m_superPoll)
        m_superPoll->stop();
    m_superDown = false;
    m_superUsed = false;
}

static int qtKeyForKeysym(KeySym ks)
{
    if (ks >= XK_a && ks <= XK_z) return Qt::Key_A + static_cast<int>(ks - XK_a);
    if (ks >= XK_A && ks <= XK_Z) return Qt::Key_A + static_cast<int>(ks - XK_A);
    if (ks >= XK_0 && ks <= XK_9) return Qt::Key_0 + static_cast<int>(ks - XK_0);
    if (ks >= XK_F1 && ks <= XK_F12) return Qt::Key_F1 + static_cast<int>(ks - XK_F1);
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
                    if (m_superPoll)
                        m_superPoll->start();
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
                if (m_superPoll)
                    m_superPoll->stop();
                m_superDown = false;
                m_superUsed = false;
                if (toggle)
                    emit hotkeyTriggered(ActStart);
            }
        }
    }
}
