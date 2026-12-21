#include "recoverynetwork.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUuid>
#include <algorithm>

namespace RecoveryNetwork {

// ============================================================================
// Section 12: Updates, Back-up & Herstel
// ============================================================================
QString generateWinReGrubEntry(const QString &kernelPath, const QString &initrdPath)
{
    static const QRegularExpression pathRe(QStringLiteral("^/[A-Za-z0-9_./+-]+$"));
    if (!pathRe.match(kernelPath).hasMatch() || !pathRe.match(initrdPath).hasMatch())
        return {};

    // Read the running kernel's root= parameter when available; never emit invalid root=UUID=auto.
    QString rootArg = QStringLiteral("root=LABEL=ARENTO_ROOT");
    QFile cmdline(QStringLiteral("/proc/cmdline"));
    if (cmdline.open(QIODevice::ReadOnly)) {
        static const QRegularExpression rootRe(QStringLiteral("(?:^|\\s)(root=[A-Za-z0-9_=:/.-]+)(?:\\s|$)"));
        const auto m = rootRe.match(QString::fromUtf8(cmdline.readAll()));
        if (m.hasMatch())
            rootArg = m.captured(1);
    }
    return QString("menuentry 'Arento Herstelmodus (WinRE / GRUB-Btrfs)' {\n"
                   "  linux %1 %2 ro systemd.unit=rescue.target arento.recovery=1\n"
                   "  initrd %3\n}\n").arg(kernelPath, rootArg, initrdPath);
}

QStringList buildAtomicUpgradeCommand(const QString &imageRef)
{
    const QString ref = imageRef.trimmed();
    if (ref.isEmpty())
        return {"pkexec", "bootc", "upgrade", "--apply"};
    return {"pkexec", "bootc", "switch", "--apply", ref};
}

bool isWithinActiveHours(int currentHour, int startHour, int endHour)
{
    if (startHour <= endHour)
        return currentHour >= startHour && currentHour < endHour;
    return currentHour >= startHour || currentHour < endHour;
}

// "firefox-esr:amd64 (128.4.0, 128.5.0), libfoo1:amd64 (1.2, automatic)"
static QStringList aptPackages(const QString &value, bool upgrade)
{
    static const QRegularExpression package(QStringLiteral("([^\\s,()]+) \\(([^)]*)\\)"));
    QStringList out;
    for (auto it = package.globalMatch(value); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        // An upgrade lists the old and the new version, everything else the version first
        const QString version = m.captured(2).section(',', upgrade ? 1 : 0, upgrade ? 1 : 0).trimmed();
        out << (m.captured(1).section(':', 0, 0) + ' ' + version).trimmed();
    }
    return out;
}

QList<AptHistoryEntry> parseAptHistory(const QString &log)
{
    QList<AptHistoryEntry> out;
    for (const QString &line : log.split('\n')) {
        const QString key = line.section(':', 0, 0);
        const QString value = line.section(':', 1).trimmed();
        if (key == QLatin1String("Start-Date")) {
            AptHistoryEntry e;
            e.when = QDateTime::fromString(value.simplified(), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
            out << e;
        } else if (out.isEmpty()) {
            continue; // the log was cut off in the middle of a run
        } else if (key == QLatin1String("Upgrade")) {
            out.last().upgraded += aptPackages(value, true);
        } else if (key == QLatin1String("Install") || key == QLatin1String("Reinstall")) {
            out.last().installed += aptPackages(value, false);
        } else if (key == QLatin1String("Remove") || key == QLatin1String("Purge")) {
            out.last().removed += aptPackages(value, false);
        } else if (key == QLatin1String("Error")) {
            out.last().failed = true;
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const AptHistoryEntry &a, const AptHistoryEntry &b) { return a.when > b.when; });
    return out;
}

QStringList buildResticBackupCommand(const QString &repoUrl, const QString &sourceDir)
{
    return {"restic", "-r", repoUrl, "backup", sourceDir, "--tag", "arento-file-history"};
}

QStringList buildFactoryResetVerifyCommand()
{
    return {"pkexec", "sh", "-c",
            "pkgs=$(debsums -c 2>/dev/null | while IFS= read -r f; do dpkg -S -- \"$f\" 2>/dev/null; done "
            "| grep -v '^diversion ' | cut -d: -f1 | tr ', ' '\\n' | sort -u); "
            "[ -n \"$pkgs\" ] && DEBIAN_FRONTEND=noninteractive apt-get install --reinstall -y -- $pkgs"};
}

QByteArray exportCloudSettingsBundleJson(const QMap<QString, QString> &settingsMap)
{
    QJsonObject o;
    for (auto it = settingsMap.cbegin(); it != settingsMap.cend(); ++it)
        o.insert(it.key(), it.value());
    return QJsonDocument(o).toJson(QJsonDocument::Indented);
}

QMap<QString, QString> importCloudSettingsBundleJson(const QByteArray &json)
{
    QMap<QString, QString> out;
    const auto doc = QJsonDocument::fromJson(json);
    if (!doc.isObject()) return out;
    const auto o = doc.object();
    for (auto it = o.begin(); it != o.end(); ++it)
        out.insert(it.key(), it.value().toString());
    return out;
}

// ============================================================================
// Section 13: Netwerk (Consument & Zakelijk)
// ============================================================================
WifiChannelInfo classifyWifiFrequency(int freqMhz, bool mloCapable)
{
    WifiChannelInfo info;
    info.frequencyMhz = freqMhz;
    info.mloActive = mloCapable && freqMhz >= 5955;
    if (freqMhz >= 5955) {
        info.generation = mloCapable ? "Wi-Fi 7 (MLO 6 GHz)" : "Wi-Fi 6E (6 GHz)";
        info.channel = (freqMhz - 5950) / 5;
    } else if (freqMhz >= 5180) {
        info.generation = "Wi-Fi 6 (5 GHz)";
        info.channel = (freqMhz - 5000) / 5;
    } else {
        info.generation = "Wi-Fi (2.4 GHz)";
        info.channel = (freqMhz >= 2412) ? ((freqMhz - 2407) / 5) : 1;
    }
    return info;
}

namespace {
QString stripIniLine(QString s)
{
    s.remove(QRegularExpression(QStringLiteral("[\\r\\n\\x00]")));
    return s.trimmed();
}
QString escapeJsString(QString s)
{
    s.remove(QRegularExpression(QStringLiteral("[\\r\\n\\x00]")));
    s.replace('\\', "\\\\").replace('"', "\\\"");
    return s;
}
} // namespace

QString generateEnterpriseNmProfile(const EnterpriseWifiConfig &cfg)
{
    const QString ssid = stripIniLine(cfg.ssid);
    const QString eap = stripIniLine(cfg.eapMethod).toLower();
    const QString ident = stripIniLine(cfg.identity);
    const QString ca = stripIniLine(cfg.caCertPath);
    const QString uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString out = QString("[connection]\nid=%1\nuuid=%2\ntype=wifi\n\n"
                          "[wifi]\nssid=%1\nmode=infrastructure\n\n"
                          "[wifi-security]\nkey-mgmt=wpa-eap\n\n"
                          "[802-1x]\neap=%3;\nidentity=%4\nca-cert=%5\n")
        .arg(ssid, uuid, eap, ident, ca);
    if (eap != QLatin1String("tls"))
        out += QStringLiteral("phase2-auth=mschapv2\n");
    return out;
}

QStringList supportedVpnProtocols()
{
    return {"WireGuard", "OpenVPN", "IKEv2/IPsec", "L2TP", "OpenConnect", "Tailscale", "ZeroTier"};
}

QStringList buildVpnConnectCommand(const QString &protocol, const QString &profileOrServer, bool splitTunnel)
{
    const QString p = protocol.toLower();
    if (p == "tailscale")
        return splitTunnel ? QStringList{"tailscale", "up", "--accept-routes"} : QStringList{"tailscale", "up", "--exit-node=" + profileOrServer};
    if (p == "zerotier")
        return {"pkexec", "zerotier-cli", "join", profileOrServer};
    if (p == "openconnect")
        return {"pkexec", "openconnect", "--background", profileOrServer};
    return {"nmcli", "connection", "up", profileOrServer};
}

bool isMobileDataCapExceeded(const MobileBroadbandConfig &cfg)
{
    return cfg.monthlyCapMb > 0 && cfg.usedMb >= cfg.monthlyCapMb;
}

QString generatePacProxyScript(const QString &proxyHost, int port, const QStringList &directDomains)
{
    const int safePort = qBound(1, port, 65535);
    const QString safeHost = escapeJsString(proxyHost.trimmed());
    QString script = "function FindProxyForURL(url, host) {\n";
    for (const QString &d : directDomains)
        script += QString("  if (shExpMatch(host, \"%1\")) return \"DIRECT\";\n").arg(escapeJsString(d.trimmed()));
    script += QString("  return \"PROXY %1:%2; DIRECT\";\n}\n").arg(safeHost).arg(safePort);
    return script;
}

QString generateMacRandomizationConfig(const QString &ssid, bool randomPerConnection)
{
    const QString safeSsid = stripIniLine(ssid);
    const QString uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return QString("[connection]\nid=%1\nuuid=%2\n[wifi]\ncloned-mac-address=%3\n")
        .arg(safeSsid, uuid, randomPerConnection ? "random" : "stable");
}

QList<MdnsServiceEntry> parseAvahiBrowseOutput(const QString &avahiOutput)
{
    QList<MdnsServiceEntry> out;
    for (const QString &ln : avahiOutput.split('\n', Qt::SkipEmptyParts)) {
        // avahi-browse -ptr format: =;eth0;IPv4;NAS;_smb._tcp;local;nas.local;192.168.1.20;445;""
        if (!ln.startsWith("=;")) continue;
        const QStringList cols = ln.split(';');
        if (cols.size() >= 9) {
            out << MdnsServiceEntry{cols[4], cols[3], cols[6], cols[8].toInt()};
        }
    }
    return out;
}

} // namespace RecoveryNetwork
