#include "taskmanager.h"
#include "uitranslate.h"
#include "icons.h"
#include "theme.h"
#include "winwindow.h"
#include "asyncproc.h"
#include "appprocess.h"
#include "autostart.h"
#include <QCoreApplication>
#include <QPointer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QListWidget>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTreeWidget>
#include <QHeaderView>
#include <QScrollBar>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QButtonGroup>
#include <QComboBox>
#include <QFrame>
#include <QMenu>
#include <QDialog>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QThread>
#include <sched.h>
#include <QAction>
#include <QStyledItemDelegate>
#include <QSignalBlocker>
#include <QShowEvent>
#include <QSettings>
#include <QLocale>
#include <QTimer>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QProcess>
#include <QInputDialog>
#include <QMessageBox>
#include <QThread>
#include <QStorageInfo>
#include <QDesktopServices>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>

class LiveGraphWidget : public QWidget
{
public:
    explicit LiveGraphWidget(bool mini = false, QWidget *parent = nullptr)
        : QWidget(parent)
        , m_mini(mini)
    {
        if (m_mini)
            setFixedSize(64, 44);
        else
            setMinimumHeight(200);
    }

    void setData(const QVector<double> &values, const QColor &stroke)
    {
        m_values = values;
        m_stroke = stroke;
        update();
    }

    // Sample time stamps (ms, same length as the values) and the current update interval: the
    // large graph then places samples by time and leaves a pause as a gap without a line
    void setTimes(const QVector<qint64> &times, int nominalMs)
    {
        m_times = times;
        m_nominalMs = nominalMs;
        update();
    }

    void setDark(bool dark)
    {
        m_dark = dark;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

        // Windows 11 graphs: accent border, faint accent grid, accent line over a light fill.
        if (!m_mini) {
            QColor gridCol = m_stroke;
            gridCol.setAlpha(m_dark ? 60 : 45);
            p.setPen(QPen(gridCol, 1));
            for (int i = 1; i < 10; ++i) {
                const qreal x = r.left() + r.width() * i / 10.0;
                p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            }
            for (int i = 1; i < 10; ++i) {
                const qreal y = r.top() + r.height() * i / 10.0;
                p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
            }
        }

        if (m_values.size() >= 2) {
            QPainterPath line;
            QPainterPath fill;
            const int maxPts = m_mini ? 30 : 60;
            const int n = int(m_values.size());
            const int startIdx = qMax(0, n - maxPts);
            const int count = n - startIdx;
            // Time axis: the span the samples cover, plus room for samples not taken yet
            const bool byTime = !m_mini && m_times.size() == m_values.size();
            qint64 spanMs = 0;
            if (byTime) {
                spanMs = m_times[n - 1] - m_times[startIdx];
                if (count < maxPts && m_nominalMs > 0)
                    spanMs += qint64(maxPts - count) * m_nominalMs;
            }
            const qint64 gapMs = qMax<qint64>(10000, 3 * qint64(m_nominalMs));
            qreal prevX = 0.0;
            for (int i = 0; i < count; ++i) {
                const int idx = startIdx + i;
                const qreal x = byTime && spanMs > 0
                    ? r.right() - qreal(m_times[n - 1] - m_times[idx]) / qreal(spanMs) * r.width()
                    : r.right() - (count - 1 - i) * (r.width() / qMax(1, maxPts - 1));
                const qreal val = qBound(0.0, m_values[idx], 100.0);
                const qreal y = r.bottom() - (val / 100.0) * r.height();
                // A pause in sampling (a long gap between two samples) is not bridged by a line
                const bool newSegment = i == 0 || (byTime && m_times[idx] - m_times[idx - 1] > gapMs);
                if (newSegment) {
                    if (i > 0) {
                        fill.lineTo(prevX, r.bottom());
                        fill.closeSubpath();
                    }
                    line.moveTo(x, y);
                    fill.moveTo(x, r.bottom());
                    fill.lineTo(x, y);
                } else {
                    line.lineTo(x, y);
                    fill.lineTo(x, y);
                }
                prevX = x;
            }
            fill.lineTo(prevX, r.bottom());
            fill.closeSubpath();

            QColor fillCol = m_stroke;
            fillCol.setAlpha(m_dark ? 70 : 50);
            p.setPen(Qt::NoPen);
            p.setBrush(fillCol);
            p.drawPath(fill);

            p.setPen(QPen(m_stroke, m_mini ? 1.0 : 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawPath(line);
        }

        p.setPen(QPen(m_stroke, 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r);
    }

private:
    bool m_mini = false;
    bool m_dark = false;
    QVector<double> m_values;
    QVector<qint64> m_times;
    int m_nominalMs = 0;
    QColor m_stroke = QColor("#0067c0");
};

// pid -> window title of every top-level X11 client (_NET_CLIENT_LIST + _NET_WM_PID).
// Implemented at the bottom of this file so the Xlib macros don't leak into Qt code.
static QHash<int, QString> readX11WindowPids();

namespace {
constexpr int kPidRole = Qt::UserRole;        // process id of a row
constexpr int kWinRole = Qt::UserRole + 1;    // WinWindow id of a built-in app row
constexpr int kKeyRole = Qt::UserRole + 2;    // stable key to restore selection/expansion
constexpr int kNameRole = Qt::UserRole + 3;   // nav item: full label
constexpr int kGlyphRole = Qt::UserRole + 4;  // nav item: icon key
constexpr int kStartRole = Qt::UserRole + 5;  // process start time: with the PID its identity

enum ProcCategory { CatApp = 0, CatBackground = 1, CatShell = 2 };

struct ProcInfo {
    int pid = 0;
    QString name;
    QString state;
    QString windowTitle;
    double memMb = 0.0;
    double cpuPct = 0.0;
    double diskMbps = 0.0;
    int ppid = 0;
    bool netReadable = false; // its sockets are visible to us (own process, or running as root)
    quint64 netBytes = 0;     // TCP bytes since the previous sample
    double netMbps = 0.0;
    quint64 cpuTicks = 0;
    int nice = 0;
    int threads = 0;
    quint64 startTime = 0; // clock ticks after boot: a reused PID gets another start time
    int category = CatBackground;
    bool isApp = false;
    QString appId;       // Arento app id for "arento --app=<id>" processes
    QString displayName; // name shown in the Apps group (window title / app name)
};

QString fmtNum(double v, int prec)
{
    return QLocale(QLocale::Dutch, QLocale::Netherlands).toString(v, 'f', prec);
}

// Fluent icon by key; a few Task Manager specific glyphs are drawn here.
QIcon tmIcon(const QString &key, int size, const QColor &ink)
{
    if (key != "hamburger" && key != "pulse" && key != "endtask" && key != "leaf")
        return WinIcons::fluentGlyph(key, size, ink);

    QPixmap pm(size * 2, size * 2);
    pm.setDevicePixelRatio(2.0);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = size;
    p.setPen(QPen(ink, qMax(1.2, s * 0.075), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    if (key == "hamburger") {
        for (const qreal y : {0.28, 0.50, 0.72})
            p.drawLine(QPointF(s * 0.16, s * y), QPointF(s * 0.84, s * y));
    } else if (key == "pulse") {
        QPainterPath path;
        path.moveTo(s * 0.08, s * 0.55);
        path.lineTo(s * 0.30, s * 0.55);
        path.lineTo(s * 0.40, s * 0.25);
        path.lineTo(s * 0.55, s * 0.80);
        path.lineTo(s * 0.66, s * 0.45);
        path.lineTo(s * 0.92, s * 0.45);
        p.drawPath(path);
    } else if (key == "endtask") {
        p.drawEllipse(QRectF(s * 0.14, s * 0.14, s * 0.72, s * 0.72));
        p.drawLine(QPointF(s * 0.28, s * 0.72), QPointF(s * 0.72, s * 0.28));
    } else { // leaf (Efficiëntiemodus)
        QPainterPath leaf;
        leaf.moveTo(s * 0.18, s * 0.82);
        leaf.cubicTo(s * 0.10, s * 0.35, s * 0.45, s * 0.15, s * 0.85, s * 0.15);
        leaf.cubicTo(s * 0.85, s * 0.55, s * 0.60, s * 0.88, s * 0.18, s * 0.82);
        p.drawPath(leaf);
        p.drawLine(QPointF(s * 0.18, s * 0.82), QPointF(s * 0.56, s * 0.44));
    }
    p.end();
    return QIcon(pm);
}

// Navigation rail item: selection fill comes from the style sheet, this adds the accent pill.
class TmNavDelegate : public QStyledItemDelegate
{
public:
    QString displayText(const QVariant &value, const QLocale &locale) const override
    {
        return UiTranslate::text(QStyledItemDelegate::displayText(value, locale));
    }
    using QStyledItemDelegate::QStyledItemDelegate;
    void setAccent(const QColor &c) { m_accent = c; }

    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QStyledItemDelegate::paint(p, opt, idx);
        if (opt.state.testFlag(QStyle::State_Selected)) {
            p->save();
            p->setRenderHint(QPainter::Antialiasing);
            p->setPen(Qt::NoPen);
            p->setBrush(m_accent);
            const qreal pillH = 16.0;
            const qreal y = opt.rect.top() + (opt.rect.height() - pillH) / 2.0;
            p->drawRoundedRect(QRectF(opt.rect.left() + 1.0, y, 3.0, pillH), 1.5, 1.5);
            p->restore();
        }
    }

private:
    QColor m_accent = QColor("#0067c0");
};

QTableWidget *makeTable(QWidget *parent, int rows, const QStringList &headers)
{
    auto *t = new QTableWidget(rows, int(headers.size()), parent);
    t->setHorizontalHeaderLabels(headers);
    t->verticalHeader()->setVisible(false);
    t->verticalHeader()->setDefaultSectionSize(32);
    t->setShowGrid(false);
    t->setFrameShape(QFrame::NoFrame);
    t->setWordWrap(false);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    t->horizontalHeader()->setHighlightSections(false);
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    return t;
}

void addBody(QVBoxLayout *vl, QWidget *w)
{
    auto *body = new QVBoxLayout;
    body->setContentsMargins(16, 0, 16, 12);
    body->addWidget(w);
    vl->addLayout(body, 1);
}

// Arento shell / desktop-session plumbing: shown under "Arento-processen"
// (the Windows-processen equivalent) instead of polluting the Apps group.
bool isShellProcess(const QString &name)
{
    const QString low = name.toLower();
    static const char *exact[] = {
        "openbox", "xorg", "x", "xwayland", "picom", "compton", "lightdm", "sddm", "gdm",
        "dbus-daemon", "dbus-broker", "dbus-launch", "pipewire", "pipewire-pulse",
        "wireplumber", "pulseaudio", "polkitd", "udisksd", "upowerd", "accounts-daemon",
        "networkmanager", "wpa_supplicant", "bluetoothd", "rtkit-daemon", "colord",
        "init", "agetty", "login", "cron", "rsyslogd", "avahi-daemon", "cupsd"
    };
    for (const char *e : exact)
        if (low == QLatin1String(e)) return true;
    static const char *prefixes[] = {
        "arento", "systemd", "xdg-", "at-spi", "ibus", "gvfs", "polkit", "gsd-",
        "dconf", "evolution-", "gnome-keyring", "kworker", "xfconf", "xfsettingsd"
    };
    for (const char *pfx : prefixes)
        if (low.startsWith(QLatin1String(pfx))) return true;
    return false;
}

// /proc/PID/comm (and status "Name:") is capped at 15 characters, which turns
// e.g. "xdg-desktop-portal-gtk" into "xdg-desktop-por". Recover the full name
// from the executable or argv[0] when the short name looks truncated.
QString resolveProcName(int pid, const QString &comm)
{
    if (comm.size() < 15)
        return comm;
    const QString exe = QFileInfo(QFile::symLinkTarget(QString("/proc/%1/exe").arg(pid))).fileName();
    if (!exe.isEmpty() && exe.startsWith(comm))
        return exe;
    QFile cf(QString("/proc/%1/cmdline").arg(pid));
    if (cf.open(QIODevice::ReadOnly)) {
        const QByteArray raw = cf.read(4096);
        const QString arg0 = QString::fromLocal8Bit(raw.left(raw.indexOf('\0') < 0 ? raw.size() : raw.indexOf('\0')));
        const QString base = QFileInfo(arg0.section(' ', 0, 0)).fileName();
        if (!base.isEmpty() && base.startsWith(comm))
            return base;
    }
    return comm;
}

// utime+stime, nice value and thread count from /proc/PID/stat.
void readProcStat(int pid, quint64 &ticks, int &nice, int &threads, quint64 &startTime)
{
    ticks = 0;
    nice = 0;
    threads = 0;
    startTime = 0;
    QFile f(QString("/proc/%1/stat").arg(pid));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    const QString txt = QString::fromUtf8(f.readAll());
    const int rp = int(txt.lastIndexOf(')'));
    if (rp < 0) return;
    const auto fields = txt.mid(rp + 2).simplified().split(' ');
    // fields[11] = utime, [12] = stime, [16] = nice, [17] = num_threads, [19] = starttime (0-based after comm)
    if (fields.size() > 13)
        ticks = fields[11].toULongLong() + fields[12].toULongLong();
    if (fields.size() > 17) {
        nice = fields[16].toInt();
        threads = fields[17].toInt();
    }
    if (fields.size() > 19)
        startTime = fields[19].toULongLong();
}

// Start time of a process (0 when it is gone): with the PID it identifies the process, so a PID
// reused by a new process is never taken for the one the user selected.
quint64 readProcStartTime(int pid)
{
    quint64 ticks = 0;
    quint64 start = 0;
    int nice = 0;
    int threads = 0;
    readProcStat(pid, ticks, nice, threads, start);
    return start;
}

// "pid:start" -> priority before Efficiëntiemodus. Taakbeheer runs in its own process, so this is
// kept in the session's runtime folder: a reopened Taakbeheer still restores the original value,
// and the file is gone after logging out (PIDs and start times mean nothing after a reboot).
QSettings ecoOriginalNice()
{
    return QSettings(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
                         + QStringLiteral("/arento-efficiency.ini"),
                     QSettings::IniFormat);
}

// Lowest nice value the process may get back without privileges (its RLIMIT_NICE): lowering the
// priority is always allowed, raising it again only down to this value.
int lowestNiceAllowed(int pid)
{
    if (::geteuid() == 0)
        return -20;
    QFile f(QString("/proc/%1/limits").arg(pid));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return 20; // unknown: assume there is no way back
    const QString key = QStringLiteral("Max nice priority");
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
        if (!line.startsWith(key))
            continue;
        const QString soft = line.mid(key.size()).simplified().section(' ', 0, 0);
        if (soft == QLatin1String("unlimited"))
            return -20;
        bool ok = false;
        const int lim = soft.toInt(&ok);
        return ok ? qBound(-20, 20 - lim, 20) : 20;
    }
    return 20;
}

// A row is only a target for process actions while the user can see it: all parent groups open
bool rowShown(const QTreeWidgetItem *it)
{
    if (!it)
        return false;
    for (const QTreeWidgetItem *p = it->parent(); p; p = p->parent()) {
        if (!p->isExpanded())
            return false;
    }
    return true;
}

// Bytes read + written to storage (only readable for our own processes).
quint64 readProcIo(int pid)
{
    QFile f(QString("/proc/%1/io").arg(pid));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return 0;
    quint64 sum = 0;
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray &line : lines) {
        if (line.startsWith("read_bytes:") || line.startsWith("write_bytes:"))
            sum += line.mid(line.indexOf(':') + 1).trimmed().toULongLong();
    }
    return sum;
}

// App id of a separate Arento app process ("arento --app=terminal --standalone"), or empty.
QString arentoAppArg(int pid, const QString &name)
{
    if (!name.toLower().startsWith(QLatin1String("arento")))
        return QString();
    QFile cf(QString("/proc/%1/cmdline").arg(pid));
    if (!cf.open(QIODevice::ReadOnly))
        return QString();
    const QList<QByteArray> args = cf.read(8192).split('\0');
    for (const QByteArray &a : args) {
        if (a == "--")
            break;
        if (a.startsWith("--app="))
            return QString::fromLocal8Bit(a.mid(6));
    }
    return QString();
}

QList<ProcInfo> readProcesses(const QHash<int, quint64> &prevTicks, quint64 totalCpuDelta, QHash<int, quint64> &outTicks,
                              const QHash<int, QString> &guiPids, const QHash<int, quint64> &prevIo,
                              QHash<int, quint64> &outIo, double secs)
{
    const int selfPid = int(QCoreApplication::applicationPid());
    QList<ProcInfo> list;
    QDir procDir("/proc");
    for (const QString &entry : procDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false;
        const int pid = entry.toInt(&ok);
        if (!ok) continue;

        QFile f(QString("/proc/%1/status").arg(pid));
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        ProcInfo info;
        info.pid = pid;
        const QString content = QString::fromUtf8(f.readAll());
        for (const QString &line : content.split('\n')) {
            if (line.startsWith("Name:")) info.name = line.mid(5).trimmed();
            else if (line.startsWith("State:")) info.state = line.mid(6).trimmed();
            else if (line.startsWith("PPid:")) info.ppid = line.mid(5).trimmed().toInt();
            else if (line.startsWith("VmRSS:")) {
                const auto parts = line.mid(6).simplified().split(' ');
                if (!parts.isEmpty()) info.memMb = parts[0].toDouble() / 1024.0;
            }
        }
        if (info.name.isEmpty() || info.memMb <= 0.1)
            continue;
        info.name = resolveProcName(pid, info.name);
        info.netReadable = ::access(QString("/proc/%1/fd").arg(pid).toLatin1().constData(), R_OK) == 0;

        readProcStat(pid, info.cpuTicks, info.nice, info.threads, info.startTime);
        outTicks.insert(pid, info.cpuTicks);
        if (totalCpuDelta > 0 && prevTicks.contains(pid) && info.cpuTicks >= prevTicks.value(pid)) {
            const quint64 dt = info.cpuTicks - prevTicks.value(pid);
            // /proc/stat totalCpuDelta already sums all logical CPUs.
            info.cpuPct = qBound(0.0, 100.0 * double(dt) / double(totalCpuDelta), 100.0);
        }
        const quint64 io = readProcIo(pid);
        outIo.insert(pid, io);
        if (secs > 0.0 && prevIo.contains(pid) && io >= prevIo.value(pid))
            info.diskMbps = double(io - prevIo.value(pid)) / (1024.0 * 1024.0) / secs;
        // Apps: separate Arento app processes and any non-shell process that owns a top-level window
        info.appId = arentoAppArg(pid, info.name);
        if (!info.appId.isEmpty() || (guiPids.contains(pid) && pid != selfPid && !isShellProcess(info.name))) {
            info.category = CatApp;
            info.windowTitle = guiPids.value(pid);
            if (!info.appId.isEmpty())
                info.displayName = info.windowTitle.isEmpty() ? info.name + " (" + info.appId + ")" : info.windowTitle;
        } else if (pid == selfPid || isShellProcess(info.name)) {
            info.category = CatShell;
        }
        info.isApp = info.category == CatApp;
        list << info;
    }
    std::sort(list.begin(), list.end(), [](const ProcInfo &a, const ProcInfo &b) {
        if (a.isApp != b.isApp) return a.isApp > b.isApp;
        if (qAbs(a.cpuPct - b.cpuPct) > 0.5) return a.cpuPct > b.cpuPct;
        return a.memMb > b.memMb;
    });
    return list;
}

bool isSuspended(const ProcInfo &p)
{
    return p.state.startsWith('T') || p.state.startsWith('t');
}

// Status column of the Processen page, as Windows words it.
QString processStatus(const ProcInfo &p)
{
    if (isSuspended(p)) return QStringLiteral("Onderbroken");
    if (p.nice >= 19) return QString::fromUtf8("Efficiëntiemodus");
    return QString();
}

QString readCpuModel()
{
    QFile f("/proc/cpuinfo");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
            if (line.startsWith("model name")) {
                const int idx = int(line.indexOf(':'));
                if (idx >= 0) return line.mid(idx + 1).trimmed();
            }
        }
    }
    return QString("%1-core Processor").arg(QThread::idealThreadCount());
}

// Average current clock of all logical processors in MHz (0 if unknown).
double readCpuMhz()
{
    QFile f("/proc/cpuinfo");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return 0.0;
    double sum = 0.0;
    int n = 0;
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
        if (line.startsWith("cpu MHz")) {
            const int idx = int(line.indexOf(':'));
            if (idx >= 0) {
                sum += line.mid(idx + 1).trimmed().toDouble();
                ++n;
            }
        }
    }
    return n > 0 ? sum / n : 0.0;
}

