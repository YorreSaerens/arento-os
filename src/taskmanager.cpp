#include "taskmanager.h"
#include "icons.h"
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
#include <QTextStream>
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
    explicit LiveGraphWidget(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumHeight(210);
    }

    void setData(const QVector<double> &values, const QColor &stroke)
    {
        m_values = values;
        m_stroke = stroke;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = rect().adjusted(1, 1, -1, -1);

        p.fillRect(r, QColor("#ffffff"));
        p.setPen(QPen(m_stroke, 1.2));
        p.drawRect(r);

        // Windows 11 subtle grid lines
        QColor gridCol = m_stroke;
        gridCol.setAlpha(40);
        p.setPen(QPen(gridCol, 1));
        for (int i = 1; i < 10; ++i) {
            const qreal x = r.left() + r.width() * i / 10.0;
            p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
        }
        for (int i = 1; i < 4; ++i) {
            const qreal y = r.top() + r.height() * i / 4.0;
            p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        }

        if (m_values.size() < 2)
            return;

        QPainterPath line;
        QPainterPath fill;
        const int maxPts = 60;
        const int n = m_values.size();
        for (int i = 0; i < n; ++i) {
            const qreal x = r.right() - (n - 1 - i) * (r.width() / qMax(1, maxPts - 1));
            const qreal val = qBound(0.0, m_values[i], 100.0);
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
        fillCol.setAlpha(45);
        p.setPen(Qt::NoPen);
        p.setBrush(fillCol);
        p.drawPath(fill);

        p.setPen(QPen(m_stroke, 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(line);
    }

private:
    QVector<double> m_values;
    QColor m_stroke = QColor("#0067c0");
};

namespace {
struct ProcInfo {
    int pid = 0;
    QString name;
    QString state;
    double memMb = 0.0;
};

QList<ProcInfo> readProcesses()
{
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
        if (!info.name.isEmpty() && info.memMb > 0.1)
            list << info;
    }
    std::sort(list.begin(), list.end(), [](const ProcInfo &a, const ProcInfo &b) {
        return a.memMb > b.memMb;
    });
    return list;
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
} // namespace

TaskManager::TaskManager(QWidget *parent)
    : QWidget(parent)
    , m_search(new QLineEdit(this))
    , m_nav(new QListWidget(this))
    , m_pages(new QStackedWidget(this))
    , m_timer(new QTimer(this))
{
    setWindowTitle("Taakbeheer");
    resize(980, 620);
    setStyleSheet(
        "TaskManager { background: #f3f3f3; }"
        "QWidget { color: #1a1a1a; }"
        "QWidget#topStrip { background: #f3f3f3; border-bottom: 1px solid #e5e5e8; }"
        "QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-bottom: 2px solid #0067c0; border-radius: 6px; padding: 5px 12px; font-size: 12px; }"
        "QPushButton#cmdBtn { background: transparent; color: #1a1a1a; border: none; border-radius: 6px; padding: 6px 12px; font-size: 12px; }"
        "QPushButton#cmdBtn:hover { background: rgba(0,0,0,10); }"
        "QTableWidget { background: #ffffff; border: 1px solid #e2e2e6; border-radius: 8px; gridline-color: #f0f0f4; outline: none; font-size: 12px; }"
        "QHeaderView::section { background: #f8f8fa; color: #3f3f46; border: none; border-bottom: 1px solid #e2e2e6; padding: 8px 10px; font-weight: bold; font-size: 11px; }"
        "QTableWidget::item:selected { background: #e5f1fb; color: #1a1a1a; }"
        "QScrollBar:vertical { background: #f3f3f3; width: 8px; }"
        "QScrollBar::handle:vertical { background: #c4c4cc; border-radius: 4px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }");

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

    m_nav->setFixedWidth(196);
    m_nav->setIconSize(QSize(18, 18));
    m_nav->setStyleSheet(
        "QListWidget { background: #f3f3f3; border: none; border-right: 1px solid #e5e5e8; padding: 8px 6px; outline: none; }"
        "QListWidget::item { padding: 9px 12px; border-radius: 6px; margin-bottom: 2px; font-size: 13px; color: #1a1a1a; }"
        "QListWidget::item:selected { background: #e6e6eb; border-left: 3px solid #0067c0; font-weight: bold; }"
        "QListWidget::item:hover:!selected { background: rgba(0,0,0,7); }");

    struct Tab { const char *name; QIcon ic; };
    const Tab tabs[] = {
        {"Processen",        WinIcons::taskView(18)},
        {"Prestaties",       WinIcons::network(18, QColor("#0067c0"))},
        {"App-geschiedenis", WinIcons::folder(18)},
        {"Opstart-apps",     WinIcons::settings(18)},
        {"Gebruikers",       WinIcons::accessibility(18)},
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

    connect(m_timer, &QTimer::timeout, this, &TaskManager::refresh);
    m_timer->start(1500);
    refresh();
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

    m_procTable = new QTableWidget(0, 4, page);
    m_procTable->setHorizontalHeaderLabels({"Naam", "Status", "Geheugen", "PID"});
    m_procTable->verticalHeader()->setVisible(false);
    m_procTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_procTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_procTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_procTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_procTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_procTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_procTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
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

    // Left mini cards (CPU, Geheugen, Schijf 0)
    auto *leftCol = new QWidget(page);
    leftCol->setFixedWidth(185);
    auto *ll = new QVBoxLayout(leftCol);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->setSpacing(8);

    auto makeMini = [&](const QString &head, QLabel *&valLbl, int mode) {
        auto *b = new QPushButton(leftCol);
        b->setFixedHeight(68);
        b->setFocusPolicy(Qt::NoFocus);
        b->setStyleSheet("QPushButton { background: #ffffff; border: 1px solid #d8d8de; border-radius: 8px; text-align: left; }"
                         "QPushButton:hover { background: #eef4fb; border: 1px solid #0067c0; }");
        auto *bl = new QVBoxLayout(b);
        bl->setContentsMargins(12, 8, 12, 8);
        auto *h = new QLabel(QString("<b>%1</b>").arg(head), b);
        h->setAttribute(Qt::WA_TransparentForMouseEvents);
        valLbl = new QLabel("...", b);
        valLbl->setStyleSheet("color: #52525b; font-size: 11px;");
        valLbl->setAttribute(Qt::WA_TransparentForMouseEvents);
        bl->addWidget(h);
        bl->addWidget(valLbl);
        connect(b, &QPushButton::clicked, this, [this, mode] { m_perfMode = mode; refresh(); });
        return b;
    };
    ll->addWidget(makeMini("CPU", m_cpuMini, 0));
    ll->addWidget(makeMini("Geheugen", m_ramMini, 1));

    QStorageInfo st = QStorageInfo::root();
    const double totGb = st.bytesTotal() / (1024.0 * 1024.0 * 1024.0);
    auto *diskLbl = new QLabel(QString("<b>Schijf 0 (/)</b><br><span style='color:#52525b;font-size:11px;'>%1 GB SSD/VDI</span>").arg(totGb, 0, 'f', 0), leftCol);
    diskLbl->setStyleSheet("background: #ffffff; border: 1px solid #d8d8de; border-radius: 8px; padding: 12px;");
    ll->addWidget(diskLbl);
    ll->addStretch();

    // Right live Windows 11 graph pane
    auto *rightCol = new QWidget(page);
    auto *rl = new QVBoxLayout(rightCol);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->setSpacing(10);

    auto *gh = new QHBoxLayout;
    m_perfTitle = new QLabel("<b>CPU</b>", rightCol);
    m_perfTitle->setStyleSheet("font-size: 20px;");
    m_perfSub = new QLabel(QString("%1 kernen • Linux").arg(QThread::idealThreadCount()), rightCol);
    m_perfSub->setStyleSheet("color: #52525b; font-size: 12px;");
    gh->addWidget(m_perfTitle);
    gh->addStretch();
    gh->addWidget(m_perfSub);
    rl->addLayout(gh);

    m_graph = new LiveGraphWidget(rightCol);
    rl->addWidget(m_graph, 1);

    m_perfStats = new QLabel(rightCol);
    m_perfStats->setStyleSheet("background: #ffffff; border: 1px solid #e2e2e6; border-radius: 8px; padding: 14px; font-size: 13px;");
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
        {"Arento OS Shell", "0:00:12", "0 MB"},
        {"Verkenner",       "0:00:02", "0 MB"},
        {"Instellingen",    "0:00:01", "0 MB"},
        {"Firefox Browser", "0:00:04", "1,2 MB"},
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
    auto *h = new QLabel("<b>Opstart-apps</b>", page);
    h->setStyleSheet("font-size: 18px;");
    vl->addWidget(h);

    auto *t = new QTableWidget(0, 3, page);
    t->setHorizontalHeaderLabels({"Naam", "Status", "Opstartimpact"});
    t->verticalHeader()->setVisible(false);
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    QDir d("/etc/xdg/autostart");
    const auto list = d.entryList({"*.desktop"}, QDir::Files, QDir::Name);
    t->setRowCount(list.size());
    for (int i = 0; i < list.size(); ++i) {
        QString nm = list[i]; nm.chop(8);
        t->setItem(i, 0, new QTableWidgetItem(nm));
        t->setItem(i, 1, new QTableWidgetItem("Ingeschakeld"));
        t->setItem(i, 2, new QTableWidgetItem("Laag"));
    }
    vl->addWidget(t, 1);
    return page;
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

    m_detailsTable = new QTableWidget(0, 4, page);
    m_detailsTable->setHorizontalHeaderLabels({"Naam", "PID", "Status", "Geheugen (KB)"});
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
    auto *h = new QLabel("<b>Services (systemd)</b>", page);
    h->setStyleSheet("font-size: 18px;");
    vl->addWidget(h);

    m_servicesTable = new QTableWidget(0, 3, page);
    m_servicesTable->setHorizontalHeaderLabels({"Naam", "Status", "Beschrijving"});
    m_servicesTable->verticalHeader()->setVisible(false);
    m_servicesTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);

    QProcess proc;
    proc.start("systemctl", {"list-units", "--type=service", "--no-pager", "--no-legend"});
    proc.waitForFinished(2000);
    const auto lines = QString::fromUtf8(proc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
    const int n = qMin(45, lines.size());
    m_servicesTable->setRowCount(n);
    for (int i = 0; i < n; ++i) {
        const auto parts = lines[i].simplified().split(' ');
        if (parts.size() < 4) continue;
        m_servicesTable->setItem(i, 0, new QTableWidgetItem(parts[0]));
        m_servicesTable->setItem(i, 1, new QTableWidgetItem(parts[3]));
        m_servicesTable->setItem(i, 2, new QTableWidgetItem(parts.mid(4).join(' ')));
    }
    vl->addWidget(m_servicesTable, 1);
    return page;
}

void TaskManager::refresh()
{
    int cpuPct = 0;
    QFile sf("/proc/stat");
    if (sf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString line = QString::fromUtf8(sf.readAll()).split('\n').value(0);
        const auto parts = line.simplified().split(' ');
        if (parts.size() >= 5 && parts[0] == "cpu") {
            quint64 total = 0;
            for (int i = 1; i < parts.size(); ++i) total += parts[i].toULongLong();
            const quint64 idle = parts[4].toULongLong();
            if (m_prevTotal > 0 && total > m_prevTotal)
                cpuPct = qBound(0, int(100.0 * (1.0 - double(idle - m_prevIdle) / double(total - m_prevTotal)) + 0.5), 100);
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

    m_cpuHist << cpuPct;
    if (m_cpuHist.size() > 60) m_cpuHist.removeFirst();
    m_ramHist << ramPct;
    if (m_ramHist.size() > 60) m_ramHist.removeFirst();

    const auto allProcs = readProcesses();
    const QString filter = m_search->text().trimmed().toLower();
    QList<ProcInfo> procs;
    for (const auto &p : allProcs) {
        if (filter.isEmpty() || p.name.toLower().contains(filter) || QString::number(p.pid).contains(filter))
            procs << p;
    }

    // Update Performance tab
    if (m_cpuMini) m_cpuMini->setText(QString("%1%").arg(cpuPct));
    if (m_ramMini) m_ramMini->setText(QString("%1 / %2 GB (%3%)").arg(usedGb, 0, 'f', 1).arg(totGb, 0, 'f', 1).arg(ramPct));
    if (m_graph) {
        if (m_perfMode == 0) {
            m_perfTitle->setText("<b>CPU</b>");
            m_graph->setData(m_cpuHist, QColor("#0067c0"));
            m_perfStats->setText(QString("<b>Gebruik:</b> %1%    |    <b>Processen:</b> %2    |    <b>Kernen:</b> %3    |    <b>Actieve tijd:</b> %4")
                .arg(cpuPct).arg(allProcs.size()).arg(QThread::idealThreadCount()).arg(readUptimeStr()));
        } else {
            m_perfTitle->setText("<b>Geheugen</b>");
            m_graph->setData(m_ramHist, QColor("#7c3aed"));
            m_perfStats->setText(QString("<b>In gebruik:</b> %1 GB    |    <b>Beschikbaar:</b> %2 GB    |    <b>Totaal:</b> %3 GB (%4%)")
                .arg(usedGb, 0, 'f', 2).arg(totGb - usedGb, 0, 'f', 2).arg(totGb, 0, 'f', 1).arg(ramPct));
        }
    }

    // Update Processen table (with Windows 11 amber heatmap cells!)
    if (m_procTable) {
        m_procTable->setHorizontalHeaderLabels({"Naam", "Status", QString("Geheugen (%1%)").arg(ramPct), "PID"});
        const int n = qMin(45, procs.size());
        m_procTable->setRowCount(n);
        for (int i = 0; i < n; ++i) {
            const auto &p = procs[i];
            m_procTable->setItem(i, 0, new QTableWidgetItem(p.name));
            m_procTable->setItem(i, 1, new QTableWidgetItem(p.state.left(12)));
            auto *memItem = new QTableWidgetItem(QString("%1 MB").arg(p.memMb, 0, 'f', 1));
            if (p.memMb > 45.0) memItem->setBackground(QColor("#fde68a"));
            else if (p.memMb > 20.0) memItem->setBackground(QColor("#fef3c7"));
            m_procTable->setItem(i, 2, memItem);
            m_procTable->setItem(i, 3, new QTableWidgetItem(QString::number(p.pid)));
        }
    }

    // Update Details table
    if (m_detailsTable) {
        const int n = qMin(45, procs.size());
        m_detailsTable->setRowCount(n);
        for (int i = 0; i < n; ++i) {
            const auto &p = procs[i];
            m_detailsTable->setItem(i, 0, new QTableWidgetItem(p.name));
            m_detailsTable->setItem(i, 1, new QTableWidgetItem(QString::number(p.pid)));
            m_detailsTable->setItem(i, 2, new QTableWidgetItem(p.state.left(12)));
            m_detailsTable->setItem(i, 3, new QTableWidgetItem(QString("%1 KB").arg(int(p.memMb * 1024))));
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
    const int pidCol = (table == m_procTable) ? 3 : 1;
    const QString name = table->item(table->currentRow(), 0)->text();
    const int pid = table->item(table->currentRow(), pidCol)->text().toInt();
    if (QMessageBox::question(this, "Taak beëindigen",
            QString("Weet je zeker dat je '%1' (PID %2) wilt afsluiten?").arg(name).arg(pid))
        == QMessageBox::Yes) {
        ::kill(pid, SIGTERM);
        QTimer::singleShot(400, this, &TaskManager::refresh);
    }
}
