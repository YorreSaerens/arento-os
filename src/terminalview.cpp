#include "terminalview.h"
#include "appconnect.h"
#include <QDesktopServices>
#include <QFileInfo>
#include <QImage>
#include <QUrl>
#include <QApplication>
#include <QClipboard>
#include <QFontDatabase>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QProcessEnvironment>
#include <QScrollBar>
#include <QSettings>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTimer>
#include <algorithm>
#include <initializer_list>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <pty.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace {
constexpr int kPadding = 8;
struct Scheme {
    const char *name;
    QRgb background;
    QRgb foreground;
    QRgb base[16];
};
// Colours of the schemes with these names in Windows Terminal; Campbell is its default
const Scheme kSchemes[] = {
    {"Campbell", 0x0c0c0c, 0xcccccc,
     {0x0c0c0c, 0xc50f1f, 0x13a10e, 0xc19c00, 0x0037da, 0x881798, 0x3a96dd, 0xcccccc,
      0x767676, 0xe74856, 0x16c60c, 0xf9f1a5, 0x3b78ff, 0xb4009e, 0x61d6d6, 0xf2f2f2}},
    {"One Half Dark", 0x282c34, 0xdcdfe4,
     {0x282c34, 0xe06c75, 0x98c379, 0xe5c07b, 0x61afef, 0xc678dd, 0x56b6c2, 0xdcdfe4,
      0x5a6374, 0xe06c75, 0x98c379, 0xe5c07b, 0x61afef, 0xc678dd, 0x56b6c2, 0xdcdfe4}},
    {"One Half Light", 0xfafafa, 0x383a42,
     {0x383a42, 0xe45649, 0x50a14f, 0xc18301, 0x0184bc, 0xa626a4, 0x0997b3, 0xfafafa,
      0x4f525d, 0xdf6c75, 0x98c379, 0xe4c07a, 0x61afef, 0xc577dd, 0x56b5c1, 0xffffff}},
    {"Solarized Dark", 0x002b36, 0x839496,
     {0x002b36, 0xdc322f, 0x859900, 0xb58900, 0x268bd2, 0xd33682, 0x2aa198, 0xeee8d5,
      0x073642, 0xcb4b16, 0x586e75, 0x657b83, 0x839496, 0x6c71c4, 0x93a1a1, 0xfdf6e3}},
    {"Nord", 0x2e3440, 0xd8dee9,
     {0x3b4252, 0xbf616a, 0xa3be8c, 0xebcb8b, 0x81a1c1, 0xb48ead, 0x88c0d0, 0xe5e9f0,
      0x4c566a, 0xbf616a, 0xa3be8c, 0xebcb8b, 0x81a1c1, 0xb48ead, 0x8fbcbb, 0xeceff4}},
};

const Scheme *&activeScheme()
{
    static const Scheme *active = [] {
        const QString saved = QSettings("Arento", "ArentoOS").value("terminal/colorScheme").toString();
        for (const Scheme &s : kSchemes) {
            if (saved == QLatin1String(s.name))
                return &s;
        }
        return &kSchemes[0];
    }();
    return active;
}

QColor paletteColor(int n)
{
    if (n < 16)
        return QColor(activeScheme()->base[n]);
    if (n < 232) {
        n -= 16;
        auto level = [](int v) { return v ? 55 + v * 40 : 0; };
        return QColor(level(n / 36), level((n / 6) % 6), level(n % 6));
    }
    const int grey = 8 + (n - 232) * 10;
    return QColor(grey, grey, grey);
}

QColor resolve(quint32 c, const QColor &fallback)
{
    if (c & VtCell::kRgb)
        return QColor::fromRgb(QRgb(c & 0xFFFFFF));
    if (c & VtCell::kIndexed)
        return paletteColor(int(c & 0xFF));
    return fallback;
}

// Children that outlive their view are collected here so they never stay zombies
void reapLater(pid_t pid, int delayMs = 1500)
{
    if (waitpid(pid, nullptr, WNOHANG) != 0)
        return;
    // Never block: a child stuck in uninterruptible I/O ignores even SIGKILL for a while
    QTimer::singleShot(delayMs, qApp, [pid] {
        if (waitpid(pid, nullptr, WNOHANG) == 0) {
            kill(pid, SIGKILL);
            reapLater(pid, 500);
        }
    });
}
} // namespace