void readCpuDetails(int &cores, double &baseGhz, QString &virt, bool &vm)
{
    cores = 0;
    baseGhz = 0.0;
    QString flags;
    QFile f("/proc/cpuinfo");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
            const int idx = int(line.indexOf(':'));
            if (idx < 0) continue;
            if (cores == 0 && line.startsWith("cpu cores"))
                cores = line.mid(idx + 1).trimmed().toInt();
            else if (flags.isEmpty() && line.startsWith("flags"))
                flags = line.mid(idx + 1);
        }
    }
    if (cores <= 0)
        cores = QThread::idealThreadCount();
    const QStringList fl = flags.split(' ', Qt::SkipEmptyParts);
    vm = fl.contains("hypervisor");
    virt = (fl.contains("vmx") || fl.contains("svm")) ? QStringLiteral("Ingeschakeld") : QStringLiteral("Uitgeschakeld");
    for (const char *path : {"/sys/devices/system/cpu/cpu0/cpufreq/base_frequency",
                             "/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq"}) {
        QFile ff(QString::fromLatin1(path));
        if (ff.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const double khz = QString::fromUtf8(ff.readAll()).trimmed().toDouble();
            if (khz > 0) {
                baseGhz = khz / 1e6;
                break;
            }
        }
    }
    if (baseGhz <= 0.0)
        baseGhz = readCpuMhz() / 1000.0;
}

void detectNetAdapter(QString &iface, bool &wireless)
{
    iface.clear();
    wireless = false;
    QDir net("/sys/class/net");
    QString firstAny;
    for (const QString &name : net.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (name == "lo") continue;
        if (firstAny.isEmpty()) firstAny = name;
        QFile st(net.filePath(name + "/operstate"));
        if (st.open(QIODevice::ReadOnly | QIODevice::Text) && QString::fromUtf8(st.readAll()).trimmed() == "up") {
            iface = name;
            break;
        }
    }
    if (iface.isEmpty())
        iface = firstAny;
    if (!iface.isEmpty())
        wireless = QFileInfo::exists(net.filePath(iface + "/wireless"));
}

// Whether the adapter has a link right now (read on every refresh: cables come and go).
bool netAdapterConnected(const QString &iface)
{
    if (iface.isEmpty())
        return false;
    QFile st("/sys/class/net/" + iface + "/operstate");
    if (!st.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    const QString state = QString::fromUtf8(st.readAll()).trimmed();
    if (state == QLatin1String("up"))
        return true;
    if (state != QLatin1String("unknown"))
        return false;
    QFile carrier("/sys/class/net/" + iface + "/carrier");
    return carrier.open(QIODevice::ReadOnly | QIODevice::Text)
           && QString::fromUtf8(carrier.readAll()).trimmed() == QLatin1String("1");
}

// Whole disk ("sda", "nvme0n1") holding the root file system (C:), or empty when unknown.
QString rootDiskName()
{
    const QString dev = QFileInfo(QString::fromLocal8Bit(QStorageInfo::root().device())).canonicalFilePath();
    if (!dev.startsWith(QLatin1String("/dev/")))
        return QString();
    QString name = dev.mid(5);
    for (int depth = 0; depth < 4 && !name.isEmpty(); ++depth) {
        const QString sys = "/sys/class/block/" + name;
        if (!QFileInfo::exists(sys))
            return QString();
        // Encrypted or LVM volume: follow it to the device underneath
        const QStringList slaves = QDir(sys + "/slaves").entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        // A volume spanning several disks (LVM over two disks, RAID): one disk would miss the
        // others' activity, so measure the volume itself (it has its own /proc/diskstats line)
        if (slaves.size() > 1)
            return name;
        if (!slaves.isEmpty()) {
            name = slaves.first();
            continue;
        }
        // Partition: its parent directory in sysfs is the whole disk
        if (QFileInfo::exists(sys + "/partition"))
            return QFileInfo(QFileInfo(sys).canonicalFilePath()).dir().dirName();
        return name;
    }
    return QString();
}

// "SSD" or "HDD" from the kernel's rotational flag, or empty when unknown.
QString diskTypeOf(const QString &disk)
{
    if (disk.isEmpty())
        return QString();
    QFile f("/sys/block/" + disk + "/queue/rotational");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString();
    const QString v = QString::fromUtf8(f.readAll()).trimmed();
    if (v == QLatin1String("0"))
        return QStringLiteral("SSD");
    if (v == QLatin1String("1"))
        return QStringLiteral("HDD");
    return QString();
}

// Sectors read + written and milliseconds spent doing I/O for one whole disk.
bool readDiskStat(const QString &disk, quint64 &sectors, quint64 &ioMs)
{
    sectors = 0;
    ioMs = 0;
    if (disk.isEmpty())
        return false;
    QFile f("/proc/diskstats");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts)) {
        const auto p = line.simplified().split(' ');
        if (p.size() >= 13 && p[2] == disk) {
            sectors = p[5].toULongLong() + p[9].toULongLong();
            ioMs = p[12].toULongLong();
            return true;
        }
    }
    return false;
}

// Busy percentage of the first GPU that reports it, or -1 when none does.
int gpuBusyPercent()
{
    QDir drm("/sys/class/drm");
    for (const QString &card : drm.entryList({"card*"}, QDir::Dirs)) {
        if (card.contains('-')) continue;
        QFile bf(drm.filePath(card + "/device/gpu_busy_percent"));
        if (bf.open(QIODevice::ReadOnly)) {
            bool ok = false;
            const int pct = QString::fromUtf8(bf.readAll()).trimmed().toInt(&ok);
            if (ok) return qBound(0, pct, 100);
        }
    }
    return -1;
}

QString readUptimeStr()
{
    QFile f("/proc/uptime");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return "0:00:00:00";
    const double secs = QString::fromUtf8(f.readAll()).split(' ').value(0).toDouble();
    const int s = int(secs);
    // Windows shows d:hh:mm:ss
    return QString("%1:%2:%3:%4")
        .arg(s / 86400)
        .arg((s % 86400) / 3600, 2, 10, QChar('0'))
        .arg((s % 3600) / 60, 2, 10, QChar('0'))
        .arg(s % 60, 2, 10, QChar('0'));
}

quint64 readDiskSectors()
{
    QFile f("/proc/diskstats");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return 0;
    quint64 sum = 0;
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts)) {
        const auto p = line.simplified().split(' ');
        if (p.size() >= 10) {
            const QString dev = p[2];
            if (dev.startsWith("sd") || dev.startsWith("vd") || dev.startsWith("nvme")) {
                // Only whole disks (skip partitions like sda1)
                if ((dev.startsWith("sd") || dev.startsWith("vd")) && dev.size() == 3)
                    sum += p[5].toULongLong() + p[9].toULongLong();
                else if (dev.startsWith("nvme") && !dev.contains('p'))
                    sum += p[5].toULongLong() + p[9].toULongLong();
            }
        }
    }
    return sum;
}

// Received / sent bytes over all interfaces except loopback.
void readNetBytes(quint64 &rx, quint64 &tx)
{
    rx = 0;
    tx = 0;
    QFile f("/proc/net/dev");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts)) {
        const int col = int(line.indexOf(':'));
        if (col < 0) continue;
        const QString iface = line.left(col).trimmed();
        if (iface == "lo") continue;
        const auto p = line.mid(col + 1).simplified().split(' ');
        if (p.size() >= 9) {
            rx += p[0].toULongLong();
            tx += p[8].toULongLong();
        }
    }
}

// TCP counters of all visible sockets. Waits for `ss` (iproute2): only call it on the scan thread.
bool readTcpSockets(AppUsage::SocketTable &out)
{
    QProcess ss;
    ss.start("ss", {"-H", "-O", "-t", "-i", "-n", "-p"});
    if (!ss.waitForFinished(2000)) {
        ss.kill();
        ss.waitForFinished(500);
        return false;
    }
    if (ss.exitStatus() != QProcess::NormalExit || ss.exitCode() != 0)
        return false;
    out = AppUsage::parseSsSockets(QString::fromLocal8Bit(ss.readAllStandardOutput()));
    return true;
}

QString historyFilePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/arento/app-history.json";
}

QString currentBootId()
{
    QFile f("/proc/sys/kernel/random/boot_id");
    return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).trimmed() : QString();
}
} // namespace

struct TaskManager::Sample {
    int cpuPct = 0;
    int ramPct = 0;
    int gpuPct = -1;
    double usedGb = 0, totGb = 0, cachedGb = 0, commitGb = 0, commitLimitGb = 0;
    bool perDisk = false;
    double diskKbPerSec = 0.0, diskPct = 0.0;
    double rxKbps = 0.0, txKbps = 0.0, netPct = 0.0;
    QList<ProcInfo> procs;
    QHash<int, quint64> ticks;
    QHash<int, quint64> io;
    AppUsage::SocketTable sockets;
    bool socketsValid = false;
    bool netRates = false; // two measurements in a row: the network column has real values
};

TaskManager::~TaskManager()
{
    if (m_scanThread)
        m_scanThread->wait();
    saveHistory();
}

