#include "taskmanager.h"
#include "icons.h"
#include "winwindow.h"
#include <QCoreApplication>
#include <QPointer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QStackedWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QPainter>
#include <QPainterPath>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QProcess>
#include <QInputDialog>
#include <QMessageBox>
#include <QThread>
#include <QStorageInfo>
#include <algorithm>
#include <csignal>

class LiveGraphWidget : public QWidget
{
public:
    explicit LiveGraphWidget(bool mini = false, QWidget *parent = nullptr)
        : QWidget(parent)
        , m_mini(mini)
    {
        if (m_mini)
            setFixedSize(48, 34);
        else
            setMinimumHeight(210);
    }

    void setData(const QVector<double> &values, const QColor &stroke)
    {
        m_values = values;
        m_stroke = stroke;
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
        const QRectF r = rect().adjusted(1, 1, -1, -1);

        p.fillRect(r, m_dark ? QColor("#202020") : QColor("#ffffff"));
        p.setPen(QPen(m_stroke, m_mini ? 1.0 : 1.2));
        p.drawRect(r);

        if (!m_mini) {
            QColor gridCol = m_stroke;
            gridCol.setAlpha(m_dark ? 55 : 40);
            p.setPen(QPen(gridCol, 1));
            for (int i = 1; i < 10; ++i) {
                const qreal x = r.left() + r.width() * i / 10.0;
                p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            }
            for (int i = 1; i < 4; ++i) {
                const qreal y = r.top() + r.height() * i / 4.0;
                p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
            }
        }

        if (m_values.size() < 2)
            return;

        QPainterPath line;
        QPainterPath fill;
        const int maxPts = m_mini ? 30 : 60;
        const int n = m_values.size();
        const int startIdx = qMax(0, n - maxPts);
        const int count = n - startIdx;
        for (int i = 0; i < count; ++i) {
            const qreal x = r.right() - (count - 1 - i) * (r.width() / qMax(1, maxPts - 1));
            const qreal val = qBound(0.0, m_values[startIdx + i], 100.0);
            const qreal y = r.bottom() - (val / 100.0) * r.height();
            if (i == 0) {
                line.moveTo(x, y);
                fill.moveTo(x, r.bottom());
                fill.lineTo(x, y);
            } else {
                line.lineTo(x, y);
                fill.lineTo(x, y);
            }
        }
        fill.lineTo(r.right(), r.bottom());
        fill.closeSubpath();

        QColor fillCol = m_stroke;
        fillCol.setAlpha(m_mini ? 60 : 45);
        p.setPen(Qt::NoPen);
        p.setBrush(fillCol);
        p.drawPath(fill);

        p.setPen(QPen(m_stroke, m_mini ? 1.3 : 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(line);
    }

private:
    bool m_mini = false;
    bool m_dark = false;
    QVector<double> m_values;
    QColor m_stroke = QColor("#0067c0");
};

// pid -> window title of every top-level X11 client (_NET_CLIENT_LIST + _NET_WM_PID).
// Implemented at the bottom of this file so the Xlib macros don't leak into Qt code.
static QHash<int, QString> readX11WindowPids();

namespace {
enum ProcCategory { CatApp = 0, CatBackground = 1, CatShell = 2 };

struct ProcInfo {
    int pid = 0;
    QString name;
    QString state;
    QString windowTitle;
    double memMb = 0.0;
    double cpuPct = 0.0;
    quint64 cpuTicks = 0;
    int category = CatBackground;
    bool isApp = false;
};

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

quint64 readProcTicks(int pid)
{
    QFile f(QString("/proc/%1/stat").arg(pid));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return 0;
    const QString txt = QString::fromUtf8(f.readAll());
    const int rp = txt.lastIndexOf(')');
    if (rp < 0) return 0;
    const auto fields = txt.mid(rp + 2).simplified().split(' ');
    // fields[11] = utime, fields[12] = stime (0-based after comm)
    if (fields.size() > 13)
        return fields[11].toULongLong() + fields[12].toULongLong();
    return 0;
}

QList<ProcInfo> readProcesses(const QHash<int, quint64> &prevTicks, quint64 totalCpuDelta, QHash<int, quint64> &outTicks,
                              const QHash<int, QString> &guiPids)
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
            else if (line.startsWith("VmRSS:")) {
                const auto parts = line.mid(6).simplified().split(' ');
                if (!parts.isEmpty()) info.memMb = parts[0].toDouble() / 1024.0;
            }
        }
        if (info.name.isEmpty() || info.memMb <= 0.1)
            continue;
        info.name = resolveProcName(pid, info.name);

        info.cpuTicks = readProcTicks(pid);
        outTicks.insert(pid, info.cpuTicks);
        if (totalCpuDelta > 0 && prevTicks.contains(pid) && info.cpuTicks >= prevTicks.value(pid)) {
            const quint64 dt = info.cpuTicks - prevTicks.value(pid);
            info.cpuPct = qBound(0.0, 100.0 * double(dt) / double(totalCpuDelta) * QThread::idealThreadCount(), 100.0);
        }
        if (pid == selfPid || isShellProcess(info.name)) {
            info.category = CatShell;
        } else if (guiPids.contains(pid)) {
            info.category = CatApp;
            info.windowTitle = guiPids.value(pid);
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

QString readCpuModel()
{
    QFile f("/proc/cpuinfo");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
            if (line.startsWith("model name")) {
                const int idx = line.indexOf(':');
                if (idx >= 0) return line.mid(idx + 1).trimmed();
            }
        }
    }
    return QString("%1-core Processor").arg(QThread::idealThreadCount());
}

QString readUptimeStr()
{
    QFile f("/proc/uptime");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return "0:00:00";
    const double secs = QString::fromUtf8(f.readAll()).split(' ').value(0).toDouble();
    const int s = int(secs);
    return QString("%1:%2:%3").arg(s / 3600).arg((s % 3600) / 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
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

quint64 readNetBytes()
{
    QFile f("/proc/net/dev");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return 0;
    quint64 sum = 0;
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts)) {
        const int col = line.indexOf(':');
        if (col < 0) continue;
        const QString iface = line.left(col).trimmed();
        if (iface == "lo") continue;
        const auto p = line.mid(col + 1).simplified().split(' ');
        if (p.size() >= 9)
            sum += p[0].toULongLong() + p[8].toULongLong();
    }
    return sum;
}
} // namespace

