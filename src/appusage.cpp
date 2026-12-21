#include "appusage.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>

namespace AppUsage {

SocketTable parseSsSockets(const QString &output)
{
    // Without -O the details of a socket follow on an indented line of their own
    QStringList sockets;
    for (const QString &line : output.split('\n', Qt::SkipEmptyParts)) {
        if (line.at(0).isSpace() && !sockets.isEmpty())
            sockets.last() += line;
        else
            sockets << line;
    }

    static const QRegularExpression pidRe(QStringLiteral("\\bpid=(\\d+)"));
    static const QRegularExpression sentRe(QStringLiteral("\\bbytes_sent:(\\d+)"));
    static const QRegularExpression ackedRe(QStringLiteral("\\bbytes_acked:(\\d+)"));
    static const QRegularExpression receivedRe(QStringLiteral("\\bbytes_received:(\\d+)"));
    const auto number = [](const QRegularExpression &re, const QString &text) {
        return re.match(text).captured(1).toULongLong(); // 0 when absent
    };

    SocketTable table;
    for (const QString &socket : std::as_const(sockets)) {
        // State Recv-Q Send-Q Local:Port Peer:Port users:((...)) details
        const QStringList cols = socket.simplified().split(' ');
        if (cols.size() < 6)
            continue;
        const QString &peer = cols.at(4);
        if (peer.startsWith(QLatin1String("127.")) || peer.startsWith(QLatin1String("[::1]"))
            || peer.startsWith(QLatin1String("[::ffff:127.")))
            continue;
        SocketUsage usage;
        usage.pid = int(number(pidRe, socket));
        if (usage.pid <= 0)
            continue;
        quint64 sent = number(sentRe, socket);
        if (sent == 0)
            sent = number(ackedRe, socket); // older kernels
        usage.bytes = sent + number(receivedRe, socket);
        table.insert(cols.at(3) + '|' + peer, usage);
    }
    return table;
}

QHash<int, quint64> bytesPerProcess(const SocketTable &before, const SocketTable &now)
{
    QHash<int, quint64> result;
    for (auto it = now.cbegin(); it != now.cend(); ++it) {
        const quint64 old = before.value(it.key()).bytes;
        // Fewer bytes than before: the same addresses are in use by a new connection
        result[it.value().pid] += it.value().bytes >= old ? it.value().bytes - old : it.value().bytes;
    }
    return result;
}

QString formatCpuTime(quint64 ticks, long ticksPerSecond)
{
    const quint64 secs = ticksPerSecond > 0 ? ticks / quint64(ticksPerSecond) : 0;
    return QString("%1:%2:%3").arg(secs / 3600).arg((secs / 60) % 60, 2, 10, QChar('0')).arg(secs % 60, 2, 10, QChar('0'));
}

void History::add(const QList<ProcessUsage> &processes, const QSet<QString> &alive)
{
    for (auto it = m_counted.begin(); it != m_counted.end();) {
        if (alive.contains(it.key()))
            ++it;
        else
            it = m_counted.erase(it);
    }
    for (const ProcessUsage &p : processes) {
        if (p.app.isEmpty() || p.key.isEmpty())
            continue;
        const quint64 counted = m_counted.value(p.key);
        AppTotal &total = m_apps[p.app];
        total.app = p.app;
        total.cpuTicks += p.cpuTicks > counted ? p.cpuTicks - counted : 0;
        total.netBytes += p.netBytes;
        m_counted.insert(p.key, qMax(counted, p.cpuTicks));
    }
}

void History::clear(const QDateTime &now)
{
    m_apps.clear();
    m_since = now;
}

QList<AppTotal> History::totals() const
{
    QList<AppTotal> list = m_apps.values();
    std::sort(list.begin(), list.end(), [](const AppTotal &a, const AppTotal &b) {
        if (a.cpuTicks != b.cpuTicks) return a.cpuTicks > b.cpuTicks;
        return a.app.localeAwareCompare(b.app) < 0;
    });
    return list;
}

QByteArray History::toJson(const QString &bootId) const
{
    QJsonObject apps;
    for (const AppTotal &t : m_apps)
        apps.insert(t.app, QJsonObject{{"cpu", double(t.cpuTicks)}, {"net", double(t.netBytes)}});
    QJsonObject counted;
    for (auto it = m_counted.cbegin(); it != m_counted.cend(); ++it)
        counted.insert(it.key(), double(it.value()));
    return QJsonDocument(QJsonObject{{"since", m_since.toString(Qt::ISODate)},
                                     {"boot", bootId},
                                     {"apps", apps},
                                     {"counted", counted}}).toJson(QJsonDocument::Compact);
}

History History::fromJson(const QByteArray &json, const QString &bootId, const QDateTime &now)
{
    const auto number = [](const QJsonValue &v) { return quint64(qMax(0.0, v.toDouble())); };
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    History h;
    h.m_since = QDateTime::fromString(root.value("since").toString(), Qt::ISODate);
    if (!h.m_since.isValid())
        h.m_since = now;
    const QJsonObject apps = root.value("apps").toObject();
    for (auto it = apps.constBegin(); it != apps.constEnd(); ++it) {
        const QJsonObject o = it.value().toObject();
        h.m_apps.insert(it.key(), {it.key(), number(o.value("cpu")), number(o.value("net"))});
    }
    if (!bootId.isEmpty() && root.value("boot").toString() == bootId) {
        const QJsonObject counted = root.value("counted").toObject();
        for (auto it = counted.constBegin(); it != counted.constEnd(); ++it)
            h.m_counted.insert(it.key(), number(it.value()));
    }
    return h;
}

} // namespace AppUsage