TaskManager::TaskManager(QWidget *parent)
    : QWidget(parent)
    , m_search(new QLineEdit(this))
    , m_nav(new QListWidget(this))
    , m_pages(new QStackedWidget(this))
    , m_timer(new QTimer(this))
    , m_cpuModel(readCpuModel())
{
    setWindowTitle("Taakbeheer");
    setAttribute(Qt::WA_StyledBackground, true);
    resize(1020, 650);
    readCpuDetails(m_cpuCores, m_cpuBaseGhz, m_cpuVirt, m_isVm);
    detectNetAdapter(m_netIface, m_netWireless);
    m_diskDev = rootDiskName();
    m_diskType = diskTypeOf(m_diskDev);
    m_monoClock.start();

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(buildTitleStrip());

    // Collapsible navigation rail + content surface with rounded top-left corner
    auto *mainRow = new QHBoxLayout;
    mainRow->setContentsMargins(0, 0, 0, 0);
    mainRow->setSpacing(0);
    mainRow->addWidget(buildNavRail());

    m_pages->setObjectName("tmContent");
    m_pages->addWidget(buildProcessesPage());   // 0
    m_pages->addWidget(buildPerformancePage()); // 1
    m_pages->addWidget(buildHistoryPage());     // 2
    m_pages->addWidget(buildStartupPage());     // 3
    m_pages->addWidget(buildUsersPage());       // 4
    m_pages->addWidget(buildDetailsPage());     // 5
    m_pages->addWidget(buildServicesPage());    // 6
    m_pages->addWidget(buildSettingsPage());    // 7
    mainRow->addWidget(m_pages, 1);
    outer->addLayout(mainRow, 1);

    connect(m_nav, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) return;
        {
            const QSignalBlocker block(m_navFooter);
            m_navFooter->setCurrentRow(-1);
            m_navFooter->clearSelection();
        }
        selectPage(row);
    });
    connect(m_navFooter, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) return;
        {
            const QSignalBlocker block(m_nav);
            m_nav->setCurrentRow(-1);
            m_nav->clearSelection();
        }
        selectPage(7);
    });
    connect(m_search, &QLineEdit::textChanged, this, &TaskManager::showProcesses);

    auto *refreshKey = new QAction(this);
    refreshKey->setShortcut(QKeySequence(Qt::Key_F5));
    refreshKey->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    addAction(refreshKey);
    // The title strip may move into the WinWindow title bar, outside this widget: F5 from the search box too
    m_titleStrip->addAction(refreshKey);
    connect(refreshKey, &QAction::triggered, this, [this] {
        refresh();
        if (m_pages->currentIndex() == 6)
            refreshServices();
    });

    setDarkTheme(false);

    const QSettings cfg("Arento", "ArentoOS");
    connect(m_timer, &QTimer::timeout, this, [this] {
        if (!m_scanThread) // a tick during a slow scan is skipped, not queued
            refresh();
    });
    applyUpdateSpeed(cfg.value("taskmgr/updateSpeed", 1).toInt());
    m_nav->setCurrentRow(qBound(0, cfg.value("taskmgr/startPage", 0).toInt(), 6));
    refresh();
}

QWidget *TaskManager::buildTitleStrip()
{
    // Windows 11 Task Manager: app icon + name at the left, search box centred in the title bar.
    m_titleStrip = new QWidget(this);
    m_titleStrip->setObjectName("tmTitleStrip");
    m_titleStrip->setAttribute(Qt::WA_StyledBackground, true);
    m_titleStrip->setFixedHeight(48);
    auto *hl = new QHBoxLayout(m_titleStrip);
    hl->setContentsMargins(6, 0, 12, 0);
    hl->setSpacing(10);

    m_titleIcon = new QLabel(m_titleStrip);
    m_titleIcon->setPixmap(WinIcons::taskManager(16).pixmap(16, 16));
    m_titleText = new QLabel("Taakbeheer", m_titleStrip);
    m_titleText->setObjectName("tmTitleText");
    // Only shown once the strip lives in the window's title bar; a frame shows the title otherwise.
    m_titleIcon->hide();
    m_titleText->hide();

    m_search->setParent(m_titleStrip);
    m_search->setObjectName("tmSearch");
    m_search->setPlaceholderText("Zoeken naar een naam, uitgever of PID");
    m_search->setClearButtonEnabled(true);
    m_search->setFixedSize(420, 32);
    m_searchAction = m_search->addAction(QIcon(), QLineEdit::LeadingPosition);

    hl->addWidget(m_titleIcon);
    hl->addWidget(m_titleText);
    hl->addStretch(1);
    hl->addWidget(m_search);
    hl->addStretch(1);
    return m_titleStrip;
}

void TaskManager::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_inTitleBar)
        return;
    // Like Settings: put the search box into the WinWindow title bar that hosts us.
    for (QWidget *w = parentWidget(); w; w = w->parentWidget()) {
        auto *win = qobject_cast<WinWindow *>(w);
        if (!win)
            continue;
        // Not as one tab of several: the strip would stay in the title bar for the other tabs
        if (win->contentWidget() == this && win->tabCount() <= 1) {
            if (auto *vl = qobject_cast<QVBoxLayout *>(layout()))
                vl->removeWidget(m_titleStrip);
            win->setTitleBarContent(m_titleStrip);
            m_inTitleBar = true;
            m_titleIcon->show();
            m_titleText->show();
            setDarkTheme(m_dark); // the strip is now outside our style sheet's scope
        }
        break;
    }
}

bool TaskManager::event(QEvent *event)
{
    // "Samenvoegen als tabblad" moves Taakbeheer into another window (or gives its own window tabs)
    // and may delete the old WinWindow with its title bar: take the title strip (search box) back first
    if (event->type() == QEvent::ParentAboutToChange || event->type() == QEvent::ParentChange)
        reclaimTitleStrip();
    return QWidget::event(event);
}

void TaskManager::reclaimTitleStrip()
{
    if (!m_inTitleBar || !m_titleStrip)
        return;
    m_inTitleBar = false;
    if (QWidget *oldHost = m_titleStrip->parentWidget()) {
        if (QLayout *hostLayout = oldHost->layout())
            hostLayout->removeWidget(m_titleStrip);
        // setTitleBarContent() hid the title and icon and enlarged the bar: restore the title bar left behind
        if (oldHost->objectName() == QLatin1String("titleBar")) {
            if (auto *frame = qobject_cast<WinWindow *>(oldHost->parentWidget()))
                frame->clearTitleBarContent();
        }
    }
    m_titleStrip->setParent(this);
    m_titleIcon->hide();
    m_titleText->hide();
    if (auto *vl = qobject_cast<QVBoxLayout *>(layout()))
        vl->insertWidget(0, m_titleStrip);
    m_titleStrip->show();
    setDarkTheme(m_dark); // back inside our style sheet's scope
}

QWidget *TaskManager::buildNavRail()
{
    m_rail = new QWidget(this);
    m_rail->setObjectName("tmRail");
    m_rail->setFixedWidth(220);
    auto *vl = new QVBoxLayout(m_rail);
    vl->setContentsMargins(4, 2, 4, 8);
    vl->setSpacing(2);

    m_hamburger = new QToolButton(m_rail);
    m_hamburger->setObjectName("tmHamburger");
    m_hamburger->setProperty("tmGlyph", "hamburger");
    m_hamburger->setIconSize(QSize(16, 16));
    m_hamburger->setFixedSize(40, 36);
    m_hamburger->setAutoRaise(true);
    m_hamburger->setFocusPolicy(Qt::StrongFocus);
    connect(m_hamburger, &QToolButton::clicked, this, [this] { setNavCollapsed(!m_navCollapsed); });
    vl->addWidget(m_hamburger, 0, Qt::AlignLeft);

    m_navFooter = new QListWidget(m_rail);
    m_nav->setParent(m_rail);
    for (QListWidget *list : {m_nav, m_navFooter}) {
        list->setIconSize(QSize(16, 16));
        list->setFrameShape(QFrame::NoFrame);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setTextElideMode(Qt::ElideNone);
        list->setItemDelegate(new TmNavDelegate(list));
    }
    m_nav->setObjectName("tmNav");
    m_navFooter->setObjectName("tmNavFooter");
    m_navFooter->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_navFooter->setFixedHeight(42);

    struct NavDef { const char *name; const char *glyph; };
    static const NavDef pages[] = {
        {"Processen",        "apps"},
        {"Prestaties",       "pulse"},
        {"App-geschiedenis", "clock"},
        {"Opstart-apps",     "performance"},
        {"Gebruikers",       "user"},
        {"Details",          "multitask"},
        {"Services",         "properties"},
    };
    auto addItem = [](QListWidget *list, const char *name, const char *glyph) {
        auto *it = new QListWidgetItem(QString::fromUtf8(name), list);
        it->setData(kNameRole, it->text());
        it->setData(kGlyphRole, QString::fromLatin1(glyph));
        it->setSizeHint(QSize(40, 36));
    };
    for (const auto &d : pages)
        addItem(m_nav, d.name, d.glyph);
    addItem(m_navFooter, "Instellingen", "settings");

    vl->addWidget(m_nav, 1);
    vl->addWidget(m_navFooter);
    applyNavTexts();
    return m_rail;
}

void TaskManager::applyNavTexts()
{
    for (QListWidget *list : {m_nav, m_navFooter}) {
        if (!list) continue;
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *it = list->item(i);
            const QString name = it->data(kNameRole).toString();
            it->setText(m_navCollapsed ? QString() : name);
            it->setToolTip(m_navCollapsed ? name : QString());
            // Screen readers keep the name when the collapsed rail hides the text
            it->setData(Qt::AccessibleTextRole, name);
        }
    }
    if (m_hamburger) {
        const QString action = m_navCollapsed ? QStringLiteral("Navigatie uitvouwen") : QStringLiteral("Navigatie samenvouwen");
        m_hamburger->setToolTip(action);
        m_hamburger->setAccessibleName(action);
    }
}

void TaskManager::setNavCollapsed(bool collapsed)
{
    m_navCollapsed = collapsed;
    m_rail->setFixedWidth(collapsed ? 48 : 220);
    applyNavTexts();
}

void TaskManager::selectPage(int index)
{
    if (index < 0 || index >= m_pages->count())
        return;
    m_pages->setCurrentIndex(index);
    if (index == 6 && !m_servicesLoaded)
        refreshServices();
}

QToolButton *TaskManager::makeCommand(QWidget *parent, const QString &glyph, const QString &text)
{
    auto *b = new QToolButton(parent);
    b->setObjectName("cmdBtn");
    b->setText(text);
    b->setProperty("tmGlyph", glyph);
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setIconSize(QSize(16, 16));
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::StrongFocus); // reachable with Tab, activated with Space
    return b;
}

QWidget *TaskManager::buildPageHeader(QWidget *page, const QString &title, const QList<QWidget *> &commands)
{
    auto *bar = new QWidget(page);
    auto *hl = new QHBoxLayout(bar);
    hl->setContentsMargins(24, 14, 16, 8);
    hl->setSpacing(4);
    auto *t = new QLabel(title, bar);
    t->setObjectName("tmPageTitle");
    hl->addWidget(t);
    hl->addStretch(1);
    for (QWidget *c : commands) {
        c->setParent(bar);
        hl->addWidget(c);
    }
    return bar;
}

void TaskManager::retintIcons()
{
    const QColor ink = m_dark ? QColor("#ffffff") : QColor("#1a1a1a");
    for (QToolButton *b : findChildren<QToolButton *>()) {
        const QString g = b->property("tmGlyph").toString();
        if (!g.isEmpty())
            b->setIcon(tmIcon(g, 16, ink));
    }
    for (QListWidget *list : {m_nav, m_navFooter}) {
        if (!list) continue;
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *it = list->item(i);
            it->setIcon(tmIcon(it->data(kGlyphRole).toString(), 16, ink));
        }
        static_cast<TmNavDelegate *>(list->itemDelegate())->setAccent(m_accent);
        list->viewport()->update();
    }
    if (m_searchAction)
        m_searchAction->setIcon(tmIcon("search", 16, ArentoTheme::tokens(m_dark).textSecondary));
}

QStringList TaskManager::navLabels() const
{
    QStringList out;
    for (const QListWidget *list : {static_cast<const QListWidget *>(m_nav), static_cast<const QListWidget *>(m_navFooter)}) {
        if (!list) continue;
        for (int i = 0; i < list->count(); ++i)
            out << list->item(i)->data(kNameRole).toString();
    }
    return out;
}

QStringList TaskManager::commandLabels() const
{
    QStringList out;
    for (const QToolButton *b : m_procCommands)
        out << b->text();
    return out;
}

QStringList TaskManager::processGroupLabels() const
{
    QStringList out;
    if (!m_procTree)
        return out;
    for (int i = 0; i < m_procTree->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *it = m_procTree->topLevelItem(i);
        if (it->data(0, kKeyRole).toString().startsWith("g:"))
            out << it->text(0);
    }
    return out;
}

QColor TaskManager::heatColor(double percent, bool dark)
{
    // Windows shades CPU/Geheugen/Schijf/Netwerk cells from a pale yellow (idle)
    // to a deep orange (busy). sqrt() makes light loads already visibly warmer.
    const double t = std::sqrt(qBound(0.0, percent, 100.0) / 100.0);
    const QColor lo = dark ? QColor(0x3a, 0x34, 0x22) : QColor(0xff, 0xf4, 0xc4);
    const QColor hi = dark ? QColor(0x8a, 0x4b, 0x0e) : QColor(0xf7, 0x9c, 0x3c);
    auto mix = [t](int a, int b) { return int(std::lround(a + (b - a) * t)); };
    return QColor(mix(lo.red(), hi.red()), mix(lo.green(), hi.green()), mix(lo.blue(), hi.blue()));
}

QString TaskManager::columnHeader(const QString &name, double percent)
{
    return QString("%1%\n%2").arg(qRound(qBound(0.0, percent, 100.0))).arg(name);
}