TaskManager::TaskManager(QWidget *parent)
    : QWidget(parent)
    , m_search(new QLineEdit(this))
    , m_nav(new QListWidget(this))
    , m_pages(new QStackedWidget(this))
    , m_timer(new QTimer(this))
    , m_cpuModel(readCpuModel())
{
    setWindowTitle("Taakbeheer");
    resize(1020, 650);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // Top centered Windows 11 Task Manager search bar
    auto *topStrip = new QWidget(this);
    topStrip->setObjectName("topStrip");
    topStrip->setFixedHeight(46);
    auto *tsl = new QHBoxLayout(topStrip);
    tsl->setContentsMargins(16, 6, 16, 6);
    m_search->setParent(topStrip);
    m_search->setFixedWidth(420);
    m_search->setPlaceholderText("Typ een naam, uitgever of PID om te zoeken");
    tsl->addStretch();
    tsl->addWidget(m_search);
    tsl->addStretch();
    outer->addWidget(topStrip);

    // Main split: Left 7-tab Windows 11 rail + Right pages
    auto *mainRow = new QHBoxLayout;
    mainRow->setContentsMargins(0, 0, 0, 0);
    mainRow->setSpacing(0);

    m_nav->setObjectName("tmNav");
    m_nav->setFixedWidth(196);
    m_nav->setIconSize(QSize(18, 18));

    struct Tab { const char *name; QIcon ic; };
    const Tab tabs[] = {
        {"Processen",        WinIcons::taskView(18)},
        {"Prestaties",       WinIcons::performance(18, QColor("#0067c0"))},
        {"App-geschiedenis", WinIcons::folder(18)},
        {"Opstart-apps",     WinIcons::settings(18)},
        {"Gebruikers",       WinIcons::userPerson(18, QColor("#0067c0"))},
        {"Details",          WinIcons::fileDoc(18)},
        {"Services",         WinIcons::terminal(18)},
    };
    for (const auto &t : tabs)
        new QListWidgetItem(t.ic, t.name, m_nav);

    m_pages->addWidget(buildProcessesPage());   // 0
    m_pages->addWidget(buildPerformancePage()); // 1
    m_pages->addWidget(buildHistoryPage());     // 2
    m_pages->addWidget(buildStartupPage());     // 3
    m_pages->addWidget(buildUsersPage());       // 4
    m_pages->addWidget(buildDetailsPage());     // 5
    m_pages->addWidget(buildServicesPage());    // 6

    mainRow->addWidget(m_nav);
    mainRow->addWidget(m_pages, 1);
    outer->addLayout(mainRow, 1);

    connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    connect(m_search, &QLineEdit::textChanged, this, &TaskManager::refresh);
    m_nav->setCurrentRow(0);

    setDarkTheme(false);

    connect(m_timer, &QTimer::timeout, this, &TaskManager::refresh);
    m_timer->start(1500);
    refresh();
}