QStringList TerminalView::colorSchemes()
{
    QStringList names;
    for (const Scheme &s : kSchemes)
        names << QLatin1String(s.name);
    return names;
}

QString TerminalView::colorScheme() { return QLatin1String(activeScheme()->name); }

void TerminalView::setColorScheme(const QString &name)
{
    for (const Scheme &s : kSchemes) {
        if (name == QLatin1String(s.name)) {
            activeScheme() = &s;
            QSettings("Arento", "ArentoOS").setValue("terminal/colorScheme", name);
        }
    }
}

namespace {
struct Backdrop {
    QImage picture;
    int version = 0; // goes up with every change
};
Backdrop &backdrop()
{
    static Backdrop b = [] {
        const QString path = QSettings("Arento", "ArentoOS").value("terminal/background").toString();
        return Backdrop{path.isEmpty() ? QImage() : QImage(path), 0};
    }();
    return b;
}
} // namespace

void TerminalView::setBackgroundPicture(const QString &path)
{
    QSettings("Arento", "ArentoOS").setValue("terminal/background", path);
    backdrop().picture = path.isEmpty() ? QImage() : QImage(path);
    ++backdrop().version;
}

QString TerminalView::currentDirectory() const
{
    return m_pid > 0 ? QFileInfo(QString("/proc/%1/cwd").arg(m_pid)).symLinkTarget() : QString();
}

void TerminalView::type(const QByteArray &bytes)
{
    send(bytes);
    emit typed(bytes);
}

TerminalView::TerminalView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_InputMethodEnabled, true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    viewport()->setCursor(Qt::IBeamCursor);
    viewport()->setAutoFillBackground(false);

    // Cascadia Mono when installed, otherwise the system monospace
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    const QStringList families = QFontDatabase::families();
    for (const QString &name : {QStringLiteral("Cascadia Mono"), QStringLiteral("Cascadia Code"), QStringLiteral("DejaVu Sans Mono")}) {
        if (families.contains(name)) {
            f = QFont(name);
            break;
        }
    }
    f.setStyleHint(QFont::Monospace);
    f.setPointSize(11);
    setFont(f);
    updateMetrics();
}

TerminalView::~TerminalView()
{
    closePty(); // the kernel hangs up the terminal, which ends the shell and its jobs
    if (m_pid > 0) {
        kill(pid_t(m_pid), SIGHUP);
        reapLater(pid_t(m_pid));
        m_pid = -1;
    }
}

bool TerminalView::start(const QStringList &command, const QString &dir)
{
    if (m_pid > 0 || command.isEmpty())
        return false;
    const QString program = command.first().startsWith(QLatin1Char('/'))
                                ? command.first()
                                : QStandardPaths::findExecutable(command.first());
    if (program.isEmpty())
        return false;

    // Everything is prepared before forking: the child may only call async-signal-safe functions
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("TERM"), QStringLiteral("xterm-256color"));
    env.insert(QStringLiteral("COLORTERM"), QStringLiteral("truecolor"));
    env.remove(QStringLiteral("LINES"));
    env.remove(QStringLiteral("COLUMNS"));
    std::vector<QByteArray> argBytes, envBytes;
    argBytes.push_back(program.toLocal8Bit());
    for (int i = 1; i < command.size(); ++i)
        argBytes.push_back(command.at(i).toLocal8Bit());
    const QStringList envList = env.toStringList();
    for (const QString &e : envList)
        envBytes.push_back(e.toLocal8Bit());
    std::vector<char *> argv, envp;
    for (QByteArray &a : argBytes)
        argv.push_back(a.data());
    for (QByteArray &e : envBytes)
        envp.push_back(e.data());
    argv.push_back(nullptr);
    envp.push_back(nullptr);
    const QByteArray cwd = dir.toLocal8Bit();

    winsize ws{};
    ws.ws_col = ushort(m_screen.columns());
    ws.ws_row = ushort(m_screen.rows());
    int master = -1;
    const pid_t pid = forkpty(&master, nullptr, nullptr, &ws);
    if (pid < 0)
        return false;
    if (pid == 0) {
        if (!cwd.isEmpty() && chdir(cwd.constData()) != 0) {
            // Never run commands in another folder than the one that was asked for
            static const char msg[] = "De map kan niet worden geopend.\r\n";
            const ssize_t ignored = ::write(STDERR_FILENO, msg, sizeof msg - 1);
            (void)ignored;
            _exit(126);
        }
        // Ignored or blocked signals survive exec: a shell started that way ignores Ctrl+C
        for (int sig : {SIGHUP, SIGINT, SIGQUIT, SIGPIPE, SIGTERM, SIGCHLD, SIGTSTP, SIGTTIN, SIGTTOU})
            signal(sig, SIG_DFL);
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, nullptr);
        execve(argv[0], argv.data(), envp.data());
        _exit(127);
    }
    fcntl(master, F_SETFD, FD_CLOEXEC);
    fcntl(master, F_SETFL, fcntl(master, F_GETFL) | O_NONBLOCK);
    m_master = master;
    m_pid = pid;
    m_reader = new QSocketNotifier(master, QSocketNotifier::Read, this);
    connect(m_reader, &QSocketNotifier::activated, this, &TerminalView::readPty);
    m_writer = new QSocketNotifier(master, QSocketNotifier::Write, this);
    m_writer->setEnabled(false);
    connect(m_writer, &QSocketNotifier::activated, this, &TerminalView::flushWrites);
    // A background job can keep the PTY open after the shell ended, so watch the process itself
    if (!m_reaper) {
        m_reaper = new QTimer(this);
        m_reaper->setInterval(200);
        connect(m_reaper, &QTimer::timeout, this, &TerminalView::checkChild);
    }
    m_reaper->start();
    return true;
}