void TaskManager::setDarkTheme(bool dark)
{
    m_dark = dark;
    const ArentoTheme::Tokens t = ArentoTheme::tokens(dark);
    m_accent = t.accent;
    const QColor rowSel(t.accent.red(), t.accent.green(), t.accent.blue(), dark ? 70 : 45);
    const QString rowSelCss = QString("rgba(%1,%2,%3,%4)").arg(rowSel.red()).arg(rowSel.green()).arg(rowSel.blue()).arg(rowSel.alpha());

    const QString bg = dark ? "#202020" : "#f3f3f3";
    const QString fg = dark ? "#ffffff" : "#1a1a1a";
    const QString fgSec = t.textSecondary.name();
    const QString sel = dark ? "rgba(255,255,255,15)" : "rgba(0,0,0,15)";
    const QString hov = dark ? "rgba(255,255,255,10)" : "rgba(0,0,0,9)";
    const QString line = dark ? "#333333" : "#e5e5e5";

    QString qss = QStringLiteral(
        "TaskManager { background: @BG@; }"
        "QWidget { color: @FG@; }"
        "QWidget#tmTitleStrip { background: @BG@; }"
        "QWidget#tmRail { background: transparent; }"
        "QStackedWidget#tmContent { background: @CONTENT@; border-top: 1px solid @BORDER@; border-left: 1px solid @BORDER@; border-top-left-radius: 8px; }"
        "QLabel#tmPageTitle { font-size: 20px; font-weight: 600; }"
        "QToolButton#cmdBtn, QToolButton#tmHamburger { background: transparent; border: none; border-radius: 4px; padding: 6px 10px; font-size: 12px; }"
        "QToolButton#tmHamburger { padding: 6px; }"
        // Buttons with a drop-down: keep the chevron beside the text, not below it
        "QToolButton#cmdBtn[popupMode=\"2\"] { padding-right: 24px; }"
        "QToolButton#cmdBtn::menu-indicator { subcontrol-origin: padding; subcontrol-position: center right; right: 6px; }"
        "QToolButton#cmdBtn:hover, QToolButton#tmHamburger:hover { background: @HOV@; }"
        "QToolButton#cmdBtn:pressed, QToolButton#tmHamburger:pressed { background: @SEL@; }"
        "QToolButton#cmdBtn:disabled { color: @FGSEC@; }"
        "QListWidget#tmNav, QListWidget#tmNavFooter { background: transparent; border: none; outline: none; font-size: 13px; }"
        "QListWidget#tmNav::item, QListWidget#tmNavFooter::item { padding-left: 10px; border-radius: 4px; margin: 1px 0px; color: @FG@; }"
        "QListWidget#tmNav::item:selected, QListWidget#tmNavFooter::item:selected { background: @SEL@; color: @FG@; }"
        "QListWidget#tmNav::item:hover:!selected, QListWidget#tmNavFooter::item:hover:!selected { background: @HOV@; }"
        "QTreeWidget#tmProcessTree, QTableWidget { background: transparent; border: none; outline: none; font-size: 12px; }"
        "QTreeWidget#tmProcessTree::item { padding: 5px 2px; border: none; }"
        "QTreeWidget#tmProcessTree::item:selected, QTableWidget::item:selected { background: @ROWSEL@; color: @FG@; }"
        "QTreeWidget#tmProcessTree::item:hover:!selected, QTableWidget::item:hover:!selected { background: @HOV@; }"
        "QTableWidget::item { padding: 0px 6px; }"
        "QHeaderView { background: transparent; }"
        "QHeaderView::section { background: transparent; color: @FGSEC@; border: none; border-right: 1px solid @LINE@; border-bottom: 1px solid @LINE@; padding: 4px 8px; font-size: 12px; }"
        "QPushButton#miniCard { background: transparent; border: none; border-radius: 6px; text-align: left; }"
        "QPushButton#miniCard:hover { background: @HOV@; }"
        "QPushButton#miniCard:checked { background: @SEL@; }"
        "QLabel#miniTitle { font-size: 13px; font-weight: 600; }"
        "QLabel#miniValue, QLabel#tmAxis, QLabel#tmStatKey, QLabel#tmPerfFoot, QLabel#tmCardDesc { color: @FGSEC@; font-size: 12px; }"
        "QLabel#tmPerfTitle { font-size: 26px; font-weight: 600; }"
        "QLabel#tmPerfSub { font-size: 14px; }"
        "QLabel#tmStatVal { font-size: 16px; }"
        "QFrame#tmCard { background: @CARD@; border: 1px solid @LINE@; border-radius: 6px; }"
        "QLabel#tmCardTitle { font-size: 13px; }");
    qss.replace("@BG@", bg);
    qss.replace("@FG@", fg);
    qss.replace("@FGSEC@", fgSec);
    qss.replace("@CONTENT@", dark ? "#272727" : "#f9f9f9");
    qss.replace("@BORDER@", dark ? "#1d1d1d" : "#e5e5e5");
    qss.replace("@SEL@", sel);
    qss.replace("@HOV@", hov);
    qss.replace("@LINE@", line);
    qss.replace("@ROWSEL@", rowSelCss);
    qss.replace("@CARD@", dark ? "#2b2b2b" : "#ffffff");
    setStyleSheet(qss);

    // The title strip may live in the WinWindow title bar, outside our style sheet.
    if (m_titleStrip) {
        QString sq = QStringLiteral(
            "QWidget#tmTitleStrip { background: @STRIP@; }"
            "QLabel#tmTitleText { color: @FG@; font-size: 12px; background: transparent; }"
            "QLineEdit#tmSearch { background: @SBG@; color: @FG@; border: 1px solid @SBORDER@; border-bottom: 1px solid @SBOTTOM@;"
            " border-radius: 4px; padding: 0px 8px; font-size: 13px; selection-background-color: @ACCENT@; }"
            "QLineEdit#tmSearch:focus { background: @SFOCUS@; border-bottom: 2px solid @ACCENT@; }");
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        // Here the style sheet decides the hint's colour, and no longer the palette below
        sq += "QLineEdit#tmSearch { placeholder-text-color: " + fgSec + "; }";
#endif
        sq.replace("@STRIP@", m_inTitleBar ? QStringLiteral("transparent") : bg);
        sq.replace("@FG@", fg);
        sq.replace("@SBG@", dark ? "rgba(255,255,255,15)" : "rgba(255,255,255,179)");
        sq.replace("@SBORDER@", dark ? "rgba(255,255,255,20)" : "rgba(0,0,0,15)");
        sq.replace("@SBOTTOM@", dark ? "rgba(255,255,255,140)" : "rgba(0,0,0,110)");
        sq.replace("@SFOCUS@", dark ? "#1f1f1f" : "#ffffff");
        sq.replace("@ACCENT@", t.accent.name());
        m_titleStrip->setStyleSheet(sq);
        QPalette pal = m_search->palette();
        pal.setColor(QPalette::PlaceholderText, t.textSecondary);
        m_search->setPalette(pal);
    }

    for (auto *g : {m_graph, m_cpuSpark, m_ramSpark, m_diskSpark, m_netSpark, m_gpuSpark}) {
        if (g) g->setDark(dark);
    }
    retintIcons();
}

QWidget *TaskManager::buildProcessesPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    auto *btnRun = makeCommand(page, "new", "Nieuwe taak uitvoeren");
    m_endBtn = makeCommand(page, "endtask", QString::fromUtf8("Taak beëindigen"));
    m_ecoBtn = makeCommand(page, "leaf", QString::fromUtf8("Efficiëntiemodus"));
    auto *btnView = makeCommand(page, "view", "Weergave");
    btnView->setPopupMode(QToolButton::InstantPopup);
    auto *viewMenu = new QMenu(btnView);
    m_groupAction = viewMenu->addAction("Groeperen op type");
    m_groupAction->setCheckable(true);
    m_groupAction->setChecked(true);
    QAction *expandAll = viewMenu->addAction("Alles uitvouwen");
    QAction *collapseAll = viewMenu->addAction("Alles samenvouwen");
    viewMenu->addSeparator();
    QAction *refreshNow = viewMenu->addAction("Nu vernieuwen");
    btnView->setMenu(viewMenu);
    m_procCommands = {btnRun, m_endBtn, m_ecoBtn, btnView};
    vl->addWidget(buildPageHeader(page, "Processen", {btnRun, m_endBtn, m_ecoBtn, btnView}));

    m_procTree = new QTreeWidget(page);
    m_procTree->setObjectName("tmProcessTree");
    m_procTree->setColumnCount(6);
    m_procTree->setHeaderLabels({"Naam", "Status", columnHeader("CPU", 0), columnHeader("Geheugen", 0),
                                 columnHeader("Schijf", 0), columnHeader("Netwerk", 0)});
    m_procTree->setRootIsDecorated(true);
    m_procTree->setUniformRowHeights(true);
    m_procTree->setIndentation(18);
    m_procTree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_procTree->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_procTree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_procTree->setAllColumnsShowFocus(true);
    m_procTree->setFrameShape(QFrame::NoFrame);
    QHeaderView *hdr = m_procTree->header();
    hdr->setStretchLastSection(false);
    hdr->setHighlightSections(false);
    hdr->setMinimumHeight(48);
    hdr->setDefaultAlignment(Qt::AlignLeft | Qt::AlignBottom);
    hdr->setSectionResizeMode(0, QHeaderView::Stretch);
    hdr->resizeSection(1, 130);
    for (int c = 2; c < 6; ++c) {
        hdr->resizeSection(c, 96);
        m_procTree->headerItem()->setTextAlignment(c, Qt::AlignRight | Qt::AlignBottom);
    }
    addBody(vl, m_procTree);

    connect(btnRun, &QToolButton::clicked, this, &TaskManager::runNewTask);
    connect(m_endBtn, &QToolButton::clicked, this, &TaskManager::endSelectedProcess);
    connect(m_ecoBtn, &QToolButton::clicked, this, [this] {
        if (const QTreeWidgetItem *it = selectedProcessItem())
            toggleEfficiencyMode(it->data(0, kPidRole).toInt(), it->data(0, kStartRole).toULongLong());
    });
    connect(m_groupAction, &QAction::toggled, this, &TaskManager::refresh);
    connect(expandAll, &QAction::triggered, this, [this] { setAllExpanded(true); });
    connect(collapseAll, &QAction::triggered, this, [this] { setAllExpanded(false); });
    connect(refreshNow, &QAction::triggered, this, &TaskManager::refresh);
    connect(m_procTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *cur) {
        // Group headers are not selectable: never remember them as the selection to restore
        const QString curKey = cur ? cur->data(0, kKeyRole).toString() : QString();
        m_selectedKey = curKey.startsWith("g:") ? QString() : curKey;
        updateCommandState();
    });
    connect(m_procTree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *it) {
        trackExpansion(it, true);
        updateCommandState();
    });
    connect(m_procTree, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem *it) {
        trackExpansion(it, false);
        updateCommandState(); // a selected row inside a closed group is no target any more
    });
    updateCommandState();
    return page;
}

void TaskManager::trackExpansion(QTreeWidgetItem *item, bool expanded)
{
    if (!item) return;
    const QString key = item->data(0, kKeyRole).toString();
    if (key.isEmpty()) return;
    if (key.startsWith("g:")) {
        if (expanded) m_collapsedGroups.remove(key);
        else m_collapsedGroups.insert(key);
    } else {
        if (expanded) m_expandedRows.insert(key);
        else m_expandedRows.remove(key);
    }
}

void TaskManager::setAllExpanded(bool expanded)
{
    if (!m_procTree) return;
    for (int i = 0; i < m_procTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *top = m_procTree->topLevelItem(i);
        for (int c = 0; c < top->childCount(); ++c) {
            if (top->child(c)->childCount() > 0)
                top->child(c)->setExpanded(expanded);
        }
        if (top->childCount() > 0)
            top->setExpanded(expanded);
    }
    updateCommandState();
}

const QTreeWidgetItem *TaskManager::selectedProcessItem() const
{
    const QTreeWidgetItem *it = m_procTree ? m_procTree->currentItem() : nullptr;
    // Qt keeps the current row when its group collapses: a hidden row is no target
    return rowShown(it) ? it : nullptr;
}

void TaskManager::updateCommandState()
{
    if (!m_endBtn || !m_ecoBtn) return;
    const QTreeWidgetItem *it = selectedProcessItem();
    const bool isWindow = it && it->data(0, kWinRole).isValid();
    const int pid = it ? it->data(0, kPidRole).toInt() : 0;
    m_endBtn->setEnabled(isWindow || pid > 0);
    m_ecoBtn->setEnabled(pid > 0);
}

QWidget *TaskManager::buildPerformancePage()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto *btnRun = makeCommand(page, "new", "Nieuwe taak uitvoeren");
    connect(btnRun, &QToolButton::clicked, this, &TaskManager::runNewTask);
    outer->addWidget(buildPageHeader(page, "Prestaties", {btnRun}));

    auto *body = new QWidget(page);
    auto *hl = new QHBoxLayout(body);
    hl->setContentsMargins(12, 4, 24, 16);
    hl->setSpacing(18);

    // Left: resource list with mini graphs (CPU, Geheugen, Schijf 0, Ethernet/Wi-Fi, GPU)
    auto *leftCol = new QWidget(body);
    leftCol->setFixedWidth(230);
    auto *ll = new QVBoxLayout(leftCol);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->setSpacing(2);
    m_perfButtons = new QButtonGroup(this);
    m_perfButtons->setExclusive(true);

    auto makeMini = [&](const QString &head, QLabel *&valLbl, LiveGraphWidget *&spark, int mode) {
        auto *b = new QPushButton(leftCol);
        b->setObjectName("miniCard");
        b->setCheckable(true);
        b->setFixedHeight(64);
        b->setFocusPolicy(Qt::NoFocus);
        auto *row = new QHBoxLayout(b);
        row->setContentsMargins(8, 8, 8, 8);
        row->setSpacing(10);

        spark = new LiveGraphWidget(true, b);
        spark->setAttribute(Qt::WA_TransparentForMouseEvents);

        auto *txtCol = new QVBoxLayout;
        txtCol->setSpacing(2);
        auto *h = new QLabel(head, b);
        h->setObjectName("miniTitle");
        h->setAttribute(Qt::WA_TransparentForMouseEvents);
        valLbl = new QLabel(b);
        valLbl->setObjectName("miniValue");
        valLbl->setAttribute(Qt::WA_TransparentForMouseEvents);
        txtCol->addStretch(1);
        txtCol->addWidget(h);
        txtCol->addWidget(valLbl);
        txtCol->addStretch(1);

        row->addWidget(spark);
        row->addLayout(txtCol, 1);
        m_perfButtons->addButton(b, mode);
        connect(b, &QPushButton::clicked, this, [this, mode] { setPerfMode(mode); });
        return b;
    };
    ll->addWidget(makeMini("CPU", m_cpuMini, m_cpuSpark, 0));
    ll->addWidget(makeMini("Geheugen", m_ramMini, m_ramSpark, 1));
    ll->addWidget(makeMini(m_diskDev.isEmpty() ? QStringLiteral("Schijven") : QStringLiteral("Schijf 0 (C:)"),
                           m_diskMini, m_diskSpark, 2));
    ll->addWidget(makeMini(m_netWireless ? "Wi-Fi" : "Ethernet", m_netMini, m_netSpark, 3));
    if (gpuBusyPercent() >= 0)
        ll->addWidget(makeMini("GPU 0", m_gpuMini, m_gpuSpark, 4));
    ll->addStretch();
    if (QAbstractButton *first = m_perfButtons->button(0))
        first->setChecked(true);

    // Right: one large graph with axis captions and a stats grid underneath
    auto *rightCol = new QWidget(body);
    auto *rl = new QVBoxLayout(rightCol);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->setSpacing(6);

    auto *gh = new QHBoxLayout;
    m_perfTitle = new QLabel("CPU", rightCol);
    m_perfTitle->setObjectName("tmPerfTitle");
    m_perfSub = new QLabel(m_cpuModel, rightCol);
    m_perfSub->setObjectName("tmPerfSub");
    gh->addWidget(m_perfTitle);
    gh->addStretch();
    gh->addWidget(m_perfSub, 0, Qt::AlignBottom);
    rl->addLayout(gh);

    auto axisRow = [rightCol](QLabel *left, const QString &right) {
        auto *row = new QHBoxLayout;
        left->setObjectName("tmAxis");
        auto *r = new QLabel(right, rightCol);
        r->setObjectName("tmAxis");
        row->addWidget(left);
        row->addStretch();
        row->addWidget(r);
        return row;
    };
    m_graphTopLeft = new QLabel("% gebruik", rightCol);
    rl->addLayout(axisRow(m_graphTopLeft, "100%"));
    m_graph = new LiveGraphWidget(false, rightCol);
    rl->addWidget(m_graph, 1);
    m_graphSpan = new QLabel(rightCol);
    rl->addLayout(axisRow(m_graphSpan, "0"));

    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 10, 0, 0);
    grid->setHorizontalSpacing(32);
    grid->setVerticalSpacing(2);
    for (int i = 0; i < 12; ++i) {
        auto *k = new QLabel(rightCol);
        k->setObjectName("tmStatKey");
        auto *v = new QLabel(rightCol);
        v->setObjectName("tmStatVal");
        const int col = i % 4;
        const int r = (i / 4) * 2;
        grid->addWidget(k, r, col);
        grid->addWidget(v, r + 1, col);
        m_statKeys << k;
        m_statVals << v;
    }
    grid->setColumnStretch(4, 1);
    rl->addLayout(grid);

    m_perfFoot = new QLabel(rightCol);
    m_perfFoot->setObjectName("tmPerfFoot");
    m_perfFoot->setWordWrap(true);
    rl->addWidget(m_perfFoot);

    hl->addWidget(leftCol);
    hl->addWidget(rightCol, 1);
    outer->addWidget(body, 1);
    return page;
}

void TaskManager::setPerfMode(int mode)
{
    m_perfMode = mode;
    if (m_perfButtons) {
        if (QAbstractButton *b = m_perfButtons->button(mode))
            b->setChecked(true);
    }
    refresh();
}

void TaskManager::setStats(const QList<QPair<QString, QString>> &stats)
{
    for (int i = 0; i < m_statKeys.size(); ++i) {
        const bool used = i < stats.size();
        m_statKeys[i]->setText(used ? stats[i].first : QString());
        m_statVals[i]->setText(used ? stats[i].second : QString());
        m_statKeys[i]->setVisible(used);
        m_statVals[i]->setVisible(used);
    }
}