void TaskManager::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(
            "TaskManager { background: #191919; }"
            "QWidget { color: #f3f3f3; }"
            "QWidget#topStrip { background: #202020; border-bottom: 1px solid #303030; }"
            "QLineEdit { background: #2b2b2b; color: #ffffff; border: 1px solid #3d3d3d; border-bottom: 2px solid #60cdff; border-radius: 6px; padding: 5px 12px; font-size: 12px; }"
            "QPushButton#cmdBtn { background: transparent; color: #f3f3f3; border: none; border-radius: 6px; padding: 6px 12px; font-size: 12px; }"
            "QPushButton#cmdBtn:hover { background: rgba(255,255,255,16); }"
            "QPushButton#miniCard { background: #242424; border: 1px solid #383838; border-radius: 8px; text-align: left; }"
            "QPushButton#miniCard:hover { background: #2c3a47; border: 1px solid #60cdff; }"
            "QLabel#perfStats { background: #242424; border: 1px solid #383838; border-radius: 8px; padding: 14px; font-size: 13px; }"
            "QListWidget#tmNav { background: #202020; border: none; border-right: 1px solid #303030; padding: 8px 6px; outline: none; }"
            "QListWidget#tmNav::item { padding: 9px 12px; border-radius: 6px; margin-bottom: 2px; font-size: 13px; color: #f3f3f3; }"
            "QListWidget#tmNav::item:selected { background: #333333; border-left: 3px solid #60cdff; font-weight: bold; }"
            "QListWidget#tmNav::item:hover:!selected { background: rgba(255,255,255,10); }"
            "QTableWidget { background: #202020; border: 1px solid #333333; border-radius: 8px; gridline-color: #2d2d2d; outline: none; font-size: 12px; }"
            "QHeaderView::section { background: #262626; color: #cccccc; border: none; border-bottom: 1px solid #333333; padding: 8px 10px; font-weight: bold; font-size: 11px; }"
            "QTableWidget::item:selected { background: #2d4a66; color: #ffffff; }"
            "QScrollBar:vertical { background: #202020; width: 8px; }"
            "QScrollBar::handle:vertical { background: #555555; border-radius: 4px; }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }");
    } else {
        setStyleSheet(
            "TaskManager { background: #f3f3f3; }"
            "QWidget { color: #1a1a1a; }"
            "QWidget#topStrip { background: #f3f3f3; border-bottom: 1px solid #e5e5e8; }"
            "QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-bottom: 2px solid #0067c0; border-radius: 6px; padding: 5px 12px; font-size: 12px; }"
            "QPushButton#cmdBtn { background: transparent; color: #1a1a1a; border: none; border-radius: 6px; padding: 6px 12px; font-size: 12px; }"
            "QPushButton#cmdBtn:hover { background: rgba(0,0,0,10); }"
            "QPushButton#miniCard { background: #ffffff; border: 1px solid #d8d8de; border-radius: 8px; text-align: left; }"
            "QPushButton#miniCard:hover { background: #eef4fb; border: 1px solid #0067c0; }"
            "QLabel#perfStats { background: #ffffff; border: 1px solid #e2e2e6; border-radius: 8px; padding: 14px; font-size: 13px; }"
            "QListWidget#tmNav { background: #f3f3f3; border: none; border-right: 1px solid #e5e5e8; padding: 8px 6px; outline: none; }"
            "QListWidget#tmNav::item { padding: 9px 12px; border-radius: 6px; margin-bottom: 2px; font-size: 13px; color: #1a1a1a; }"
            "QListWidget#tmNav::item:selected { background: #e6e6eb; border-left: 3px solid #0067c0; font-weight: bold; }"
            "QListWidget#tmNav::item:hover:!selected { background: rgba(0,0,0,7); }"
            "QTableWidget { background: #ffffff; border: 1px solid #e2e2e6; border-radius: 8px; gridline-color: #f0f0f4; outline: none; font-size: 12px; }"
            "QHeaderView::section { background: #f8f8fa; color: #3f3f46; border: none; border-bottom: 1px solid #e2e2e6; padding: 8px 10px; font-weight: bold; font-size: 11px; }"
            "QTableWidget::item:selected { background: #e5f1fb; color: #1a1a1a; }"
            "QScrollBar:vertical { background: #f3f3f3; width: 8px; }"
            "QScrollBar::handle:vertical { background: #c4c4cc; border-radius: 4px; }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }");
    }
    for (auto *g : {m_graph, m_cpuSpark, m_ramSpark, m_diskSpark, m_netSpark}) {
        if (g) g->setDark(dark);
    }
}

QWidget *TaskManager::buildProcessesPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(18, 14, 18, 14);
    vl->setSpacing(10);

    auto *hdr = new QHBoxLayout;
    auto *title = new QLabel("<b>Processen</b>", page);
    title->setStyleSheet("font-size: 18px;");
    auto *btnRun = new QPushButton("\u2295 Nieuwe taak uitvoeren", page);
    auto *btnEnd = new QPushButton("\u2298 Taak beëindigen", page);
    auto *btnRef = new QPushButton("\u21BB Vernieuwen", page);
    for (auto *b : {btnRun, btnEnd, btnRef}) {
        b->setObjectName("cmdBtn");
        b->setFocusPolicy(Qt::NoFocus);
    }
    hdr->addWidget(title);
    hdr->addStretch();
    hdr->addWidget(btnRun);
    hdr->addWidget(btnEnd);
    hdr->addWidget(btnRef);
    vl->addLayout(hdr);

    m_procTable = new QTableWidget(0, 5, page);
    m_procTable->setHorizontalHeaderLabels({"Naam", "Status", "CPU", "Geheugen", "PID"});
    m_procTable->verticalHeader()->setVisible(false);
    m_procTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_procTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_procTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_procTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c = 1; c < 5; ++c)
        m_procTable->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    vl->addWidget(m_procTable, 1);

    connect(btnRun, &QPushButton::clicked, this, &TaskManager::runNewTask);
    connect(btnEnd, &QPushButton::clicked, this, [this] { endSelectedTask(m_procTable); });
    connect(btnRef, &QPushButton::clicked, this, &TaskManager::refresh);
    return page;
}