void TerminalView::readPty()
{
    if (m_master < 0)
        return;
    QByteArray data;
    char buf[8192];
    bool closed = false;
    while (data.size() < 256 * 1024) { // yield to the event loop during floods
        const ssize_t n = ::read(m_master, buf, sizeof buf);
        if (n > 0) {
            data.append(buf, int(n));
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        closed = n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK);
        break;
    }
    if (!data.isEmpty())
        processOutput(data);
    if (closed) {
        closePty();
        checkChild();
    }
}

void TerminalView::checkChild()
{
    if (m_pid <= 0)
        return;
    int status = 0;
    const pid_t r = waitpid(pid_t(m_pid), &status, WNOHANG);
    if (r == 0)
        return; // still running: m_reaper asks again
    if (m_reaper)
        m_reaper->stop();
    m_pid = -1;
    readPty(); // what the process wrote just before it ended
    closePty();
    const int code = r > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    if (code != 0)
        processOutput(QStringLiteral("\r\n[Proces be\u00ebindigd met afsluitcode %1]\r\n").arg(code).toUtf8());
    emit finished(code);
}

void TerminalView::closePty()
{
    for (QSocketNotifier **n : {&m_reader, &m_writer}) {
        if (*n) {
            (*n)->setEnabled(false);
            (*n)->deleteLater();
            *n = nullptr;
        }
    }
    if (m_master >= 0) {
        ::close(m_master);
        m_master = -1;
    }
    m_pending.clear();
}

void TerminalView::send(const QByteArray &bytes)
{
    if (m_master < 0 || bytes.isEmpty())
        return;
    m_pending += bytes;
    flushWrites();
}

