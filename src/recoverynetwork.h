#pragma once
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace RecoveryNetwork {

// ============================================================================
// Section 12: Updates, Back-up & Herstel
// ============================================================================
QString generateWinReGrubEntry(const QString &kernelPath, const QString &initrdPath);
QStringList buildAtomicUpgradeCommand(const QString &imageRef); // bootc / OSTree A/B rollback
bool isWithinActiveHours(int currentHour, int startHour = 8, int endHour = 22);
QStringList buildResticBackupCommand(const QString &repoUrl, const QString &sourceDir);
QStringList buildFactoryResetVerifyCommand(); // debsums + apt --reinstall

// One run of apt from /var/log/apt/history.log
struct AptHistoryEntry {
    QDateTime when;
    QStringList upgraded; // "firefox-esr 128.5.0"
    QStringList installed;
    QStringList removed;
    bool failed = false;
};
QList<AptHistoryEntry> parseAptHistory(const QString &log); // newest first

QByteArray exportCloudSettingsBundleJson(const QMap<QString, QString> &settingsMap);
QMap<QString, QString> importCloudSettingsBundleJson(const QByteArray &json);

// ============================================================================
// Section 13: Netwerk (Consument & Zakelijk)
// ============================================================================
struct WifiChannelInfo {
    QString generation; // "Wi-Fi 6E (6 GHz)", "Wi-Fi 7 (MLO 6 GHz)", "Wi-Fi 6 (5 GHz)", "Wi-Fi 5/4"
    int frequencyMhz = 0;
    int channel = 0;
    bool mloActive = false;
};

WifiChannelInfo classifyWifiFrequency(int freqMhz, bool mloCapable = false);

struct EnterpriseWifiConfig {
    QString ssid;
    QString eapMethod = "ttls"; // "ttls", "peap", "tls"
    QString identity;
    QString caCertPath;
};

QString generateEnterpriseNmProfile(const EnterpriseWifiConfig &cfg);
QStringList supportedVpnProtocols(); // WireGuard, OpenVPN, IKEv2/IPsec, L2TP, OpenConnect, Tailscale, ZeroTier
QStringList buildVpnConnectCommand(const QString &protocol, const QString &profileOrServer, bool splitTunnel);

struct MobileBroadbandConfig {
    QString apn;
    bool roamingAllowed = false;
    qint64 monthlyCapMb = 20480;
    qint64 usedMb = 0;
};

bool isMobileDataCapExceeded(const MobileBroadbandConfig &cfg);

struct NetworkDiagReport {
    bool gatewayOk = false;
    bool dnsOk = false;
    bool dhcpOk = false;
    bool captivePortalDetected = false;
};

QString generatePacProxyScript(const QString &proxyHost, int port, const QStringList &directDomains);
QString generateMacRandomizationConfig(const QString &ssid, bool randomPerConnection);

struct MdnsServiceEntry {
    QString serviceType; // _smb._tcp, _ipp._tcp, _workstation._tcp
    QString name;
    QString host;
    int port = 0;
};

QList<MdnsServiceEntry> parseAvahiBrowseOutput(const QString &avahiOutput);

} // namespace RecoveryNetwork