QWidget *TaskManager::buildPerformancePage()
{
    auto *page = new QWidget(this);
    auto *hl = new QHBoxLayout(page);
    hl->setContentsMargins(16, 14, 16, 14);
    hl->setSpacing(14);

    // Left live sparkline rail (CPU, Geheugen, Schijf 0, Netwerk)
    auto *leftCol = new QWidget(page);
    leftCol->setFixedWidth(215);
    auto *ll = new QVBoxLayout(leftCol);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->setSpacing(8);

    auto makeMini = [&](const QString &head, QLabel *&valLbl, LiveGraphWidget *&spark, int mode) {
        auto *b = new QPushButton(leftCol);
        b->setObjectName("miniCard");
        b->setFixedHeight(64);
        b->setFocusPolicy(Qt::NoFocus);
        auto *row = new QHBoxLayout(b);
        row->setContentsMargins(10, 8, 10, 8);
        row->setSpacing(10);

        spark = new LiveGraphWidget(true, b);
        spark->setAttribute(Qt::WA_TransparentForMouseEvents);

        auto *txtCol = new QVBoxLayout();
        txtCol->setSpacing(2);
        auto *h = new QLabel(QString("<b>%1</b>").arg(head), b);
        h->setAttribute(Qt::WA_TransparentForMouseEvents);
        valLbl = new QLabel("...", b);
        valLbl->setStyleSheet("color: #71717a; font-size: 11px;");
        valLbl->setAttribute(Qt::WA_TransparentForMouseEvents);
        txtCol->addWidget(h);
        txtCol->addWidget(valLbl);

        row->addWidget(spark);
        row->addLayout(txtCol, 1);
        connect(b, &QPushButton::clicked, this, [this, mode] { m_perfMode = mode; refresh(); });
        return b;
    };
    ll->addWidget(makeMini("CPU", m_cpuMini, m_cpuSpark, 0));
    ll->addWidget(makeMini("Geheugen", m_ramMini, m_ramSpark, 1));
    ll->addWidget(makeMini("Schijf 0 (/)", m_diskMini, m_diskSpark, 2));
    ll->addWidget(makeMini("Netwerk", m_netMini, m_netSpark, 3));
    ll->addStretch();

    // Right live Windows 11 graph pane
    auto *rightCol = new QWidget(page);
    auto *rl = new QVBoxLayout(rightCol);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->setSpacing(10);

    auto *gh = new QHBoxLayout;
    m_perfTitle = new QLabel("<b>CPU</b>", rightCol);
    m_perfTitle->setStyleSheet("font-size: 20px;");
    m_perfSub = new QLabel(m_cpuModel, rightCol);
    m_perfSub->setStyleSheet("color: #71717a; font-size: 12px;");
    gh->addWidget(m_perfTitle);
    gh->addStretch();
    gh->addWidget(m_perfSub);
    rl->addLayout(gh);

    m_graph = new LiveGraphWidget(false, rightCol);
    rl->addWidget(m_graph, 1);

    m_perfStats = new QLabel(rightCol);
    m_perfStats->setObjectName("perfStats");
    m_perfStats->setWordWrap(true);
    rl->addWidget(m_perfStats);

    hl->addWidget(leftCol);
    hl->addWidget(rightCol, 1);
    return page;
}

QWidget *TaskManager::buildHistoryPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(18, 14, 18, 14);
    auto *h = new QLabel("<b>App-geschiedenis</b>", page);
    h->setStyleSheet("font-size: 18px;");
    vl->addWidget(h);
    auto *t = new QTableWidget(4, 3, page);
    t->setHorizontalHeaderLabels({"App", "CPU-tijd", "Netwerk"});
    t->verticalHeader()->setVisible(false);
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    const char *apps[4][3] = {
        {"Arento OS Shell", "0:00:14", "0 MB"},
        {"Verkenner",       "0:00:03", "0 MB"},
        {"Instellingen",    "0:00:01", "0 MB"},
        {"Firefox Browser", "0:00:08", "2,4 MB"},
    };
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 3; ++c)
            t->setItem(r, c, new QTableWidgetItem(apps[r][c]));
    vl->addWidget(t, 1);
    return page;
}

QWidget *TaskManager::buildStartupPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(18, 14, 18, 14);
    auto *hdr = new QHBoxLayout;
    auto *h = new QLabel("<b>Opstart-apps</b>", page);
    h->setStyleSheet("font-size: 18px;");
    auto *btnTog = new QPushButton("Inschakelen / Uitschakelen", page);
    btnTog->setObjectName("cmdBtn");
    btnTog->setFocusPolicy(Qt::NoFocus);
    connect(btnTog, &QPushButton::clicked, this, &TaskManager::toggleStartupItem);
    hdr->addWidget(h);
    hdr->addStretch();
    hdr->addWidget(btnTog);
    vl->addLayout(hdr);

    m_startupTable = new QTableWidget(0, 3, page);
    m_startupTable->setHorizontalHeaderLabels({"Naam", "Status", "Opstartimpact"});
    m_startupTable->verticalHeader()->setVisible(false);
    m_startupTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_startupTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_startupTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    vl->addWidget(m_startupTable, 1);
    refreshStartup();
    return page;
}

void TaskManager::refreshStartup()
{
    if (!m_startupTable) return;
    QStringList files;
    QDir sysDir("/etc/xdg/autostart");
    for (const QString &f : sysDir.entryList({"*.desktop"}, QDir::Files, QDir::Name))
        files << f;
    QDir usrDir(QDir::homePath() + "/.config/autostart");
    for (const QString &f : usrDir.entryList({"*.desktop"}, QDir::Files, QDir::Name)) {
        if (!files.contains(f)) files << f;
    }
    m_startupTable->setRowCount(files.size());
    for (int i = 0; i < files.size(); ++i) {
        QString nm = files[i];
        nm.chop(8);
        bool disabled = false;
        QFile uf(usrDir.filePath(files[i]));
        if (uf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString c = QString::fromUtf8(uf.readAll());
            if (c.contains("Hidden=true") || c.contains("X-GNOME-Autostart-enabled=false"))
                disabled = true;
        }
        auto *it0 = new QTableWidgetItem(nm);
        it0->setData(Qt::UserRole, files[i]);
        m_startupTable->setItem(i, 0, it0);
        m_startupTable->setItem(i, 1, new QTableWidgetItem(disabled ? "Uitgeschakeld" : "Ingeschakeld"));
        m_startupTable->setItem(i, 2, new QTableWidgetItem("Laag"));
    }
}