QWidget *TaskManager::buildHistoryPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    auto *btnRun = makeCommand(page, "new", "Nieuwe taak uitvoeren");
    auto *btnClear = makeCommand(page, "delete", "Gebruiksgeschiedenis verwijderen");
    vl->addWidget(buildPageHeader(page, "App-geschiedenis", {btnRun, btnClear}));
    m_historyNote = new QLabel(page);
    m_historyNote->setObjectName("tmCardDesc");
    m_historyNote->setWordWrap(true);
    m_historyNote->setContentsMargins(16, 0, 16, 8);
    vl->addWidget(m_historyNote);
    m_historyTable = makeTable(page, 0, {"Naam", "CPU-tijd", "Netwerk (TCP)"});
    m_historyTable->setObjectName("tmHistoryTable");
    m_historyTable->setAccessibleName("App-geschiedenis");
    addBody(vl, m_historyTable);

    QByteArray saved;
    QFile f(historyFilePath());
    if (f.open(QIODevice::ReadOnly))
        saved = f.readAll();
    m_history = AppUsage::History::fromJson(saved, currentBootId(), QDateTime::currentDateTime());
    m_historySaved.start();
    showHistory();

    connect(btnRun, &QToolButton::clicked, this, &TaskManager::runNewTask);
    connect(btnClear, &QToolButton::clicked, this, [this] {
        m_history.clear(QDateTime::currentDateTime());
        saveHistory();
        showHistory();
    });
    return page;
}

// Adds the last sample to the totals per app. Helper processes (browser tabs, a command in the
// terminal) count for the app that started them.
void TaskManager::updateHistory()
{
    QHash<int, const ProcInfo *> byPid;
    QSet<QString> alive;
    const auto keyOf = [](const ProcInfo &p) { return QString("%1:%2").arg(p.pid).arg(p.startTime); };
    for (const ProcInfo &p : std::as_const(m_sample->procs)) {
        byPid.insert(p.pid, &p);
        alive.insert(keyOf(p));
    }
    const auto appOf = [&byPid](const ProcInfo &p) -> QString {
        const ProcInfo *cur = &p;
        for (int depth = 0; cur && depth < 32; ++depth) {
            if (!cur->appId.isEmpty()) {
                const QString title = AppProcess::windowInfo(cur->appId).title;
                return title.isEmpty() ? cur->appId : title;
            }
            if (cur->isApp)
                return cur->name;
            if (cur->category == CatShell) // the shell itself; not what it or the session started
                return cur == &p && cur->name == QLatin1String("arento") ? QStringLiteral("Arento OS Shell") : QString();
            cur = byPid.value(cur->ppid, nullptr);
        }
        return QString();
    };
    QList<AppUsage::ProcessUsage> usage;
    for (const ProcInfo &p : std::as_const(m_sample->procs)) {
        if (p.startTime == 0)
            continue; // ended during the scan
        const QString app = appOf(p);
        if (!app.isEmpty())
            usage.append({keyOf(p), app, p.cpuTicks, p.netBytes});
    }
    m_history.add(usage, alive);
    if (m_historySaved.elapsed() > 30000)
        saveHistory();
    showHistory();
}

void TaskManager::showHistory()
{
    if (!m_historyTable)
        return;
    const QList<AppUsage::AppTotal> totals = m_history.totals();
    const long ticksPerSecond = ::sysconf(_SC_CLK_TCK);
    m_historyTable->setRowCount(int(totals.size()));
    for (int i = 0; i < totals.size(); ++i) {
        const AppUsage::AppTotal &t = totals.at(i);
        m_historyTable->setItem(i, 0, new QTableWidgetItem(t.app));
        m_historyTable->setItem(i, 1, new QTableWidgetItem(AppUsage::formatCpuTime(t.cpuTicks, ticksPerSecond)));
        m_historyTable->setItem(i, 2, new QTableWidgetItem(fmtNum(double(t.netBytes) / 1e6, 1) + " MB"));
    }
    const QLocale nl(QLocale::Dutch, QLocale::Netherlands);
    m_historyNote->setText(QString("Gebruik sinds %1. CPU-tijd telt van apps die draaien terwijl Taakbeheer open is; "
                                   "netwerkverkeer telt alleen zolang Taakbeheer open is.")
                               .arg(nl.toString(m_history.since(), "d MMMM yyyy HH:mm")));
}

void TaskManager::saveHistory()
{
    m_historySaved.restart();
    const QString path = historyFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner); // which apps are used is private
    f.write(m_history.toJson(currentBootId()));
    f.commit();
}

QString TaskManager::startupImpactLabel(bool disabled)
{
    return disabled ? QStringLiteral("Geen") : QStringLiteral("Niet gemeten");
}

QWidget *TaskManager::buildStartupPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    auto *btnRun = makeCommand(page, "new", "Nieuwe taak uitvoeren");
    auto *btnOn = makeCommand(page, "check", "Inschakelen");
    auto *btnOff = makeCommand(page, "endtask", "Uitschakelen");
    vl->addWidget(buildPageHeader(page, "Opstart-apps", {btnRun, btnOn, btnOff}));
    connect(btnRun, &QToolButton::clicked, this, &TaskManager::runNewTask);
    auto setEnabledState = [this](bool enable) {
        if (!m_startupTable || m_startupTable->currentRow() < 0) return;
        const QTableWidgetItem *st = m_startupTable->item(m_startupTable->currentRow(), 1);
        const bool disabled = st && st->text() == "Uitgeschakeld";
        if (disabled == enable)
            toggleStartupItem();
    };
    connect(btnOn, &QToolButton::clicked, this, [setEnabledState] { setEnabledState(true); });
    connect(btnOff, &QToolButton::clicked, this, [setEnabledState] { setEnabledState(false); });

    m_startupTable = makeTable(page, 0, {"Naam", "Status", "Opstartimpact"});
    addBody(vl, m_startupTable);
    refreshStartup();
    return page;
}

void TaskManager::refreshStartup()
{
    if (!m_startupTable) return;
    const QList<Autostart::Entry> items = Autostart::entries();
    m_startupTable->setRowCount(int(items.size()));
    for (int i = 0; i < items.size(); ++i) {
        auto *it0 = new QTableWidgetItem(items.at(i).name);
        it0->setData(Qt::UserRole, items.at(i).id);
        m_startupTable->setItem(i, 0, it0);
        m_startupTable->setItem(i, 1, new QTableWidgetItem(items.at(i).enabled ? "Ingeschakeld" : "Uitgeschakeld"));
        m_startupTable->setItem(i, 2, new QTableWidgetItem(startupImpactLabel(!items.at(i).enabled)));
    }
}

void TaskManager::toggleStartupItem()
{
    if (!m_startupTable || m_startupTable->currentRow() < 0) return;
    const int row = m_startupTable->currentRow();
    const bool disabled = m_startupTable->item(row, 1)->text() == "Uitgeschakeld";
    Autostart::setEnabled(m_startupTable->item(row, 0)->data(Qt::UserRole).toString(), disabled);
    refreshStartup();
}

QWidget *TaskManager::buildUsersPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    auto *btnRun = makeCommand(page, "new", "Nieuwe taak uitvoeren");
    connect(btnRun, &QToolButton::clicked, this, &TaskManager::runNewTask);
    vl->addWidget(buildPageHeader(page, "Gebruikers", {btnRun}));
    auto *t = makeTable(page, 1, {"Gebruiker", "Status", "Sessie"});
    t->setItem(0, 0, new QTableWidgetItem(tmIcon("user", 16, m_dark ? QColor("#ffffff") : QColor("#1a1a1a")),
                                          qEnvironmentVariable("USER", "arento")));
    t->setItem(0, 1, new QTableWidgetItem("Actief"));
    t->setItem(0, 2, new QTableWidgetItem("Arento OS"));
    addBody(vl, t);
    return page;
}

QWidget *TaskManager::buildDetailsPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    auto *btnRun = makeCommand(page, "new", "Nieuwe taak uitvoeren");
    auto *btnEnd = makeCommand(page, "endtask", QString::fromUtf8("Taak beëindigen"));
    auto *btnEco = makeCommand(page, "leaf", QString::fromUtf8("Efficiëntiemodus"));
    vl->addWidget(buildPageHeader(page, "Details", {btnRun, btnEnd, btnEco}));

    m_detailsTable = makeTable(page, 0, {"Naam", "PID", "Status", "CPU", QStringLiteral("Werkset (geheugen)"), "Gebruikersnaam", "Threads", "Opdrachtregel"});
    // More columns than fit: the name keeps its own width and the table scrolls
    m_detailsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    m_detailsTable->setColumnWidth(0, 200);
    m_detailsTable->setColumnWidth(1, 70);
    m_detailsTable->setColumnWidth(2, 140);
    m_detailsTable->setColumnWidth(3, 60);
    m_detailsTable->setColumnWidth(4, 150);
    m_detailsTable->setColumnWidth(5, 120);
    m_detailsTable->setColumnWidth(7, 280);
    addBody(vl, m_detailsTable);
    m_detailsTable->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_detailsTable, &QWidget::customContextMenuRequested, this, &TaskManager::showDetailsMenu);
    connect(btnRun, &QToolButton::clicked, this, &TaskManager::runNewTask);
    connect(btnEnd, &QToolButton::clicked, this, [this] { endSelectedTask(m_detailsTable); });
    connect(btnEco, &QToolButton::clicked, this, [this] {
        const int row = m_detailsTable->currentRow();
        const QTableWidgetItem *pidItem = row >= 0 ? m_detailsTable->item(row, 1) : nullptr;
        if (pidItem)
            toggleEfficiencyMode(pidItem->text().toInt(), pidItem->data(kStartRole).toULongLong());
    });
    return page;
}

QWidget *TaskManager::buildServicesPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    auto *btnRun = makeCommand(page, "new", "Nieuwe taak uitvoeren");
    auto *btnStart = makeCommand(page, "play", "Starten");
    auto *btnStop = makeCommand(page, "endtask", "Stoppen");
    auto *btnRest = makeCommand(page, "refresh", "Opnieuw starten");
    connect(btnRun, &QToolButton::clicked, this, &TaskManager::runNewTask);
    connect(btnStart, &QToolButton::clicked, this, [this] { controlService("start"); });
    connect(btnStop, &QToolButton::clicked, this, [this] { controlService("stop"); });
    connect(btnRest, &QToolButton::clicked, this, [this] { controlService("restart"); });
    vl->addWidget(buildPageHeader(page, "Services", {btnRun, btnStart, btnStop, btnRest}));

    m_servicesTable = makeTable(page, 0, {"Naam", "Beschrijving", "Status"});
    m_servicesTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    m_servicesTable->horizontalHeader()->resizeSection(0, 220);
    m_servicesTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    addBody(vl, m_servicesTable);
    // Loaded the first time the page is opened (selectPage), not at start-up.
    return page;
}

QWidget *TaskManager::buildSettingsPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    vl->addWidget(buildPageHeader(page, "Instellingen", {}));

    auto *body = new QWidget(page);
    auto *bl = new QVBoxLayout(body);
    bl->setContentsMargins(24, 4, 24, 16);
    bl->setSpacing(4);
    auto addRow = [body, bl](const QString &title, const QString &desc, QWidget *control) {
        auto *card = new QFrame(body);
        card->setObjectName("tmCard");
        auto *hl = new QHBoxLayout(card);
        hl->setContentsMargins(16, 12, 16, 12);
        auto *txt = new QVBoxLayout;
        txt->setSpacing(2);
        auto *t = new QLabel(title, card);
        t->setObjectName("tmCardTitle");
        auto *d = new QLabel(desc, card);
        d->setObjectName("tmCardDesc");
        d->setWordWrap(true);
        txt->addWidget(t);
        txt->addWidget(d);
        hl->addLayout(txt, 1);
        control->setParent(card);
        hl->addWidget(control);
        bl->addWidget(card);
    };

    const QSettings cfg("Arento", "ArentoOS");
    auto *startCombo = new QComboBox(body);
    for (int i = 0; i < m_nav->count(); ++i)
        startCombo->addItem(m_nav->item(i)->data(kNameRole).toString());
    startCombo->setCurrentIndex(qBound(0, cfg.value("taskmgr/startPage", 0).toInt(), m_nav->count() - 1));
    connect(startCombo, &QComboBox::currentIndexChanged, this, [](int i) {
        QSettings("Arento", "ArentoOS").setValue("taskmgr/startPage", i);
    });

    auto *speedCombo = new QComboBox(body);
    speedCombo->addItems({"Hoog", "Normaal", "Laag", "Onderbroken"});
    speedCombo->setCurrentIndex(qBound(0, cfg.value("taskmgr/updateSpeed", 1).toInt(), 3));
    connect(speedCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
        QSettings("Arento", "ArentoOS").setValue("taskmgr/updateSpeed", i);
        applyUpdateSpeed(i);
    });

    addRow("Standaardstartpagina", "Kies de pagina die wordt geopend wanneer je Taakbeheer start", startCombo);
    addRow("Realtime-updatesnelheid", "Kies hoe vaak de gegevens in Taakbeheer worden bijgewerkt", speedCombo);
    bl->addStretch(1);
    vl->addWidget(body, 1);
    return page;
}

void TaskManager::applyUpdateSpeed(int speed)
{
    static const int intervals[] = {500, 1500, 4000, 0};
    m_intervalMs = intervals[qBound(0, speed, 3)];
    if (m_intervalMs > 0)
        m_timer->start(m_intervalMs);
    else
        m_timer->stop();
}

QString TaskManager::serviceStatusLabel(const QString &activeState, const QString &subState)
{
    // systemd's active state decides; "active (exited)" is a finished one-shot unit, still active
    if (activeState == QLatin1String("active"))
        return subState == QLatin1String("running") ? QStringLiteral("Wordt uitgevoerd") : QStringLiteral("Actief");
    if (activeState == QLatin1String("activating"))
        return QStringLiteral("Wordt gestart");
    if (activeState == QLatin1String("reloading"))
        return QStringLiteral("Wordt opnieuw geladen");
    if (activeState == QLatin1String("deactivating"))
        return QStringLiteral("Wordt gestopt");
    if (activeState == QLatin1String("failed"))
        return QStringLiteral("Mislukt");
    return QStringLiteral("Gestopt");
}

void TaskManager::refreshServices()
{
    if (!m_servicesTable) return;
    if (m_servicesLoading) {
        // The running query may predate a Start/Stop: query again once it has finished
        m_servicesRequeryPending = true;
        return;
    }
    m_servicesLoading = true;
    // Asynchronous: systemctl may take a while and must not freeze the window; a hung query
    // is killed after 10 s and ends in the error row, so F5 can try again
    AsyncProc::run("systemctl", {"list-units", "--type=service", "--no-pager", "--no-legend", "--plain"}, this,
                   [this](int code, const QString &out, const QString &) { showServices(code, out); },
                   10000);
}

