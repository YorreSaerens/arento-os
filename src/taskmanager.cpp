#include "taskmanager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QMessageBox>
#include <algorithm>
#include <csignal>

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
    const auto entries = procDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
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
            if (line.startsWith("Name:"))
                info.name = line.mid(5).trimmed();
            else if (line.startsWith("State:"))
                info.state = line.mid(6).trimmed();
            else if (line.startsWith("VmRSS:")) {
                const auto parts = line.mid(6).simplified().split(' ');
                if (!parts.isEmpty())
                    info.memMb = parts[0].toDouble() / 1024.0;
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
} // namespace

TaskManager::TaskManager(QWidget *parent)
    : QWidget(parent)
    , m_cpuLbl(new QLabel("CPU: 0%", this))
    , m_cpuBar(new QProgressBar(this))
    , m_ramLbl(new QLabel("Geheugen: 0 / 0 GB", this))
    , m_ramBar(new QProgressBar(this))
    , m_table(new QTableWidget(0, 4, this))
    , m_timer(new QTimer(this))
{
    setWindowTitle("Taakbeheer");
    setStyleSheet(
        "TaskManager { background: #f3f3f3; }"
        "QWidget { color: #1a1a1a; }"
        "QWidget#statCard { background: #ffffff; border: 1px solid #e2e2e6; border-radius: 8px; }"
        "QProgressBar { background: #e5e5ea; border: none; border-radius: 4px; height: 8px; text-align: center; }"
        "QProgressBar::chunk { background: #0067c0; border-radius: 4px; }"
        "QTableWidget { background: #ffffff; border: 1px solid #e2e2e6; border-radius: 8px; gridline-color: #f0f0f4; outline: none; font-size: 12px; }"
        "QHeaderView::section { background: #f8f8fa; color: #3f3f46; border: none; border-bottom: 1px solid #e2e2e6; padding: 8px 10px; font-weight: bold; font-size: 12px; }"
        "QTableWidget::item:selected { background: #e5f1fb; color: #1a1a1a; }"
        "QPushButton#endBtn { background: #c42b1c; color: white; border: none; border-radius: 6px; padding: 7px 16px; font-size: 12px; font-weight: bold; }"
        "QPushButton#endBtn:hover { background: #a82215; }"
        "QPushButton#refBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 7px 14px; font-size: 12px; }"
        "QPushButton#refBtn:hover { background: #f0f0f4; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(12);

    // Top CPU & RAM summary cards
    auto *cards = new QHBoxLayout;
    cards->setSpacing(12);

    auto makeStatCard = [&](QLabel *lbl, QProgressBar *bar) {
        auto *card = new QWidget(this);
        card->setObjectName("statCard");
        auto *cl = new QVBoxLayout(card);
        cl->setContentsMargins(14, 10, 14, 12);
        cl->setSpacing(6);
        lbl->setParent(card);
        lbl->setStyleSheet("font-size: 13px; font-weight: bold; background: transparent;");
        bar->setParent(card);
        bar->setRange(0, 100);
        bar->setTextVisible(false);
        cl->addWidget(lbl);
        cl->addWidget(bar);
        return card;
    };
    cards->addWidget(makeStatCard(m_cpuLbl, m_cpuBar));
    cards->addWidget(makeStatCard(m_ramLbl, m_ramBar));
    root->addLayout(cards);

    // Process table
    m_table->setHorizontalHeaderLabels({"Naam", "PID", "Status", "Geheugen"});
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    root->addWidget(m_table, 1);

    // Bottom actions
    auto *bot = new QHBoxLayout;
    auto *refBtn = new QPushButton("Vernieuwen", this);
    refBtn->setObjectName("refBtn");
    auto *endBtn = new QPushButton("Taak beëindigen", this);
    endBtn->setObjectName("endBtn");
    bot->addWidget(refBtn);
    bot->addStretch();
    bot->addWidget(endBtn);
    root->addLayout(bot);

    connect(refBtn, &QPushButton::clicked, this, &TaskManager::refresh);
    connect(endBtn, &QPushButton::clicked, this, &TaskManager::endSelectedTask);
    connect(m_timer, &QTimer::timeout, this, &TaskManager::refresh);
    m_timer->start(2000);
    refresh();
}

void TaskManager::refresh()
{
    // 1. CPU usage from /proc/stat
    QFile sf("/proc/stat");
    if (sf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString line = QTextStream(&sf).readLine();
        const auto parts = line.simplified().split(' ');
        if (parts.size() >= 5 && parts[0] == "cpu") {
            quint64 total = 0;
            for (int i = 1; i < parts.size(); ++i) total += parts[i].toULongLong();
            const quint64 idle = parts[4].toULongLong();
            if (m_prevTotal > 0 && total > m_prevTotal) {
                const double pct = 100.0 * (1.0 - double(idle - m_prevIdle) / double(total - m_prevTotal));
                const int ipct = qBound(0, int(pct + 0.5), 100);
                m_cpuLbl->setText(QString("CPU: %1%").arg(ipct));
                m_cpuBar->setValue(ipct);
            }
            m_prevTotal = total;
            m_prevIdle = idle;
        }
    }

    // 2. RAM usage from /proc/meminfo
    QFile mf("/proc/meminfo");
    if (mf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        double memTotalKb = 0, memAvailKb = 0;
        const QString content = QString::fromUtf8(mf.readAll());
        for (const QString &line : content.split('\n')) {
            if (line.startsWith("MemTotal:")) memTotalKb = line.simplified().split(' ')[1].toDouble();
            else if (line.startsWith("MemAvailable:")) memAvailKb = line.simplified().split(' ')[1].toDouble();
        }
        if (memTotalKb > 0) {
            const double usedGb = (memTotalKb - memAvailKb) / (1024.0 * 1024.0);
            const double totGb = memTotalKb / (1024.0 * 1024.0);
            const int pct = qBound(0, int(100.0 * usedGb / totGb), 100);
            m_ramLbl->setText(QString("Geheugen: %1 / %2 GB (%3%)").arg(usedGb, 0, 'f', 1).arg(totGb, 0, 'f', 1).arg(pct));
            m_ramBar->setValue(pct);
        }
    }

    // 3. Top 40 processes by RAM
    int selectedPid = -1;
    if (m_table->currentRow() >= 0 && m_table->item(m_table->currentRow(), 1))
        selectedPid = m_table->item(m_table->currentRow(), 1)->text().toInt();

    const auto procs = readProcesses();
    const int n = qMin(40, procs.size());
    m_table->setRowCount(n);
    int restoreRow = -1;
    for (int i = 0; i < n; ++i) {
        const auto &p = procs[i];
        m_table->setItem(i, 0, new QTableWidgetItem(p.name));
        m_table->setItem(i, 1, new QTableWidgetItem(QString::number(p.pid)));
        m_table->setItem(i, 2, new QTableWidgetItem(p.state.left(12)));
        m_table->setItem(i, 3, new QTableWidgetItem(QString("%1 MB").arg(p.memMb, 0, 'f', 1)));
        if (p.pid == selectedPid)
            restoreRow = i;
    }
    if (restoreRow >= 0)
        m_table->selectRow(restoreRow);
}

void TaskManager::endSelectedTask()
{
    const int row = m_table->currentRow();
    if (row < 0) return;
    const QString name = m_table->item(row, 0)->text();
    const int pid = m_table->item(row, 1)->text().toInt();
    if (QMessageBox::question(this, "Taak beëindigen",
            QString("Weet je zeker dat je '%1' (PID %2) wilt afsluiten?").arg(name).arg(pid))
        == QMessageBox::Yes) {
        ::kill(pid, SIGTERM);
        QTimer::singleShot(400, this, &TaskManager::refresh);
    }
}