void TaskManager::toggleStartupItem()
{
    if (!m_startupTable || m_startupTable->currentRow() < 0) return;
    const int r = m_startupTable->currentRow();
    const QString desktopFile = m_startupTable->item(r, 0)->data(Qt::UserRole).toString();
    const bool currentlyDisabled = (m_startupTable->item(r, 1)->text() == "Uitgeschakeld");
    const QString usrDirPath = QDir::homePath() + "/.config/autostart";
    QDir().mkpath(usrDirPath);
    const QString target = QDir(usrDirPath).filePath(desktopFile);
    const QString sysSrc = QDir("/etc/xdg/autostart").filePath(desktopFile);

    // Read existing user override or system desktop file to preserve Exec=, Icon=, etc.
    QStringList lines;
    const QString srcPath = QFile::exists(target) ? target : sysSrc;
    QFile in(srcPath);
    if (in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        lines = QString::fromUtf8(in.readAll()).split('\n');
        in.close();
    } else {
        lines << "[Desktop Entry]" << "Type=Application"
              << QString("Name=%1").arg(m_startupTable->item(r, 0)->text());
    }

    const QString hiddenLine = currentlyDisabled ? "Hidden=false" : "Hidden=true";
    bool foundHidden = false;
    QStringList outLines;
    for (const QString &ln : lines) {
        if (ln.startsWith("Hidden=")) {
            outLines << hiddenLine;
            foundHidden = true;
        } else if (ln.startsWith("X-GNOME-Autostart-enabled=")) {
            outLines << (currentlyDisabled ? "X-GNOME-Autostart-enabled=true" : "X-GNOME-Autostart-enabled=false");
        } else {
            outLines << ln;
        }
    }
    if (!foundHidden)
        outLines << hiddenLine;

    QSaveFile f(target);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write((outLines.join('\n') + '\n').toUtf8());
        f.commit();
    }
    refreshStartup();
}

QWidget *TaskManager::buildUsersPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(18, 14, 18, 14);
    auto *h = new QLabel("<b>Gebruikers</b>", page);
    h->setStyleSheet("font-size: 18px;");
    vl->addWidget(h);
    auto *t = new QTableWidget(1, 3, page);
    t->setHorizontalHeaderLabels({"Gebruiker", "Status", "Sessie"});
    t->verticalHeader()->setVisible(false);
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    t->setItem(0, 0, new QTableWidgetItem(qEnvironmentVariable("USER", "arento")));
    t->setItem(0, 1, new QTableWidgetItem("Actief"));
    t->setItem(0, 2, new QTableWidgetItem("Arento OS (X11)"));
    vl->addWidget(t, 1);
    return page;
}

QWidget *TaskManager::buildDetailsPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(18, 14, 18, 14);
    auto *hdr = new QHBoxLayout;
    auto *h = new QLabel("<b>Details</b>", page);
    h->setStyleSheet("font-size: 18px;");
    auto *btnEnd = new QPushButton("\u2298 Taak beëindigen", page);
    btnEnd->setObjectName("cmdBtn");
    hdr->addWidget(h);
    hdr->addStretch();
    hdr->addWidget(btnEnd);
    vl->addLayout(hdr);

    m_detailsTable = new QTableWidget(0, 5, page);
    m_detailsTable->setHorizontalHeaderLabels({"Naam", "PID", "Status", "CPU", "Geheugen (KB)"});
    m_detailsTable->verticalHeader()->setVisible(false);
    m_detailsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_detailsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_detailsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    vl->addWidget(m_detailsTable, 1);
    connect(btnEnd, &QPushButton::clicked, this, [this] { endSelectedTask(m_detailsTable); });
    return page;
}

QWidget *TaskManager::buildServicesPage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(18, 14, 18, 14);
    auto *hdr = new QHBoxLayout;
    auto *h = new QLabel("<b>Services (systemd)</b>", page);
    h->setStyleSheet("font-size: 18px;");
    auto *btnStart = new QPushButton("\u25B6 Starten", page);
    auto *btnStop = new QPushButton("\u25A0 Stoppen", page);
    auto *btnRest = new QPushButton("\u21BB Herstarten", page);
    for (auto *b : {btnStart, btnStop, btnRest}) {
        b->setObjectName("cmdBtn");
        b->setFocusPolicy(Qt::NoFocus);
    }
    connect(btnStart, &QPushButton::clicked, this, [this] { controlService("start"); });
    connect(btnStop, &QPushButton::clicked, this, [this] { controlService("stop"); });
    connect(btnRest, &QPushButton::clicked, this, [this] { controlService("restart"); });
    hdr->addWidget(h);
    hdr->addStretch();
    hdr->addWidget(btnStart);
    hdr->addWidget(btnStop);
    hdr->addWidget(btnRest);
    vl->addLayout(hdr);

    m_servicesTable = new QTableWidget(0, 3, page);
    m_servicesTable->setHorizontalHeaderLabels({"Naam", "Status", "Beschrijving"});
    m_servicesTable->verticalHeader()->setVisible(false);
    m_servicesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_servicesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_servicesTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    vl->addWidget(m_servicesTable, 1);
    refreshServices();
    return page;
}