void TaskManager::showServices(int exitCode, const QString &output)
{
    m_servicesLoading = false;
    if (!m_servicesTable) return;
    if (m_servicesRequeryPending) {
        m_servicesRequeryPending = false;
        QTimer::singleShot(0, this, &TaskManager::refreshServices);
    }
    m_servicesTable->clearSpans();
    m_servicesTable->setRowCount(0);
    if (exitCode != 0) {
        // Not marked as loaded: opening the page again or F5 tries again
        m_servicesLoaded = false;
        m_servicesTable->setRowCount(1);
        auto *err = new QTableWidgetItem("De services kunnen niet worden geladen. Druk op F5 om het opnieuw te proberen.");
        err->setFlags(Qt::ItemIsEnabled);
        m_servicesTable->setItem(0, 0, err);
        m_servicesTable->setSpan(0, 0, 1, m_servicesTable->columnCount());
        return;
    }
    m_servicesLoaded = true; // also when the query succeeded without any unit
    const auto lines = output.split('\n', Qt::SkipEmptyParts);
    const int n = int(qMin(qsizetype(50), lines.size()));
    m_servicesTable->setRowCount(n);
    for (int i = 0; i < n; ++i) {
        QStringList parts = lines[i].simplified().split(' ');
        if (!parts.isEmpty() && !parts.first().contains('.'))
            parts.removeFirst(); // status bullet of failed units
        if (parts.size() < 4) continue;
        const QString unit = parts[0];
        QString name = unit;
        if (name.endsWith(".service"))
            name.chop(8);
        auto *it0 = new QTableWidgetItem(name);
        it0->setData(Qt::UserRole, unit);
        m_servicesTable->setItem(i, 0, it0);
        m_servicesTable->setItem(i, 1, new QTableWidgetItem(parts.mid(4).join(' ')));
        auto *stateItem = new QTableWidgetItem(serviceStatusLabel(parts[2], parts[3]));
        stateItem->setToolTip(QString("%1 (%2)").arg(parts[2], parts[3]));
        m_servicesTable->setItem(i, 2, stateItem);
    }
}

void TaskManager::controlService(const QString &action)
{
    if (!m_servicesTable || m_servicesTable->currentRow() < 0) return;
    const QTableWidgetItem *it = m_servicesTable->item(m_servicesTable->currentRow(), 0);
    if (!it) return;
    const QString svc = it->data(Qt::UserRole).toString();
    if (svc.isEmpty())
        return; // the error row, not a service
    QProcess::startDetached("pkexec", {"systemctl", action, svc});
    QTimer::singleShot(1200, this, &TaskManager::refreshServices);
}

QVector<TaskManager::CoreTicks> TaskManager::parsePerCoreCpu(const QString &procStat)
{
    QVector<CoreTicks> out;
    for (const QString &ln : procStat.split('\n', Qt::SkipEmptyParts)) {
        if (!ln.startsWith("cpu") || ln.startsWith("cpu ")) continue;
        const QStringList p = ln.simplified().split(' ');
        if (p.size() < 5) continue;
        quint64 tot = 0;
        for (int i = 1; i < p.size(); ++i) tot += p[i].toULongLong();
        const quint64 idle = p[4].toULongLong() + (p.size() > 5 ? p[5].toULongLong() : 0);
        out.append({idle, tot});
    }
    return out;
}

QString TaskManager::readGpuTelemetry()
{
    QDir drm("/sys/class/drm");
    for (const QString &card : drm.entryList({"card*"}, QDir::Dirs)) {
        if (card.contains('-')) continue;
        QFile bf(drm.filePath(card + "/device/gpu_busy_percent"));
        if (bf.open(QIODevice::ReadOnly)) {
            const QString pct = QString::fromUtf8(bf.readAll()).trimmed();
            if (!pct.isEmpty()) return QString("GPU %1: %2%").arg(card.mid(4), pct);
        }
    }
    return "GPU 0";
}

void TaskManager::refresh()
{
    if (m_scanThread) {
        m_scanPending = true;
        return;
    }
    double secs = m_intervalMs > 0 ? m_intervalMs / 1000.0 : 1.5;
    if (m_sampleClock.isValid())
        secs = qMax(0.05, double(m_sampleClock.restart()) / 1000.0);
    else
        m_sampleClock.start();

    int cpuPct = 0;
    quint64 totalDelta = 0;
    QFile sf("/proc/stat");
    if (sf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString line = QString::fromUtf8(sf.readAll()).split('\n').value(0);
        const auto parts = line.simplified().split(' ');
        if (parts.size() >= 5 && parts[0] == "cpu") {
            quint64 total = 0;
            for (int i = 1; i < parts.size(); ++i) total += parts[i].toULongLong();
            const quint64 idle = parts[4].toULongLong() + (parts.size() > 5 ? parts[5].toULongLong() : 0ULL);
            if (m_prevTotal > 0 && total > m_prevTotal) {
                totalDelta = total - m_prevTotal;
                const quint64 idleDelta = (idle >= m_prevIdle) ? qMin(idle - m_prevIdle, totalDelta) : 0ULL;
                cpuPct = qBound(0, int(100.0 * (1.0 - double(idleDelta) / double(totalDelta)) + 0.5), 100);
            }
            m_prevTotal = total;
            m_prevIdle = idle;
        }
    }

    double usedGb = 0, totGb = 0, cachedGb = 0, commitGb = 0, commitLimitGb = 0;
    int ramPct = 0;
    QFile mf("/proc/meminfo");
    if (mf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        double memTotalKb = 0, memAvailKb = 0, cachedKb = 0, commitKb = 0, commitLimitKb = 0;
        for (const QString &line : QString::fromUtf8(mf.readAll()).split('\n')) {
            const double kb = line.simplified().split(' ').value(1).toDouble();
            if (line.startsWith("MemTotal:")) memTotalKb = kb;
            else if (line.startsWith("MemAvailable:")) memAvailKb = kb;
            else if (line.startsWith("Cached:")) cachedKb = kb;
            else if (line.startsWith("Committed_AS:")) commitKb = kb;
            else if (line.startsWith("CommitLimit:")) commitLimitKb = kb;
        }
        const double gb = 1024.0 * 1024.0;
        if (memTotalKb > 0) {
            usedGb = (memTotalKb - memAvailKb) / gb;
            totGb = memTotalKb / gb;
            ramPct = qBound(0, int(100.0 * usedGb / totGb), 100);
        }
        cachedGb = cachedKb / gb;
        commitGb = commitKb / gb;
        commitLimitGb = commitLimitKb / gb;
    }

    // Disk: transfer rate, and the real active time of the disk holding C: when it is known
    quint64 curSectors = 0;
    quint64 curIoMs = 0;
    const bool perDisk = readDiskStat(m_diskDev, curSectors, curIoMs);
    if (!perDisk)
        curSectors = readDiskSectors(); // all disks together
    double diskKbPerSec = 0.0;
    if (m_prevDiskSectors > 0 && curSectors >= m_prevDiskSectors)
        diskKbPerSec = double(curSectors - m_prevDiskSectors) * 0.5 / secs; // 512-byte sectors
    m_prevDiskSectors = curSectors;
    double diskPct = 0.0;
    if (perDisk) {
        if (m_prevDiskIoMs > 0 && curIoMs >= m_prevDiskIoMs)
            diskPct = qBound(0.0, 100.0 * double(curIoMs - m_prevDiskIoMs) / (secs * 1000.0), 100.0);
        m_prevDiskIoMs = curIoMs;
    } else {
        diskPct = qBound(0.0, diskKbPerSec / 50.0, 100.0); // no per-disk data: scaled transfer rate
    }

    // Network throughput (KB/s -> scaled 0-100)
    quint64 curRx = 0, curTx = 0;
    readNetBytes(curRx, curTx);
    double rxKbps = 0.0, txKbps = 0.0; // kilobits per second
    if ((m_prevNetRx > 0 || m_prevNetTx > 0) && curRx >= m_prevNetRx && curTx >= m_prevNetTx) {
        rxKbps = double(curRx - m_prevNetRx) * 8.0 / 1000.0 / secs;
        txKbps = double(curTx - m_prevNetTx) * 8.0 / 1000.0 / secs;
    }
    m_prevNetRx = curRx;
    m_prevNetTx = curTx;
    const double netKbPerSec = (rxKbps + txKbps) / 8.0;
    const double netPct = qBound(0.0, netKbPerSec / 25.0, 100.0);

    const int gpuPct = m_gpuSpark ? gpuBusyPercent() : -1;

    auto pushHist = [](QVector<double> &h, double v) {
        h << v;
        if (h.size() > 60) h.removeFirst();
    };
    pushHist(m_cpuHist, cpuPct);
    pushHist(m_ramHist, ramPct);
    pushHist(m_diskHist, diskPct);
    pushHist(m_netHist, netPct);
    if (m_gpuSpark) pushHist(m_gpuHist, qMax(0, gpuPct));
    m_sampleTimes << m_monoClock.elapsed();
    if (m_sampleTimes.size() > 60) m_sampleTimes.removeFirst();

    auto sample = std::make_shared<Sample>();
    sample->cpuPct = cpuPct;
    sample->ramPct = ramPct;
    sample->gpuPct = gpuPct;
    sample->usedGb = usedGb;
    sample->totGb = totGb;
    sample->cachedGb = cachedGb;
    sample->commitGb = commitGb;
    sample->commitLimitGb = commitLimitGb;
    sample->perDisk = perDisk;
    sample->diskKbPerSec = diskKbPerSec;
    sample->diskPct = diskPct;
    sample->rxKbps = rxKbps;
    sample->txKbps = txKbps;
    sample->netPct = netPct;

    // Only plain data goes to the worker; X11 is read here, on the GUI thread
    const auto scan = [sample, totalDelta, secs, guiPids = readX11WindowPids(),
                       prevTicks = m_prevProcTicks, prevIo = m_prevProcIo,
                       prevSockets = m_prevSockets, hadSockets = m_socketsValid, firstScan = !m_sample] {
        sample->procs = readProcesses(prevTicks, totalDelta, sample->ticks, guiPids, prevIo, sample->io, secs);
        if (firstScan)
            return; // runs on the GUI thread: do not wait for a program
        sample->socketsValid = readTcpSockets(sample->sockets);
        if (!sample->socketsValid || !hadSockets)
            return;
        sample->netRates = true;
        const QHash<int, quint64> bytes = AppUsage::bytesPerProcess(prevSockets, sample->sockets);
        for (ProcInfo &p : sample->procs) {
            p.netBytes = bytes.value(p.pid);
            p.netMbps = double(p.netBytes) * 8.0 / 1e6 / secs;
        }
    };
    if (!m_sample) {
        scan();
        applySample(sample);
        return;
    }
    m_scanThread = QThread::create(scan);
    m_scanThread->setParent(this);
    connect(m_scanThread, &QThread::finished, this, [this, sample] {
        m_scanThread->deleteLater();
        m_scanThread = nullptr;
        applySample(sample);
        if (m_scanPending) {
            m_scanPending = false;
            refresh();
        }
    });
    m_scanThread->start();
}

void TaskManager::applySample(const std::shared_ptr<Sample> &sample)
{
    m_sample = sample;
    ++m_sampleCount;
    m_prevProcTicks = sample->ticks;
    m_prevProcIo = sample->io;
    m_prevSockets = sample->sockets;
    m_socketsValid = sample->socketsValid;
    updateHistory();

    const int cpuPct = sample->cpuPct;
    const int ramPct = sample->ramPct;
    const int gpuPct = sample->gpuPct;
    const double usedGb = sample->usedGb, totGb = sample->totGb, cachedGb = sample->cachedGb;
    const double commitGb = sample->commitGb, commitLimitGb = sample->commitLimitGb;
    const bool perDisk = sample->perDisk;
    const double diskKbPerSec = sample->diskKbPerSec, diskPct = sample->diskPct;
    const double rxKbps = sample->rxKbps, txKbps = sample->txKbps;
    const QList<ProcInfo> &allProcs = sample->procs;
    int totalThreads = 0;
    for (const auto &p : allProcs)
        totalThreads += p.threads;

    // Prestaties: resource list
    const double mhz = readCpuMhz();
    const QString speedTxt = mhz > 0 ? fmtNum(mhz / 1000.0, 2) + " GHz" : QString();
    QStorageInfo st = QStorageInfo::root();
    const double dTot = double(st.bytesTotal()) / (1024.0 * 1024.0 * 1024.0);
    const double dFree = double(st.bytesAvailable()) / (1024.0 * 1024.0 * 1024.0);
    if (m_cpuMini) m_cpuMini->setText(QString("%1%  %2").arg(cpuPct).arg(speedTxt).trimmed());
    if (m_ramMini) m_ramMini->setText(QString("%1/%2 GB (%3%)").arg(fmtNum(usedGb, 1), fmtNum(totGb, 1)).arg(ramPct));
    if (m_diskMini)
        m_diskMini->setText(perDisk ? QString("%1  %2%").arg(m_diskType).arg(qRound(diskPct)).trimmed()
                                    : fmtNum(diskKbPerSec, 0) + " kB/s");
    if (m_netMini) m_netMini->setText(QString("Verz.: %1  Ontv.: %2 Kbps").arg(fmtNum(txKbps, 0), fmtNum(rxKbps, 0)));
    if (m_gpuMini) m_gpuMini->setText(QString("%1%").arg(qMax(0, gpuPct)));
    if (m_cpuSpark) m_cpuSpark->setData(m_cpuHist, m_accent);
    if (m_ramSpark) m_ramSpark->setData(m_ramHist, m_accent);
    if (m_diskSpark) m_diskSpark->setData(m_diskHist, m_accent);
    if (m_netSpark) m_netSpark->setData(m_netHist, m_accent);
    if (m_gpuSpark) m_gpuSpark->setData(m_gpuHist, m_accent);

    // Prestaties: large graph + stats grid for the selected resource
    if (m_graph) {
        const int nProcs = int(allProcs.size());
        QString foot;
        // The graph holds the last 60 samples: name the time they really span (the interval can change)
        qint64 spanMs = m_sampleTimes.size() >= 2 ? m_sampleTimes.last() - m_sampleTimes.first() : 0;
        const int missing = 60 - int(m_sampleTimes.size());
        if (missing > 0 && m_intervalMs > 0)
            spanMs += qint64(missing) * m_intervalMs;
        const qint64 spanSecs = qMax<qint64>(1, (spanMs + 500) / 1000);
        m_graph->setTimes(m_sampleTimes, m_intervalMs);
        if (m_graphSpan)
            m_graphSpan->setText(spanSecs == 1 ? QStringLiteral("1 seconde") : QString("%1 seconden").arg(spanSecs));
        if (m_perfMode == 0) {
            m_perfTitle->setText("CPU");
            m_perfSub->setText(m_cpuModel);
            m_graphTopLeft->setText("% gebruik");
            m_graph->setData(m_cpuHist, m_accent);
            // Per-core breakdown + GPU telemetry
            QFile cf("/proc/stat");
            if (cf.open(QIODevice::ReadOnly)) {
                const auto curCores = parsePerCoreCpu(QString::fromUtf8(cf.readAll()));
                if (m_prevCoreTicks.size() == curCores.size()) {
                    QStringList cp;
                    for (int ci = 0; ci < curCores.size() && ci < 8; ++ci) {
                        const quint64 dt = (curCores[ci].total > m_prevCoreTicks[ci].total)
                            ? (curCores[ci].total - m_prevCoreTicks[ci].total) : 0ULL;
                        const quint64 di = (curCores[ci].idle >= m_prevCoreTicks[ci].idle)
                            ? qMin(curCores[ci].idle - m_prevCoreTicks[ci].idle, dt) : 0ULL;
                        const int pct = dt > 0 ? qBound(0, int((dt - di) * 100 / dt), 100) : 0;
                        cp << QString("K%1: %2%").arg(ci).arg(pct);
                    }
                    foot = "Gebruik per kern: " + cp.join("  ·  ") + "    |    " + readGpuTelemetry();
                }
                m_prevCoreTicks = curCores;
            }
            QList<QPair<QString, QString>> stats = {
                {"Gebruik", QString("%1%").arg(cpuPct)},
                {"Snelheid", speedTxt.isEmpty() ? QString("Onbekend") : speedTxt},
                {"Processen", QString::number(nProcs)},
                {"Threads", QString::number(totalThreads)},
                {"Actieve tijd", readUptimeStr()},
                {"Basissnelheid", m_cpuBaseGhz > 0 ? fmtNum(m_cpuBaseGhz, 2) + " GHz" : QString("Onbekend")},
                {"Sockets", "1"},
                {"Kernen", QString::number(m_cpuCores)},
                {"Logische processors", QString::number(QThread::idealThreadCount())},
            };
            if (m_isVm)
                stats.append(qMakePair(QString("Virtuele machine"), QString("Ja")));
            else
                stats.append(qMakePair(QString("Virtualisatie"), m_cpuVirt));
            setStats(stats);
        } else if (m_perfMode == 1) {
            m_perfTitle->setText("Geheugen");
            m_perfSub->setText(QString("%1 GB").arg(fmtNum(totGb, 1)));
            m_graphTopLeft->setText("Geheugengebruik");
            m_graph->setData(m_ramHist, m_accent);
            setStats({
                {"In gebruik", fmtNum(usedGb, 1) + " GB"},
                {"Beschikbaar", fmtNum(totGb - usedGb, 1) + " GB"},
                {"Toegewezen", QString("%1/%2 GB").arg(fmtNum(commitGb, 1), fmtNum(commitLimitGb, 1))},
                {"In cache", fmtNum(cachedGb, 1) + " GB"},
                {"Totaal", fmtNum(totGb, 1) + " GB"},
                {"Gebruik", QString("%1%").arg(ramPct)},
            });
        } else if (m_perfMode == 2) {
            // Measured for the disk holding C: when known, otherwise the throughput of all disks
            m_perfTitle->setText(perDisk ? QStringLiteral("Schijf 0 (C:)") : QStringLiteral("Schijven"));
            m_perfSub->setText(m_diskType);
            m_graphTopLeft->setText(perDisk ? QStringLiteral("Actieve tijd") : QStringLiteral("Overdrachtsnelheid"));
            m_graph->setData(m_diskHist, m_accent);
            QList<QPair<QString, QString>> diskStats;
            if (perDisk)
                diskStats.append(qMakePair(QString("Actieve tijd"), QString("%1%").arg(qRound(diskPct))));
            diskStats.append(qMakePair(QString("Overdrachtsnelheid"), fmtNum(diskKbPerSec, 0) + " kB/s"));
            diskStats.append(qMakePair(QString("Capaciteit van C:"), fmtNum(dTot, 0) + " GB"));
            diskStats.append(qMakePair(QString("Vrij op C:"), fmtNum(dFree, 1) + " GB"));
            if (perDisk)
                diskStats.append(qMakePair(QString("Systeemschijf"), QString("Ja")));
            if (!m_diskType.isEmpty())
                diskStats.append(qMakePair(QString("Type"), m_diskType));
            setStats(diskStats);
        } else if (m_perfMode == 3) {
            const QString kind = m_netWireless ? "Wi-Fi" : "Ethernet";
            m_perfTitle->setText(kind);
            m_perfSub->setText("Netwerkadapter");
            m_graphTopLeft->setText("Doorvoer");
            m_graph->setData(m_netHist, m_accent);
            setStats({
                {"Verzenden", fmtNum(txKbps, 0) + " Kbps"},
                {"Ontvangen", fmtNum(rxKbps, 0) + " Kbps"},
                {"Adapternaam", kind},
                {"Verbindingstype", kind},
                {"Status", netAdapterConnected(m_netIface) ? QString("Verbonden") : QString("Niet verbonden")},
            });
        } else {
            m_perfTitle->setText("GPU 0");
            m_perfSub->setText(readGpuTelemetry());
            m_graphTopLeft->setText("% gebruik");
            m_graph->setData(m_gpuHist, m_accent);
            setStats({
                {"Gebruik", QString("%1%").arg(qMax(0, gpuPct))},
                {"Adapter", "GPU 0"},
            });
        }
        m_perfFoot->setText(foot);
        m_perfFoot->setVisible(!foot.isEmpty());
    }

    showProcesses();
}