void TerminalView::flushWrites()
{
    while (m_master >= 0 && !m_pending.isEmpty()) {
        const ssize_t n = ::write(m_master, m_pending.constData(), size_t(m_pending.size()));
        if (n > 0) {
            m_pending.remove(0, int(n));
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        break;
    }
    if (m_writer)
        m_writer->setEnabled(!m_pending.isEmpty());
}

void TerminalView::processOutput(const QByteArray &data)
{
    const bool atBottom = verticalScrollBar()->value() >= verticalScrollBar()->maximum();
    clearSelection();
    const qint64 dropped = m_screen.droppedLines();
    m_screen.feed(data);
    send(m_screen.takeReply());
    // Scrolled back with a full history: stay on the same line while old ones fall off
    const int anchor = verticalScrollBar()->value() - int(m_screen.droppedLines() - dropped);
    updateScrollBar(atBottom);
    if (!atBottom)
        verticalScrollBar()->setValue(qMax(0, anchor));
    if (m_screen.title() != m_title) {
        m_title = m_screen.title();
        emit titleChanged(m_title);
    }
    viewport()->update();
}

void TerminalView::paste(const QString &text)
{
    if (text.isEmpty())
        return;
    QString t = text;
    t.replace(QLatin1String("\r\n"), QLatin1String("\r"));
    t.replace(QLatin1Char('\n'), QLatin1Char('\r'));
    t.remove(QLatin1Char('\x1b')); // pasted text must not end bracketed paste or issue sequences
    QByteArray bytes = t.toUtf8();
    if (m_screen.bracketedPaste())
        bytes = "\x1b[200~" + bytes + "\x1b[201~";
    type(bytes);
    verticalScrollBar()->setValue(verticalScrollBar()->maximum());
}

QByteArray TerminalView::keySequence(int key, Qt::KeyboardModifiers mods, const QString &text, bool appCursor)
{
    const bool shift = mods & Qt::ShiftModifier;
    const bool ctrl = mods & Qt::ControlModifier;
    const bool alt = mods & Qt::AltModifier;
    const int modifier = 1 + (shift ? 1 : 0) + (alt ? 2 : 0) + (ctrl ? 4 : 0);

    auto cursorKey = [&](char final) {
        if (modifier > 1)
            return QByteArray("\x1b[1;") + QByteArray::number(modifier) + final;
        return QByteArray(appCursor ? "\x1bO" : "\x1b[") + final;
    };
    auto tildeKey = [&](int n) {
        QByteArray s = "\x1b[" + QByteArray::number(n);
        if (modifier > 1)
            s += ';' + QByteArray::number(modifier);
        return s + '~';
    };

    switch (key) {
    case Qt::Key_Up: return cursorKey('A');
    case Qt::Key_Down: return cursorKey('B');
    case Qt::Key_Right: return cursorKey('C');
    case Qt::Key_Left: return cursorKey('D');
    case Qt::Key_Home: return cursorKey('H');
    case Qt::Key_End: return cursorKey('F');
    case Qt::Key_Insert: return tildeKey(2);
    case Qt::Key_Delete: return tildeKey(3);
    case Qt::Key_PageUp: return tildeKey(5);
    case Qt::Key_PageDown: return tildeKey(6);
    case Qt::Key_F1: case Qt::Key_F2: case Qt::Key_F3: case Qt::Key_F4: {
        const char final = char('P' + (key - Qt::Key_F1));
        if (modifier > 1)
            return QByteArray("\x1b[1;") + QByteArray::number(modifier) + final;
        return QByteArray("\x1bO") + final;
    }
    case Qt::Key_F5: return tildeKey(15);
    case Qt::Key_F6: return tildeKey(17);
    case Qt::Key_F7: return tildeKey(18);
    case Qt::Key_F8: return tildeKey(19);
    case Qt::Key_F9: return tildeKey(20);
    case Qt::Key_F10: return tildeKey(21);
    case Qt::Key_F11: return tildeKey(23);
    case Qt::Key_F12: return tildeKey(24);
    case Qt::Key_Return:
    case Qt::Key_Enter: return alt ? QByteArray("\x1b\r") : QByteArray("\r");
    case Qt::Key_Backspace: return (ctrl || alt) ? QByteArray("\x1b\x7f") : QByteArray("\x7f"); // Ctrl: whole word
    case Qt::Key_Tab: return shift ? QByteArray("\x1b[Z") : QByteArray("\t");
    case Qt::Key_Backtab: return QByteArray("\x1b[Z");
    case Qt::Key_Escape: return QByteArray("\x1b");
    default: break;
    }

    if (ctrl && !(mods & Qt::GroupSwitchModifier)) {
        char c = 0;
        if (key >= Qt::Key_A && key <= Qt::Key_Z)
            c = char(key - Qt::Key_A + 1);
        else if (key == Qt::Key_Space || key == Qt::Key_At)
            return alt ? QByteArray("\x1b\0", 2) : QByteArray("\0", 1);
        else if (key == Qt::Key_BracketLeft)
            c = 0x1b;
        else if (key == Qt::Key_Backslash)
            c = 0x1c;
        else if (key == Qt::Key_BracketRight)
            c = 0x1d;
        else if (key == Qt::Key_Underscore || key == Qt::Key_Slash)
            c = 0x1f;
        if (c)
            return alt ? QByteArray("\x1b") + c : QByteArray(1, c);
    }
    if (text.isEmpty())
        return QByteArray();
    return alt ? "\x1b" + text.toUtf8() : text.toUtf8();
}

bool TerminalView::event(QEvent *e)
{
    // Ctrl/Alt combinations belong to the program in the terminal, not to shortcuts around it.
    // Ctrl+Shift+T/W (tabs), Ctrl+Shift+F (find), Ctrl+Shift+P (commands), Alt+Shift+plus/minus (split), Alt+F4 and the Windows key stay with the shell.
    if (e->type() == QEvent::ShortcutOverride) {
        auto *k = static_cast<QKeyEvent *>(e);
        const Qt::KeyboardModifiers m = k->modifiers();
        const bool tabShortcut = (m & Qt::ControlModifier) && (m & Qt::ShiftModifier)
                                 && (k->key() == Qt::Key_T || k->key() == Qt::Key_W || k->key() == Qt::Key_F || k->key() == Qt::Key_P);
        const bool splitShortcut = (m & Qt::AltModifier) && (m & Qt::ShiftModifier)
                                   && (k->key() == Qt::Key_Plus || k->key() == Qt::Key_Equal || k->key() == Qt::Key_Minus || k->key() == Qt::Key_Underscore);
        if (!tabShortcut && !splitShortcut && !(m & Qt::MetaModifier) && !((m & Qt::AltModifier) && k->key() == Qt::Key_F4)) {
            e->accept();
            return true;
        }
    }
    if (e->type() == QEvent::KeyPress) { // Tab must reach the program, not move the focus
        auto *k = static_cast<QKeyEvent *>(e);
        if (k->key() == Qt::Key_Tab || k->key() == Qt::Key_Backtab) {
            keyPressEvent(k);
            return true;
        }
    }
    return QAbstractScrollArea::event(e);
}

bool TerminalView::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::ContextMenu)
        return true; // right click copies or pastes, as in Windows Terminal
    return QAbstractScrollArea::viewportEvent(e);
}

