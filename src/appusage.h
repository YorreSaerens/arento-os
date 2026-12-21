#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

// Per-app usage for Taakbeheer: TCP traffic per process and the App-geschiedenis totals.
// Only real measurements: CPU ticks come from /proc/PID/stat and traffic from the kernel's own
// TCP socket counters (`ss -tinp`). UDP/QUIC has no per-process counter and is not included.
namespace AppUsage {

struct SocketUsage {
    int pid = 0;
    quint64 bytes = 0; // sent + received since the connection was opened
};
using SocketTable = QHash<QString, SocketUsage>; // key: "local|peer"

// Output of `ss -H -t -i -n -p`, with or without -O. Loopback connections and sockets
// without a visible owner are left out.
SocketTable parseSsSockets(const QString &output);

// Bytes moved per process between two tables; a new connection counts from its start
QHash<int, quint64> bytesPerProcess(const SocketTable &before, const SocketTable &now);

// "0:01:05"
QString formatCpuTime(quint64 ticks, long ticksPerSecond);

struct ProcessUsage {
    QString key; // "pid:starttime": a reused PID is another process
    QString app;
    quint64 cpuTicks = 0; // since the process started
    quint64 netBytes = 0; // since the previous sample
};

struct AppTotal {
    QString app;
    quint64 cpuTicks = 0;
    quint64 netBytes = 0;
};

class History
{
public:
    // alive: keys of all running processes; what is known about the others is forgotten
    void add(const QList<ProcessUsage> &processes, const QSet<QString> &alive);
    // Totals start at zero; CPU time that was already counted is not counted again
    void clear(const QDateTime &now);
    QList<AppTotal> totals() const; // most CPU time first
    QDateTime since() const { return m_since; }

    QByteArray toJson(const QString &bootId) const;
    // Process keys only mean something within one boot: they are dropped after a restart
    static History fromJson(const QByteArray &json, const QString &bootId, const QDateTime &now);

private:
    QHash<QString, AppTotal> m_apps;
    QHash<QString, quint64> m_counted; // process key -> CPU ticks already in the totals
    QDateTime m_since;
};

} // namespace AppUsage