// Fills the Processen tree and the Details table from the last sample, filtered by the search box
void TaskManager::showProcesses()
{
    if (!m_sample)
        return;
    const int cpuPct = m_sample->cpuPct;
    const int ramPct = m_sample->ramPct;
    const double totGb = m_sample->totGb;
    const double diskPct = m_sample->diskPct;
    const double netPct = m_sample->netPct;

    const QString filter = m_search->text().trimmed().toLower();
    QList<ProcInfo> appProcs, bgProcs, shellProcs;
    for (const auto &p : std::as_const(m_sample->procs)) {
        if (!filter.isEmpty() && !p.name.toLower().contains(filter) && !QString::number(p.pid).contains(filter)
            && !p.windowTitle.toLower().contains(filter) && !p.displayName.toLower().contains(filter))
            continue;
        if (p.category == CatApp) appProcs << p;
        else if (p.category == CatShell) shellProcs << p;
        else bgProcs << p;
    }

    // Open built-in Arento windows (they all live inside the shell process).
    struct BuiltinWin { QPointer<WinWindow> win; QString title; QString appId; };
    QList<BuiltinWin> builtinWins;
    if (QWidget *top = window()) {
        for (WinWindow *w : top->findChildren<WinWindow *>()) {
            const QString t = w->title();
            if (!filter.isEmpty() && !t.toLower().contains(filter))
                continue;
            builtinWins.append({w, t, w->property("arentoAppId").toString()});
        }
    }

    // Processen: grouped tree (Apps / Achtergrondprocessen / Arento-processen) with heat-map cells
    if (m_procTree) {
        m_procTree->setHeaderLabels({"Naam", "Status", columnHeader("CPU", cpuPct), columnHeader("Geheugen", ramPct),
                                     columnHeader("Schijf", diskPct), columnHeader("Netwerk", netPct)});
        const double totMb = totGb * 1024.0;
        const bool grouped = !m_groupAction || m_groupAction->isChecked();
        const QIcon procIcon = tmIcon("app", 16, m_dark ? QColor("#ffffff") : QColor("#1a1a1a"));
        {
            const QSignalBlocker block(m_procTree);
            const int scroll = m_procTree->verticalScrollBar()->value();
            m_procTree->clear();
            QTreeWidgetItem *toSelect = nullptr;

            auto shade = [this](QTreeWidgetItem *it, int col, double pct) {
                it->setBackground(col, heatColor(pct, m_dark));
                it->setTextAlignment(col, Qt::AlignRight | Qt::AlignVCenter);
            };
            auto place = [&](QTreeWidgetItem *it, QTreeWidgetItem *parent) {
                if (parent) parent->addChild(it);
                else m_procTree->addTopLevelItem(it);
                const QString itemKey = it->data(0, kKeyRole).toString();
                if (!m_selectedKey.isEmpty() && !itemKey.startsWith("g:") && itemKey == m_selectedKey)
                    toSelect = it;
            };
            auto addGroup = [&](const QString &key, const QString &label) -> QTreeWidgetItem * {
                if (!grouped) return nullptr;
                auto *g = new QTreeWidgetItem;
                g->setText(0, label);
                g->setData(0, kKeyRole, key);
                // Group headers never take the row selection highlight
                g->setFlags(g->flags() & ~Qt::ItemIsSelectable);
                QFont f = g->font(0);
                f.setWeight(QFont::DemiBold);
                g->setFont(0, f);
                place(g, nullptr);
                g->setFirstColumnSpanned(true);
                return g;
            };
            auto addBuiltin = [&](QTreeWidgetItem *parent, const BuiltinWin &bw) {
                auto *it = new QTreeWidgetItem;
                const int wid = bw.win ? bw.win->id() : -1;
                it->setIcon(0, WinIcons::forAppId(bw.appId, 16));
                it->setText(0, bw.title);
                it->setToolTip(0, QString("%1 (ingebouwde Arento-app)").arg(bw.title));
                it->setData(0, kWinRole, wid);
                it->setData(0, kKeyRole, QString("w:%1").arg(wid));
                it->setText(1, (bw.win && !bw.win->isVisible()) ? QString("Geminimaliseerd") : QString());
                for (int c = 2; c < 6; ++c) shade(it, c, 0.0);
                place(it, parent);
            };
            auto addProc = [&](QTreeWidgetItem *parent, const ProcInfo &p) {
                auto *it = new QTreeWidgetItem;
                // PID plus start time: a reused PID never restores the selection onto another process
                const QString key = QString("p:%1:%2").arg(p.pid).arg(p.startTime);
                it->setIcon(0, p.appId.isEmpty() ? procIcon : WinIcons::forAppId(p.appId, 16));
                it->setText(0, p.displayName.isEmpty() ? p.name : p.displayName);
                it->setToolTip(0, QString("%1 (PID %2)").arg(p.name).arg(p.pid));
                it->setData(0, kPidRole, p.pid);
                it->setData(0, kStartRole, QVariant(qulonglong(p.startTime)));
                it->setData(0, kKeyRole, key);
                it->setText(1, processStatus(p));
                it->setText(2, fmtNum(p.cpuPct, 1) + "%");
                it->setText(3, fmtNum(p.memMb, 1) + " MB");
                it->setText(4, fmtNum(p.diskMbps, 1) + " MB/s");
                const bool netKnown = m_sample->netRates && p.netReadable;
                it->setText(5, netKnown ? fmtNum(p.netMbps, 1) + " Mbps" : QStringLiteral("–"));
                it->setToolTip(5, netKnown ? QStringLiteral("TCP-verkeer van dit proces")
                                           : QStringLiteral("Netwerkgebruik van dit proces is niet (of nog niet) te meten"));
                shade(it, 2, p.cpuPct);
                shade(it, 3, totMb > 0 ? 100.0 * p.memMb / totMb : 0.0);
                shade(it, 4, qMin(100.0, p.diskMbps * 10.0));
                shade(it, 5, qMin(100.0, p.netMbps));
                place(it, parent);
                // Expandable app row: its window underneath, like Windows lists an app's windows.
                if (!p.windowTitle.isEmpty() && p.windowTitle != p.name && p.windowTitle != p.displayName) {
                    auto *child = new QTreeWidgetItem;
                    child->setText(0, p.windowTitle);
                    child->setData(0, kPidRole, p.pid);
                    child->setData(0, kStartRole, QVariant(qulonglong(p.startTime)));
                    child->setData(0, kKeyRole, QString("t:%1:%2").arg(p.pid).arg(p.startTime));
                    place(child, it);
                    it->setExpanded(m_expandedRows.contains(key));
                }
            };

            const int appCount = int(builtinWins.size() + appProcs.size());
            const int maxApp = int(qMin(qsizetype(20), appProcs.size()));
            const int maxBuiltin = int(qMin(qsizetype(20), builtinWins.size()));
            const int maxBg = int(qMin(qsizetype(30), bgProcs.size()));
            const int maxShell = int(qMin(qsizetype(30), shellProcs.size()));

            QTreeWidgetItem *g = addGroup("g:apps", QString("Apps (%1)").arg(appCount));
            for (int i = 0; i < maxBuiltin; ++i) addBuiltin(g, builtinWins[i]);
            for (int i = 0; i < maxApp; ++i) addProc(g, appProcs[i]);
            g = addGroup("g:bg", QString("Achtergrondprocessen (%1)").arg(bgProcs.size()));
            for (int i = 0; i < maxBg; ++i) addProc(g, bgProcs[i]);
            if (maxShell > 0) {
                g = addGroup("g:shell", QString("Arento-processen (%1)").arg(shellProcs.size()));
                for (int i = 0; i < maxShell; ++i) addProc(g, shellProcs[i]);
            }
            for (int i = 0; i < m_procTree->topLevelItemCount(); ++i) {
                QTreeWidgetItem *top = m_procTree->topLevelItem(i);
                const QString key = top->data(0, kKeyRole).toString();
                if (key.startsWith("g:"))
                    top->setExpanded(!m_collapsedGroups.contains(key));
            }
            if (toSelect)
                m_procTree->setCurrentItem(toSelect);
            else
                m_procTree->clearSelection();
            m_procTree->verticalScrollBar()->setValue(scroll);
        }
        updateCommandState();
    }

    // Details table
    if (m_detailsTable) {
        const QLocale nl(QLocale::Dutch, QLocale::Netherlands);
        // Rows are re-sorted on every refresh: remember the chosen process itself, not its row
        int selPid = 0;
        quint64 selStart = 0;
        const int curRow = m_detailsTable->currentRow();
        if (const QTableWidgetItem *cur = curRow >= 0 ? m_detailsTable->item(curRow, 1) : nullptr) {
            selPid = cur->text().toInt();
            selStart = cur->data(kStartRole).toULongLong();
        }
        const int curCol = qMax(0, m_detailsTable->currentColumn());
        QList<ProcInfo> combined = appProcs + bgProcs + shellProcs;
        const int n = int(qMin(qsizetype(45), combined.size()));
        int selRow = -1;
        m_detailsTable->setRowCount(n);
        for (int i = 0; i < n; ++i) {
            const auto &p = combined[i];
            m_detailsTable->setItem(i, 0, new QTableWidgetItem(p.name));
            auto *pidItem = new QTableWidgetItem(QString::number(p.pid));
            pidItem->setData(kStartRole, QVariant(qulonglong(p.startTime)));
            m_detailsTable->setItem(i, 1, pidItem);
            if (selPid > 0 && p.pid == selPid && p.startTime == selStart)
                selRow = i;
            m_detailsTable->setItem(i, 2, new QTableWidgetItem(isSuspended(p) ? "Onderbroken" : "Wordt uitgevoerd"));
            m_detailsTable->setItem(i, 3, new QTableWidgetItem(QString("%1").arg(qRound(p.cpuPct), 2, 10, QChar('0'))));
            m_detailsTable->setItem(i, 4, new QTableWidgetItem(nl.toString(qlonglong(p.memMb * 1024.0)) + " K"));
            const QString proc = QString("/proc/%1").arg(p.pid);
            m_detailsTable->setItem(i, 5, new QTableWidgetItem(QFileInfo(proc).owner()));
            m_detailsTable->setItem(i, 6, new QTableWidgetItem(QString::number(p.threads)));
            QFile cmd(proc + "/cmdline");
            const QString line = cmd.open(QIODevice::ReadOnly) ? QString::fromLocal8Bit(cmd.read(4096).replace('\0', ' ')).trimmed() : QString();
            auto *lineItem = new QTableWidgetItem(line);
            lineItem->setToolTip(line.toHtmlEscaped().left(1000));
            m_detailsTable->setItem(i, 7, lineItem);
        }
        if (selRow >= 0) {
            m_detailsTable->setCurrentCell(selRow, curCol);
        } else {
            // The process is gone (or nothing was chosen): no other process may inherit the row
            m_detailsTable->clearSelection();
            m_detailsTable->setCurrentItem(nullptr);
        }
    }
}