void TerminalView::keyPressEvent(QKeyEvent *e)
{
    const Qt::KeyboardModifiers m = e->modifiers();
    const bool ctrl = m & Qt::ControlModifier;
    const bool shift = m & Qt::ShiftModifier;
    const int key = e->key();
    QScrollBar *bar = verticalScrollBar();

    // Full-screen programs (vim: block selection) get Ctrl+V themselves; Ctrl+Shift+V always pastes
    if (ctrl && key == Qt::Key_V && (shift || !m_screen.alternateScreen())) {
        paste(QApplication::clipboard()->text());
        return;
    }
    if (ctrl && key == Qt::Key_C && (shift || m_hasSelection)) {
        copySelection(); // without a selection Ctrl+C interrupts the program
        return;
    }
    if (shift && key == Qt::Key_Insert) {
        paste(QApplication::clipboard()->text());
        return;
    }
    if (shift && (key == Qt::Key_PageUp || key == Qt::Key_PageDown) && !m_screen.alternateScreen()) {
        bar->setValue(bar->value() + (key == Qt::Key_PageUp ? -m_screen.rows() : m_screen.rows()));
        return;
    }
    if (ctrl && (key == Qt::Key_Plus || key == Qt::Key_Equal)) {
        setPointSize(font().pointSize() + 1);
        return;
    }
    if (ctrl && !shift && key == Qt::Key_Minus) {
        setPointSize(font().pointSize() - 1);
        return;
    }
    if (ctrl && key == Qt::Key_0) {
        setPointSize(11);
        return;
    }
    const QByteArray bytes = keySequence(key, m, e->text(), m_screen.applicationCursorKeys());
    if (bytes.isEmpty()) {
        e->ignore();
        return;
    }
    clearSelection();
    bar->setValue(bar->maximum());
    type(bytes);
}

void TerminalView::inputMethodEvent(QInputMethodEvent *e)
{
    if (!e->commitString().isEmpty())
        type(e->commitString().toUtf8()); // dead keys and input methods
    e->accept();
}