void TaskManager::refreshServices()
{
    if (!m_servicesTable) return;
    QProcess proc;
    proc.start("systemctl", {"list-units", "--type=service", "--no-pager", "--no-legend"});
    proc.waitForFinished(2000);
    const auto lines = QString::fromUtf8(proc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
    const int n = qMin(50, lines.size());
    m_servicesTable->setRowCount(n);
    for (int i = 0; i < n; ++i) {
        const auto parts = lines[i].simplified().split(' ');
        if (parts.size() < 4) continue;
        m_servicesTable->setItem(i, 0, new QTableWidgetItem(parts[0]));
        m_servicesTable->setItem(i, 1, new QTableWidgetItem(parts[3]));
        m_servicesTable->setItem(i, 2, new QTableWidgetItem(parts.mid(4).join(' ')));
    }
}

void TaskManager::controlService(const QString &action)
{
    if (!m_servicesTable || m_servicesTable->currentRow() < 0) return;
    const QString svc = m_servicesTable->item(m_servicesTable->currentRow(), 0)->text();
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
            if (!pct.isEmpty()) return QString("GPU (%1): %2%").arg(card, pct);
        }
    }
    return "GPU: Mesa / DRM actief";
}

void TaskManager::refresh()
{
    int cpuPct = 0;
    quint64 totalDelta = 0;
    QFile sf("/proc/stat");
    if (sf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString line = QString::fromUtf8(sf.readAll()).split('\n').value(0);
        const auto parts = line.simplified().split(' ');
        if (parts.size() >= 5 && parts[0] == "cpu") {
            quint64 total = 0;
            for (int i = 1; i < parts.size(); ++i) total += parts[i].toULongLong();
            const quint64 idle = parts[4].toULongLong();
            if (m_prevTotal > 0 && total > m_prevTotal) {
                totalDelta = total - m_prevTotal;
                cpuPct = qBound(0, int(100.0 * (1.0 - double(idle - m_prevIdle) / double(totalDelta)) + 0.5), 100);
            }
            m_prevTotal = total;
            m_prevIdle = idle;
        }
    }

    double usedGb = 0, totGb = 0;
    int ramPct = 0;
    QFile mf("/proc/meminfo");
    if (mf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        double memTotalKb = 0, memAvailKb = 0;
        for (const QString &line : QString::fromUtf8(mf.readAll()).split('\n')) {
            if (line.startsWith("MemTotal:")) memTotalKb = line.simplified().split(' ')[1].toDouble();
            else if (line.startsWith("MemAvailable:")) memAvailKb = line.simplified().split(' ')[1].toDouble();
        }
        if (memTotalKb > 0) {
            usedGb = (memTotalKb - memAvailKb) / (1024.0 * 1024.0);
            totGb = memTotalKb / (1024.0 * 1024.0);
            ramPct = qBound(0, int(100.0 * usedGb / totGb), 100);
        }
    }

    // Disk activity (KB/s -> scaled 0-100)
    const quint64 curSectors = readDiskSectors();
    double diskKbPerSec = 0.0;
    if (m_prevDiskSectors > 0 && curSectors >= m_prevDiskSectors)
        diskKbPerSec = double(curSectors - m_prevDiskSectors) * 0.5 / 1.5; // 512B sectors over 1.5s
    m_prevDiskSectors = curSectors;
    const double diskPct = qBound(0.0, diskKbPerSec / 50.0, 100.0);

    // Network throughput (KB/s -> scaled 0-100)
    const quint64 curNet = readNetBytes();
    double netKbPerSec = 0.0;
    if (m_prevNetBytes > 0 && curNet >= m_prevNetBytes)
        netKbPerSec = double(curNet - m_prevNetBytes) / 1024.0 / 1.5;
    m_prevNetBytes = curNet;
    const double netPct = qBound(0.0, netKbPerSec / 25.0, 100.0);

    auto pushHist = [](QVector<double> &h, double v) {
        h << v;
        if (h.size() > 60) h.removeFirst();
    };
    pushHist(m_cpuHist, cpuPct);
    pushHist(m_ramHist, ramPct);
    pushHist(m_diskHist, diskPct);
    pushHist(m_netHist, netPct);

    QHash<int, quint64> newTicks;
    const auto allProcs = readProcesses(m_prevProcTicks, totalDelta, newTicks, readX11WindowPids());
    m_prevProcTicks = newTicks;

    const QString filter = m_search->text().trimmed().toLower();
    QList<ProcInfo> appProcs, bgProcs, shellProcs;
    for (const auto &p : allProcs) {
        if (!filter.isEmpty() && !p.name.toLower().contains(filter) && !QString::number(p.pid).contains(filter)
            && !p.windowTitle.toLower().contains(filter))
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

    // Update Performance mini cards & sparklines
    if (m_cpuMini) m_cpuMini->setText(QString("%1%").arg(cpuPct));
    if (m_ramMini) m_ramMini->setText(QString("%1 / %2 GB (%3%)").arg(usedGb, 0, 'f', 1).arg(totGb, 0, 'f', 1).arg(ramPct));
    if (m_diskMini) m_diskMini->setText(QString("%1 KB/s").arg(diskKbPerSec, 0, 'f', 0));
    if (m_netMini) m_netMini->setText(QString("%1 KB/s").arg(netKbPerSec, 0, 'f', 1));
    if (m_cpuSpark) m_cpuSpark->setData(m_cpuHist, QColor("#0067c0"));
    if (m_ramSpark) m_ramSpark->setData(m_ramHist, QColor("#7c3aed"));
    if (m_diskSpark) m_diskSpark->setData(m_diskHist, QColor("#16a34a"));
    if (m_netSpark) m_netSpark->setData(m_netHist, QColor("#d97706"));

    if (m_graph) {
        if (m_perfMode == 0) {
            m_perfTitle->setText("<b>CPU</b>");
            m_perfSub->setText(m_cpuModel);
            m_graph->setData(m_cpuHist, QColor("#0067c0"));
            // Per-CPU-core breakdown + GPU telemetry
            QString coreLine;
            QFile sf("/proc/stat");
            if (sf.open(QIODevice::ReadOnly)) {
                const auto curCores = parsePerCoreCpu(QString::fromUtf8(sf.readAll()));
                if (m_prevCoreTicks.size() == curCores.size()) {
                    QStringList cp;
                    for (int ci = 0; ci < curCores.size() && ci < 8; ++ci) {
                        const quint64 dt = curCores[ci].total - m_prevCoreTicks[ci].total;
                        const quint64 di = curCores[ci].idle - m_prevCoreTicks[ci].idle;
                        const int pct = dt > 0 ? int((dt - di) * 100 / dt) : 0;
                        cp << QString("K%1: %2%").arg(ci).arg(pct);
                    }
                    coreLine = "<br><b>Kernen:</b> " + cp.join("  •  ") + "    |    <b>" + readGpuTelemetry() + "</b>";
                }
                m_prevCoreTicks = curCores;
            }
            m_perfStats->setText(QString("<b>Gebruik:</b> %1%    |    <b>Processen:</b> %2    |    <b>Logische processors:</b> %3    |    <b>Actieve tijd:</b> %4%5")
                .arg(cpuPct).arg(allProcs.size()).arg(QThread::idealThreadCount()).arg(readUptimeStr(), coreLine));
        } else if (m_perfMode == 1) {
            m_perfTitle->setText("<b>Geheugen</b>");
            m_perfSub->setText(QString("%1 GB RAM").arg(totGb, 0, 'f', 1));
            m_graph->setData(m_ramHist, QColor("#7c3aed"));
            m_perfStats->setText(QString("<b>In gebruik:</b> %1 GB    |    <b>Beschikbaar:</b> %2 GB    |    <b>Totaal:</b> %3 GB (%4%)")
                .arg(usedGb, 0, 'f', 2).arg(totGb - usedGb, 0, 'f', 2).arg(totGb, 0, 'f', 1).arg(ramPct));
        } else if (m_perfMode == 2) {
            QStorageInfo st = QStorageInfo::root();
            const double dTot = st.bytesTotal() / (1024.0 * 1024.0 * 1024.0);
            const double dFree = st.bytesAvailable() / (1024.0 * 1024.0 * 1024.0);
            m_perfTitle->setText("<b>Schijf 0 (/)</b>");
            m_perfSub->setText(QString("%1 GB SSD/VDI").arg(dTot, 0, 'f', 0));
            m_graph->setData(m_diskHist, QColor("#16a34a"));
            m_perfStats->setText(QString("<b>Activiteit:</b> %1 KB/s    |    <b>Vrij:</b> %2 GB    |    <b>Capaciteit:</b> %3 GB")
                .arg(diskKbPerSec, 0, 'f', 1).arg(dFree, 0, 'f', 1).arg(dTot, 0, 'f', 1));
        } else {
            m_perfTitle->setText("<b>Netwerk</b>");
            m_perfSub->setText("Ethernet / Wi-Fi");
            m_graph->setData(m_netHist, QColor("#d97706"));
            m_perfStats->setText(QString("<b>Doorvoer:</b> %1 KB/s (%2 Kbps)    |    <b>Status:</b> Verbonden")
                .arg(netKbPerSec, 0, 'f', 1).arg(netKbPerSec * 8.0, 0, 'f', 0));
        }
    }

    // Update Processen table with Apps vs Background grouping & amber heatmap
    if (m_procTable) {
        m_procTable->setHorizontalHeaderLabels({
            "Naam", "Status",
            QString("CPU (%1%)").arg(cpuPct),
            QString("Geheugen (%1%)").arg(ramPct),
            "PID"
        });
        const int appCount = builtinWins.size() + appProcs.size();
        const int maxApp = qMin(20, appProcs.size());
        const int maxBuiltin = qMin(20, int(builtinWins.size()));
        const int maxBg = qMin(30, bgProcs.size());
        const int maxShell = qMin(30, shellProcs.size());
        const int rows = (appCount > 0 ? maxBuiltin + maxApp + 1 : 0) + (maxBg > 0 ? maxBg + 1 : 0)
                       + (maxShell > 0 ? maxShell + 1 : 0);
        m_procTable->setRowCount(rows);
        int row = 0;

        auto addGroupRow = [&](const QString &label) {
            auto *hdrItem = new QTableWidgetItem(label);
            QFont f = hdrItem->font();
            f.setBold(true);
            hdrItem->setFont(f);
            hdrItem->setFlags(Qt::ItemIsEnabled);
            const QColor grpBg = m_dark ? QColor("#2a2a2a") : QColor("#eef2f6");
            for (int c = 0; c < 5; ++c) {
                auto *cell = (c == 0) ? hdrItem : new QTableWidgetItem("");
                cell->setFlags(Qt::ItemIsEnabled);
                cell->setBackground(grpBg);
                m_procTable->setItem(row, c, cell);
            }
            ++row;
        };

        auto addBuiltinRow = [&](const BuiltinWin &bw) {
            auto *nameItem = new QTableWidgetItem(WinIcons::forAppId(bw.appId, 16), "  " + bw.title);
            nameItem->setData(Qt::UserRole, bw.win ? bw.win->id() : -1);
            nameItem->setToolTip(QString("%1 (ingebouwde Arento-app)").arg(bw.title));
            m_procTable->setItem(row, 0, nameItem);
            m_procTable->setItem(row, 1, new QTableWidgetItem(
                (bw.win && bw.win->isVisible()) ? "Actief" : "Geminimaliseerd"));
            m_procTable->setItem(row, 2, new QTableWidgetItem(""));
            m_procTable->setItem(row, 3, new QTableWidgetItem(""));
            m_procTable->setItem(row, 4, new QTableWidgetItem(""));
            ++row;
        };

        auto addProcRow = [&](const ProcInfo &p) {
            auto *nameItem = new QTableWidgetItem("  " + p.name);
            if (!p.windowTitle.isEmpty())
                nameItem->setToolTip(p.windowTitle);
            m_procTable->setItem(row, 0, nameItem);
            m_procTable->setItem(row, 1, new QTableWidgetItem(p.state.left(12)));

            auto *cpuItem = new QTableWidgetItem(QString("%1%").arg(p.cpuPct, 0, 'f', 1));
            if (p.cpuPct > 15.0) cpuItem->setBackground(m_dark ? QColor("#78350f") : QColor("#fde68a"));
            else if (p.cpuPct > 3.0) cpuItem->setBackground(m_dark ? QColor("#451a03") : QColor("#fef3c7"));
            m_procTable->setItem(row, 2, cpuItem);

            auto *memItem = new QTableWidgetItem(QString("%1 MB").arg(p.memMb, 0, 'f', 1));
            if (p.memMb > 60.0) memItem->setBackground(m_dark ? QColor("#78350f") : QColor("#fde68a"));
            else if (p.memMb > 25.0) memItem->setBackground(m_dark ? QColor("#451a03") : QColor("#fef3c7"));
            m_procTable->setItem(row, 3, memItem);

            m_procTable->setItem(row, 4, new QTableWidgetItem(QString::number(p.pid)));
            ++row;
        };

        if (appCount > 0) {
            addGroupRow(QString("Apps (%1)").arg(appCount));
            for (int i = 0; i < maxBuiltin; ++i) addBuiltinRow(builtinWins[i]);
            for (int i = 0; i < maxApp; ++i) addProcRow(appProcs[i]);
        }
        if (maxBg > 0) {
            addGroupRow(QString("Achtergrondprocessen (%1)").arg(bgProcs.size()));
            for (int i = 0; i < maxBg; ++i) addProcRow(bgProcs[i]);
        }
        if (maxShell > 0) {
            addGroupRow(QString("Arento-processen (%1)").arg(shellProcs.size()));
            for (int i = 0; i < maxShell; ++i) addProcRow(shellProcs[i]);
        }
    }

    // Update Details table
    if (m_detailsTable) {
        QList<ProcInfo> combined = appProcs + bgProcs + shellProcs;
        const int n = qMin(45, combined.size());
        m_detailsTable->setRowCount(n);
        for (int i = 0; i < n; ++i) {
            const auto &p = combined[i];
            m_detailsTable->setItem(i, 0, new QTableWidgetItem(p.name));
            m_detailsTable->setItem(i, 1, new QTableWidgetItem(QString::number(p.pid)));
            m_detailsTable->setItem(i, 2, new QTableWidgetItem(p.state.left(12)));
            m_detailsTable->setItem(i, 3, new QTableWidgetItem(QString("%1%").arg(p.cpuPct, 0, 'f', 1)));
            m_detailsTable->setItem(i, 4, new QTableWidgetItem(QString("%1 KB").arg(int(p.memMb * 1024))));
        }
    }
}

void TaskManager::runNewTask()
{
    bool ok = false;
    const QString cmd = QInputDialog::getText(this, "Nieuwe taak uitvoeren",
        "Typ de naam van een programma of opdracht:", QLineEdit::Normal, "x-terminal-emulator", &ok);
    if (ok && !cmd.trimmed().isEmpty())
        QProcess::startDetached("/bin/sh", {"-c", cmd});
}

void TaskManager::endSelectedTask(QTableWidget *table)
{
    if (!table || table->currentRow() < 0) return;
    // Built-in Arento window row: close that window instead of killing the shell.
    if (table == m_procTable) {
        auto *nameItem = table->item(table->currentRow(), 0);
        const QVariant winId = nameItem ? nameItem->data(Qt::UserRole) : QVariant();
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
    }
    const int pidCol = (table == m_procTable) ? 4 : 1;
    auto *pidItem = table->item(table->currentRow(), pidCol);
    if (!pidItem || pidItem->text().isEmpty()) return;
    const QString name = table->item(table->currentRow(), 0)->text().trimmed();
    const int pid = pidItem->text().toInt();
    if (pid <= 0 || pid == int(QCoreApplication::applicationPid())) return;
    if (QMessageBox::question(this, "Taak beëindigen",
            QString("Weet je zeker dat je '%1' (PID %2) wilt afsluiten?").arg(name).arg(pid))
        == QMessageBox::Yes) {
        ::kill(pid, SIGTERM);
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
    const Atom clientList = XInternAtom(dpy, "_NET_CLIENT_LIST", False);
    const Atom wmPid = XInternAtom(dpy, "_NET_WM_PID", False);
    const Atom netWmName = XInternAtom(dpy, "_NET_WM_NAME", False);
    const Atom utf8 = XInternAtom(dpy, "UTF8_STRING", False);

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
    XSync(dpy, False);
    XSetErrorHandler(prev);
    return out;
}