void TaskManager::runNewTask()
{
    bool ok = false;
    const QString cmd = QInputDialog::getText(this, "Nieuwe taak maken",
        "Typ de naam van een programma, map, document of internetbron en Arento OS opent deze voor je.",
        QLineEdit::Normal, QString(), &ok);
    const QString in = cmd.trimmed();
    if (!ok || in.isEmpty())
        return;
    // Folders, documents and web addresses open in their default app; anything else runs as a command
    QString path = in;
    if (path == QLatin1String("~") || path.startsWith(QLatin1String("~/")))
        path = QDir::homePath() + path.mid(1);
    const QFileInfo fi(QDir::home().absoluteFilePath(path));
    const QUrl url(in, QUrl::StrictMode);
    const QString scheme = url.scheme().toLower();
    // A bare program name ("firefox") runs that program, even when the home folder holds a
    // file or folder of the same name; "~/firefox" or an absolute path opens the folder
    const bool isCommand = !in.contains('/') && !in.startsWith('~')
                           && !QStandardPaths::findExecutable(in.section(' ', 0, 0)).isEmpty();
    if (!isCommand && fi.exists() && (fi.isDir() || !fi.isExecutable()))
        QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absoluteFilePath()));
    else if (url.isValid() && (scheme == "http" || scheme == "https" || scheme == "ftp" || scheme == "mailto" || scheme == "file"))
        QDesktopServices::openUrl(url);
    else if (in.startsWith(QLatin1String("www."), Qt::CaseInsensitive) && !in.contains(' '))
        QDesktopServices::openUrl(QUrl("https://" + in));
    else
        QProcess::startDetached("/bin/sh", {"-c", in});
}

void TaskManager::endSelectedProcess()
{
    // Only a row the user can see: not one hidden in a collapsed group
    const QTreeWidgetItem *it = selectedProcessItem();
    if (!it) return;
    // Built-in Arento window row: close that window instead of killing the shell.
    const QVariant winId = it->data(0, kWinRole);
    if (winId.isValid()) {
        if (QWidget *top = window()) {
            for (WinWindow *w : top->findChildren<WinWindow *>()) {
                if (w->id() == winId.toInt()) {
                    emit w->closeRequested(w->id());
                    QTimer::singleShot(400, this, &TaskManager::refresh);
                    break;
                }
            }
        }
        return;
    }
    const int pid = it->data(0, kPidRole).toInt();
    if (pid <= 0 || pid == int(QCoreApplication::applicationPid())) return;
    const quint64 start = it->data(0, kStartRole).toULongLong();
    const QTreeWidgetItem *procItem = it->parent() && it->parent()->data(0, kPidRole).toInt() == pid ? it->parent() : it;
    const QString name = procItem->text(0).trimmed();
    if (QMessageBox::question(this, QString::fromUtf8("Taak beëindigen"),
            QString("Weet je zeker dat je '%1' (PID %2) wilt afsluiten?").arg(name).arg(pid))
        == QMessageBox::Yes) {
        // The process may have ended while the dialog was open and its PID been reused: without
        // a confirmed start time the identity is unknown, so no signal is sent
        if (start != 0 && readProcStartTime(pid) == start)
            ::kill(pid, SIGTERM);
        else
            QMessageBox::information(this, QString::fromUtf8("Taak beëindigen"),
                QString::fromUtf8("Dit proces kan niet meer worden bevestigd. Mogelijk is het al afgesloten."));
        QTimer::singleShot(400, this, &TaskManager::refresh);
    }
}

void TaskManager::showDetailsMenu(const QPoint &pos)
{
    const int row = m_detailsTable->indexAt(pos).row();
    const QTableWidgetItem *pidItem = row >= 0 ? m_detailsTable->item(row, 1) : nullptr;
    if (!pidItem)
        return;
    m_detailsTable->selectRow(row);
    const int pid = pidItem->text().toInt();
    const quint64 start = pidItem->data(kStartRole).toULongLong();
    const QString name = m_detailsTable->item(row, 0) ? m_detailsTable->item(row, 0)->text() : QString();
    QMenu menu(this);
    menu.addAction(QString::fromUtf8("Taak beëindigen"), this, [this] { endSelectedTask(m_detailsTable); });
    menu.addSeparator();
    QMenu *priority = menu.addMenu("Prioriteit instellen");
    const QList<QPair<QString, int>> levels{{"Hoog", -10}, {"Hoger dan normaal", -5}, {"Normaal", 0}, {"Lager dan normaal", 5}, {"Laag", 15}};
    for (const auto &level : levels)
        priority->addAction(level.first, this, [this, pid, start, value = level.second] { setProcessPriority(pid, start, value); });
    menu.addAction("Affiniteit instellen...", this, [this, pid, start, name] { chooseAffinity(pid, start, name); });
    menu.addSeparator();
    // Empty for a process of another user
    const QString program = QFile::symLinkTarget(QString("/proc/%1/exe").arg(pid));
    QAction *location = menu.addAction("Bestandslocatie openen", this, [program] {
        const QString dir = QFileInfo(program).absolutePath();
        if (!AppProcess::launch("explorer", {}, dir))
            QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });
    location->setEnabled(!program.isEmpty());
    menu.addAction("Online zoeken", this, [name] {
        QDesktopServices::openUrl(QUrl("https://duckduckgo.com/?q=" + QString::fromUtf8(QUrl::toPercentEncoding(name + " linux proces"))));
    });
    QAction *props = menu.addAction("Eigenschappen", this, [this, program] {
        const QFileInfo fi(program);
        const QLocale loc(QLocale::Dutch, QLocale::Netherlands);
        QMessageBox::information(this, "Eigenschappen van " + fi.fileName(),
            QString("Locatie: %1\nGrootte: %2\nGewijzigd: %3\nEigenaar: %4").arg(fi.absolutePath(), loc.formattedDataSize(fi.size()),
                loc.toString(fi.lastModified(), QLocale::ShortFormat), fi.owner()));
    });
    props->setEnabled(!program.isEmpty());
    menu.exec(m_detailsTable->viewport()->mapToGlobal(pos));
}

void TaskManager::setProcessPriority(int pid, quint64 startTime, int niceValue)
{
    const QString title = "Prioriteit instellen";
    if (pid <= 0 || startTime == 0 || readProcStartTime(pid) != startTime)
        QMessageBox::information(this, title, "Dit proces wordt niet meer uitgevoerd.");
    else if (setpriority(PRIO_PROCESS, id_t(pid), niceValue) != 0)
        QMessageBox::warning(this, title, "De prioriteit is niet gewijzigd. Een hogere prioriteit vraagt beheerdersrechten.");
    refresh();
}

void TaskManager::chooseAffinity(int pid, quint64 startTime, const QString &name)
{
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    if (pid <= 0 || startTime == 0 || readProcStartTime(pid) != startTime || sched_getaffinity(pid, sizeof(allowed), &allowed) != 0) {
        QMessageBox::information(this, "Affiniteit instellen", "Dit proces wordt niet meer uitgevoerd.");
        return;
    }
    QDialog dlg(this);
    dlg.setWindowTitle("Affiniteit instellen");
    auto *box = new QVBoxLayout(&dlg);
    box->addWidget(new QLabel(QString("Welke processors mogen %1 uitvoeren?").arg(name), &dlg));
    auto *list = new QListWidget(&dlg);
    const int cpus = qBound(1, QThread::idealThreadCount(), int(CPU_SETSIZE));
    for (int i = 0; i < cpus; ++i) {
        auto *item = new QListWidgetItem(QString("CPU %1").arg(i), list);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(CPU_ISSET(size_t(i), &allowed) ? Qt::Checked : Qt::Unchecked);
    }
    box->addWidget(list);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    box->addWidget(buttons);
    if (dlg.exec() != QDialog::Accepted)
        return;
    QStringList chosen;
    for (int i = 0; i < cpus; ++i) {
        if (list->item(i)->checkState() == Qt::Checked)
            chosen << QString::number(i);
    }
    if (chosen.isEmpty() || readProcStartTime(pid) != startTime) {
        QMessageBox::information(this, "Affiniteit instellen", chosen.isEmpty() ? QString("Kies minstens één processor.") : QString("Dit proces wordt niet meer uitgevoerd."));
        return;
    }
    // -a: every thread of the process
    AsyncProc::run("taskset", {"-a", "-cp", chosen.join(','), QString::number(pid)}, this, [this](int code, const QString &, const QString &) {
        if (code != 0)
            QMessageBox::warning(this, "Affiniteit instellen", "De affiniteit is niet gewijzigd. Voor dit proces zijn beheerdersrechten nodig.");
    });
}

void TaskManager::toggleEfficiencyMode(int pid, quint64 startTime)
{
    // Efficiëntiemodus = lowest scheduling priority; selecting it again restores the priority the
    // process had before (raising a priority again only works within the process's nice limit).
    if (pid <= 0 || pid == int(QCoreApplication::applicationPid())) return;
    const QString title = QString::fromUtf8("Efficiëntiemodus");
    // The PID must still belong to the process the user chose (PIDs are reused)
    if (startTime == 0 || readProcStartTime(pid) != startTime) {
        QMessageBox::information(this, title, "Dit proces wordt niet meer uitgevoerd.");
        refresh();
        return;
    }
    errno = 0;
    const int cur = getpriority(PRIO_PROCESS, id_t(pid));
    if (cur == -1 && errno != 0) {
        QMessageBox::warning(this, title, "De prioriteit van dit proces kan niet worden gelezen.");
        return;
    }
    const QString key = QString("nice/%1-%2").arg(pid).arg(startTime);
    if (cur >= 19) {
        bool known = false;
        const int savedNice = ecoOriginalNice().value(key).toInt(&known);
        // Unknown original priority (switched on outside this session): only on request
        if (!known
            && QMessageBox::question(this, title,
                   QString::fromUtf8("De oorspronkelijke prioriteit van dit proces is niet bekend. "
                                     "Normale prioriteit instellen?"))
                   != QMessageBox::Yes)
            return;
        const int target = known ? savedNice : 0;
        if (readProcStartTime(pid) != startTime) {
            QMessageBox::information(this, title, "Dit proces wordt niet meer uitgevoerd.");
            refresh();
            return;
        }
        if (setpriority(PRIO_PROCESS, id_t(pid), target) != 0) {
            QMessageBox::warning(this, title,
                QString::fromUtf8("Efficiëntiemodus kan voor dit proces niet worden uitgeschakeld: daarvoor zijn beheerdersrechten nodig."));
            return;
        }
        ecoOriginalNice().remove(key);
    } else {
        if (cur < lowestNiceAllowed(pid)
            && QMessageBox::question(this, title,
                   QString::fromUtf8("Na het inschakelen kan Efficiëntiemodus voor dit proces alleen met "
                                     "beheerdersrechten weer worden uitgeschakeld. Toch inschakelen?"))
                   != QMessageBox::Yes)
            return;
        // The PID may have been reused while the dialog was open
        if (readProcStartTime(pid) != startTime) {
            QMessageBox::information(this, title, "Dit proces wordt niet meer uitgevoerd.");
            refresh();
            return;
        }
        if (setpriority(PRIO_PROCESS, id_t(pid), 19) != 0) {
            QMessageBox::warning(this, title,
                "De prioriteit van dit proces kan niet worden gewijzigd: daarvoor zijn beheerdersrechten nodig.");
            return;
        }
        ecoOriginalNice().setValue(key, cur);
    }
    QTimer::singleShot(300, this, &TaskManager::refresh);
}

void TaskManager::endSelectedTask(QTableWidget *table)
{
    if (!table || table->currentRow() < 0) return;
    const int pidCol = 1;
    auto *pidItem = table->item(table->currentRow(), pidCol);
    auto *nameItem = table->item(table->currentRow(), 0);
    if (!pidItem || !nameItem || pidItem->text().isEmpty()) return;
    const QString name = nameItem->text().trimmed();
    const int pid = pidItem->text().toInt();
    const quint64 start = pidItem->data(kStartRole).toULongLong();
    if (pid <= 0 || pid == int(QCoreApplication::applicationPid())) return;
    if (QMessageBox::question(this, QString::fromUtf8("Taak beëindigen"),
            QString("Weet je zeker dat je '%1' (PID %2) wilt afsluiten?").arg(name).arg(pid))
        == QMessageBox::Yes) {
        // The process may have ended while the dialog was open and its PID been reused: without
        // a confirmed start time the identity is unknown, so no signal is sent
        if (start != 0 && readProcStartTime(pid) == start)
            ::kill(pid, SIGTERM);
        else
            QMessageBox::information(this, QString::fromUtf8("Taak beëindigen"),
                QString::fromUtf8("Dit proces kan niet meer worden bevestigd. Mogelijk is het al afgesloten."));
        QTimer::singleShot(400, this, &TaskManager::refresh);
    }
}

// ---------------------------------------------------------------------------
// Xlib helpers (kept last: Xlib defines macros such as None/Bool/Status).
// ---------------------------------------------------------------------------
#include <X11/Xlib.h>
#include <X11/Xatom.h>

namespace {
int tmIgnoreX11Errors(Display *, XErrorEvent *) { return 0; }

QString tmWindowTitle(Display *dpy, Window w, Atom netWmName, Atom utf8)
{
    Atom type = 0;
    int fmt = 0;
    unsigned long n = 0, after = 0;
    unsigned char *prop = nullptr;
    QString title;
    if (XGetWindowProperty(dpy, w, netWmName, 0, 512, False, utf8, &type, &fmt, &n, &after, &prop) == Success && prop) {
        title = QString::fromUtf8(reinterpret_cast<const char *>(prop), int(n));
        XFree(prop);
    }
    if (title.isEmpty()) {
        char *name = nullptr;
        if (XFetchName(dpy, w, &name) && name) {
            title = QString::fromLocal8Bit(name);
            XFree(name);
        }
    }
    return title;
}
} // namespace

static QHash<int, QString> readX11WindowPids()
{
    QHash<int, QString> out;
    static Display *dpy = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        if (qEnvironmentVariableIsSet("DISPLAY"))
            dpy = XOpenDisplay(nullptr);
    }
    if (!dpy)
        return out;

    XErrorHandler prev = XSetErrorHandler(tmIgnoreX11Errors);
    const Window root = DefaultRootWindow(dpy);
    // Atoms never change: one round trip each, once
    static const Atom clientList = XInternAtom(dpy, "_NET_CLIENT_LIST", False);
    static const Atom wmPid = XInternAtom(dpy, "_NET_WM_PID", False);
    static const Atom netWmName = XInternAtom(dpy, "_NET_WM_NAME", False);
    static const Atom utf8 = XInternAtom(dpy, "UTF8_STRING", False);

    Atom type = 0;
    int fmt = 0;
    unsigned long count = 0, after = 0;
    unsigned char *data = nullptr;
    if (XGetWindowProperty(dpy, root, clientList, 0, 4096, False, XA_WINDOW, &type, &fmt, &count, &after, &data) == Success
        && data && fmt == 32) {
        const Window *wins = reinterpret_cast<const Window *>(data);
        for (unsigned long i = 0; i < count; ++i) {
            unsigned char *pidData = nullptr;
            Atom pt = 0;
            int pf = 0;
            unsigned long pn = 0, pa = 0;
            if (XGetWindowProperty(dpy, wins[i], wmPid, 0, 1, False, XA_CARDINAL, &pt, &pf, &pn, &pa, &pidData) == Success
                && pidData) {
                if (pn > 0 && pf == 32) {
                    const int pid = int(*reinterpret_cast<const unsigned long *>(pidData));
                    if (pid > 0 && !out.contains(pid))
                        out.insert(pid, tmWindowTitle(dpy, wins[i], netWmName, utf8));
                }
                XFree(pidData);
            }
        }
    }
    if (data)
        XFree(data);
    // Every request above waits for its reply, so its errors have arrived: no XSync needed
    XSetErrorHandler(prev);
    return out;
}