QVariant TerminalView::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (query == Qt::ImCursorRectangle) {
        return QRect(int(kPadding + m_screen.cursorColumn() * m_cellW),
                     kPadding + m_screen.cursorRow() * m_cellH, int(m_cellW), m_cellH);
    }
    if (query == Qt::ImEnabled)
        return true;
    return QAbstractScrollArea::inputMethodQuery(query);
}

void TerminalView::updateMetrics()
{
    const QFontMetricsF fm(font());
    m_cellW = qMax(1.0, fm.horizontalAdvance(QLatin1Char('M')));
    m_cellH = qMax(1, int(fm.height() + 0.999));
    m_ascent = int(fm.ascent() + 0.5);
}

void TerminalView::setPointSize(int size)
{
    QFont f = font();
    f.setPointSize(qBound(6, size, 32));
    setFont(f);
    updateMetrics();
    updateGeometryForSize();
}

void TerminalView::updateGeometryForSize()
{
    const int cols = qMax(2, int((viewport()->width() - 2 * kPadding) / m_cellW));
    const int rows = qMax(1, (viewport()->height() - 2 * kPadding) / m_cellH);
    if (cols != m_screen.columns() || rows != m_screen.rows()) {
        clearSelection();
        m_screen.resize(cols, rows);
        if (m_master >= 0) {
            winsize ws{};
            ws.ws_col = ushort(cols);
            ws.ws_row = ushort(rows);
            ioctl(m_master, TIOCSWINSZ, &ws); // the kernel sends SIGWINCH
        }
    }
    updateScrollBar(true);
    viewport()->update();
}

void TerminalView::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    updateGeometryForSize();
}

void TerminalView::updateScrollBar(bool stickToBottom)
{
    QScrollBar *bar = verticalScrollBar();
    const int max = m_screen.alternateScreen() ? 0 : m_screen.scrollbackSize();
    bar->setRange(0, max);
    bar->setPageStep(m_screen.rows());
    if (stickToBottom)
        bar->setValue(max);
}

void TerminalView::scrollContentsBy(int, int)
{
    viewport()->update();
}

void TerminalView::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    const QColor kBackground(activeScheme()->background);
    const QColor kForeground(activeScheme()->foreground);
    p.fillRect(viewport()->rect(), kBackground);
    if (!backdrop().picture.isNull()) {
        if (m_backdropVersion != backdrop().version || m_backdrop.size() != viewport()->size()) {
            m_backdropVersion = backdrop().version;
            const QImage big = backdrop().picture.scaled(viewport()->size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            m_backdrop = QPixmap::fromImage(big.copy(QRect(QPoint((big.width() - viewport()->width()) / 2, (big.height() - viewport()->height()) / 2), viewport()->size())));
        }
        p.setOpacity(0.35); // the text stays readable
        p.drawPixmap(0, 0, m_backdrop);
        p.setOpacity(1.0);
    }
    const int first = m_screen.alternateScreen() ? m_screen.scrollbackSize() : verticalScrollBar()->value();
    QFont normal = font();
    for (int row = 0; row < m_screen.rows() && first + row < m_screen.lineCount(); ++row) {
        const int index = first + row;
        const VtLine &cells = m_screen.line(index);
        const int y = kPadding + row * m_cellH;
        for (int col = 0; col < cells.size(); ++col) {
            const VtCell &c = cells.at(col);
            if (c.attrs & VtCell::WideTail)
                continue;
            const bool wide = col + 1 < cells.size() && (cells.at(col + 1).attrs & VtCell::WideTail);
            const QRectF r(kPadding + col * m_cellW, y, m_cellW * (wide ? 2 : 1), m_cellH);
            QColor fg = resolve(c.fg, kForeground);
            QColor bg = resolve(c.bg, kBackground);
            // Like Windows Terminal, bold brightens the eight base colours
            if ((c.attrs & VtCell::Bold) && (c.fg & VtCell::kIndexed) && (c.fg & 0xFF) < 8)
                fg = paletteColor(int(c.fg & 0xFF) + 8);
            if (c.attrs & VtCell::Inverse)
                std::swap(fg, bg);
            if (c.attrs & VtCell::Dim)
                fg = fg.darker(160);
            if (isSelected(col, index)) {
                fg = kBackground;
                bg = Qt::white;
            }
            if (bg != kBackground)
                p.fillRect(r.adjusted(0, 0, 0.5, 0), bg);
            const bool decorated = c.attrs & (VtCell::Underline | VtCell::Strike);
            if (c.ch == U' ' && !decorated)
                continue;
            QFont f = normal;
            f.setBold(c.attrs & VtCell::Bold);
            f.setItalic(c.attrs & VtCell::Italic);
            f.setUnderline(c.attrs & VtCell::Underline);
            f.setStrikeOut(c.attrs & VtCell::Strike);
            p.setFont(f);
            p.setPen(fg);
            p.drawText(QPointF(r.left(), y + m_ascent), QString::fromUcs4(&c.ch, 1));
        }
    }

    // Cursor: a bar when focused (Windows Terminal default), an outline otherwise
    const int cursorLine = m_screen.scrollbackSize() + m_screen.cursorRow() - first;
    if (m_screen.cursorVisible() && isRunning() && cursorLine >= 0 && cursorLine < m_screen.rows()) {
        const QRectF r(kPadding + m_screen.cursorColumn() * m_cellW, kPadding + cursorLine * m_cellH, m_cellW, m_cellH);
        if (hasFocus()) {
            p.fillRect(QRectF(r.left(), r.top(), 2, r.height()), Qt::white);
        } else {
            p.setPen(QColor(0x88, 0x88, 0x88));
            p.drawRect(r.adjusted(0, 0, -1, -1));
        }
    }
}

QPoint TerminalView::cellAt(const QPoint &pos) const
{
    const int first = m_screen.alternateScreen() ? m_screen.scrollbackSize() : verticalScrollBar()->value();
    const int col = qBound(0, int((pos.x() - kPadding) / m_cellW), m_screen.columns() - 1);
    const int row = qBound(0, (pos.y() - kPadding) / m_cellH, m_screen.rows() - 1);
    return QPoint(col, qMin(first + row, m_screen.lineCount() - 1));
}

bool TerminalView::isSelected(int column, int line) const
{
    if (!m_hasSelection)
        return false;
    QPoint a = m_selAnchor, b = m_selEnd;
    if (b.y() < a.y() || (b.y() == a.y() && b.x() < a.x()))
        std::swap(a, b);
    if (line < a.y() || line > b.y())
        return false;
    if (line == a.y() && column < a.x())
        return false;
    return !(line == b.y() && column > b.x());
}

void TerminalView::clearSelection()
{
    if (m_hasSelection) {
        m_hasSelection = false;
        viewport()->update();
    }
}

QString TerminalView::selectedText() const
{
    if (!m_hasSelection)
        return QString();
    QString out;
    const int from = qMin(m_selAnchor.y(), m_selEnd.y());
    const int to = qMax(m_selAnchor.y(), m_selEnd.y());
    for (int line = from; line <= to && line < m_screen.lineCount(); ++line) {
        QString part;
        const VtLine &cells = m_screen.line(line);
        for (int col = 0; col < cells.size(); ++col) {
            const VtCell &c = cells.at(col);
            if (isSelected(col, line) && !(c.attrs & VtCell::WideTail))
                part += QString::fromUcs4(&c.ch, 1);
        }
        const bool wrapped = m_screen.lineWrapped(line);
        if (!wrapped) {
            while (part.endsWith(QLatin1Char(' ')))
                part.chop(1);
        }
        out += part;
        if (line < to && !wrapped)
            out += QLatin1Char('\n');
    }
    return out;
}

bool TerminalView::find(const QString &text, bool backward)
{
    const int lines = m_screen.lineCount();
    if (text.isEmpty() || lines <= 0)
        return false;
    // Column in the text of a line -> column on the screen (wide characters take two cells)
    const auto cellOf = [this](int line, int index) {
        int at = 0;
        const auto &cells = m_screen.line(line);
        for (int c = 0; c < int(cells.size()); ++c) {
            if (cells[c].attrs & VtCell::WideTail)
                continue;
            const int width = QChar::requiresSurrogates(cells[c].ch) ? 2 : 1;
            if (index < at + width)
                return c;
            at += width;
        }
        return qMax(0, int(cells.size()) - 1);
    };
    const int step = backward ? -1 : 1;
    const int startLine = m_hasSelection ? qBound(0, m_selAnchor.y(), lines - 1) : (backward ? lines - 1 : 0);
    for (int n = 0; n <= lines; ++n) {
        const int line = ((startLine + step * n) % lines + lines) % lines;
        const QString content = m_screen.lineText(line);
        int hit = backward ? int(content.size()) : -1;
        for (;;) { // the matches of this line, from the side where the search comes from
            if (backward)
                hit = hit <= 0 ? -1 : int(content.lastIndexOf(text, hit - 1, Qt::CaseInsensitive));
            else
                hit = int(content.indexOf(text, hit + 1, Qt::CaseInsensitive));
            if (hit < 0)
                break;
            const int column = cellOf(line, hit);
            if (n == 0 && m_hasSelection && (backward ? column >= m_selAnchor.x() : column <= m_selAnchor.x()))
                continue; // the match that is selected now, or one before it
            m_selAnchor = QPoint(column, line);
            m_selEnd = QPoint(cellOf(line, hit + int(text.size()) - 1), line);
            m_hasSelection = true;
            if (!m_screen.alternateScreen())
                verticalScrollBar()->setValue(line - m_screen.rows() / 2);
            viewport()->update();
            return true;
        }
    }
    return false;
}

void TerminalView::copySelection()
{
    const QString text = selectedText();
    if (!text.isEmpty())
        QApplication::clipboard()->setText(text);
    clearSelection();
}

void TerminalView::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::ControlModifier)) {
        // Ctrl + click opens a web address
        const QPoint cell = cellAt(e->position().toPoint());
        QString text;
        int position = -1;
        const VtLine &cells = m_screen.line(cell.y());
        for (int i = 0; i < cells.size(); ++i) {
            if (i == cell.x())
                position = int(text.size());
            if (!(cells.at(i).attrs & VtCell::WideTail))
                text += QString::fromUcs4(&cells.at(i).ch, 1);
        }
        const QString url = AppConnect::urlAt(text, position);
        if (!url.isEmpty()) {
            QDesktopServices::openUrl(QUrl(url));
            return;
        }
    }
    if (e->button() == Qt::LeftButton) {
        clearSelection();
        m_selAnchor = m_selEnd = cellAt(e->position().toPoint());
    } else if (e->button() == Qt::RightButton) {
        if (m_hasSelection)
            copySelection();
        else
            paste(QApplication::clipboard()->text());
    } else if (e->button() == Qt::MiddleButton) {
        paste(QApplication::clipboard()->text(QClipboard::Selection));
    }
}

void TerminalView::mouseMoveEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton))
        return;
    const QPoint cell = cellAt(e->position().toPoint());
    if (cell == m_selEnd && m_hasSelection)
        return;
    m_selEnd = cell;
    m_hasSelection = m_hasSelection || cell != m_selAnchor;
    viewport()->update();
}

void TerminalView::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    const QPoint cell = cellAt(e->position().toPoint());
    const VtLine &cells = m_screen.line(cell.y());
    auto isWord = [&cells](int i) { return i >= 0 && i < cells.size() && cells.at(i).ch != U' '; };
    if (!isWord(cell.x()))
        return;
    int from = cell.x(), to = cell.x();
    while (isWord(from - 1))
        --from;
    while (isWord(to + 1))
        ++to;
    m_selAnchor = QPoint(from, cell.y());
    m_selEnd = QPoint(to, cell.y());
    m_hasSelection = true;
    viewport()->update();
}

void TerminalView::wheelEvent(QWheelEvent *e)
{
    const int delta = e->angleDelta().y();
    if (e->modifiers() & Qt::ControlModifier) {
        setPointSize(font().pointSize() + (delta > 0 ? 1 : -1));
        return;
    }
    if (m_screen.alternateScreen()) { // full-screen programs scroll with the arrow keys
        const QByteArray key = keySequence(delta > 0 ? Qt::Key_Up : Qt::Key_Down, Qt::NoModifier, QString(),
                                           m_screen.applicationCursorKeys());
        if (delta != 0)
            send(key + key + key);
        return;
    }
    QAbstractScrollArea::wheelEvent(e);
}

void TerminalView::focusInEvent(QFocusEvent *e)
{
    QAbstractScrollArea::focusInEvent(e);
    viewport()->update();
}

void TerminalView::focusOutEvent(QFocusEvent *e)
{
    QAbstractScrollArea::focusOutEvent(e);
    viewport()->update();
}
