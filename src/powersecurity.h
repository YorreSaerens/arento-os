#pragma once
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace PowerSecurity {

// ============================================================================
// Section 10: Energiebeheer & Thermiek
// ============================================================================
struct PowerTimersConfig {
    QString sleepMode = "s2idle"; // "s2idle" (Modern Standby) or "deep" (S3)
    int screenOffBatteryMin = 5;
    int screenOffAcMin = 15;
    int sleepBatteryMin = 15;
    int sleepAcMin = 30;
};

struct BatteryHealthInfo {
    double healthPercent = 100.0;
    int cycleCount = 0;
    double powerWatts = 0.0;
    int estimatedRemainingMinutes = 0;
    bool charging = false;
};

struct AppPowerUsage {
    QString appName;
    double percent24h = 0.0;
    double percent7d = 0.0;
};

void savePowerTimersConfig(const PowerTimersConfig &cfg);
PowerTimersConfig loadPowerTimersConfig();
QString generateBtrfsHibernateGrubParams(const QString &resumeUuid, qint64 swapResumeOffset);
BatteryHealthInfo computeBatteryHealth(qint64 energyFull, qint64 energyFullDesign, int cycles, double powerWatts, qint64 energyNow, bool charging);
QString formatBatteryEtaTooltip(const BatteryHealthInfo &info);
QStringList knownChargeLimitSysfsPaths();
void setHardwareChargeLimit(int maxPercent); // e.g. 80%
int hardwareChargeLimit();
QStringList buildWakeOnLanCommand(const QString &iface, bool enable);
void setWakeOnUsbEnabled(bool enabled);
bool isWakeOnUsbEnabled();
bool isThermalOverheating(int cpuTempC, int thresholdC = 92);

// ============================================================================
// Section 11: Beveiliging, Privacy & Identiteit
// ============================================================================
struct QuarantineEntry {
    QString id;
    QString originalPath;
    QString quarantinedPath;
    QString threatName;
    QDateTime detectedAt;
};

class QuarantineManager {
public:
    static bool quarantineFile(const QString &filePath, const QString &threatName, const QString &quarantineDir = QString());
    static bool restoreFile(const QString &id);
    static bool deletePermanently(const QString &id);
    static QList<QuarantineEntry> entries(); // read from disk: scans run in other Arento processes too
    static QString quarantineDir();
    static void clearForTests();
};

struct DetectedThreat {
    QString path;
    QString name;
};
// "<path>: <name> FOUND" lines of clamscan
QList<DetectedThreat> parseClamscanThreats(const QString &output);

struct SmartScreenVerdict {
    bool trusted = true;
    QString sha256Hex;
    QString originUrl;
    QString warningReason;
};

SmartScreenVerdict evaluateSmartScreen(const QString &filePath, const QString &originUrl = QString());

enum class NetworkZone { Home = 0, Work = 1, Public = 2 };
QString networkZoneName(NetworkZone z);
QStringList buildFirewalldZoneCommand(const QString &iface, NetworkZone zone);
void setAppFirewallRule(const QString &appId, NetworkZone zone, bool allowOutbound);
bool isAppFirewallAllowed(const QString &appId, NetworkZone zone);

QStringList buildPersonalDataEncryptionCommand(const QString &username); // systemd-homed / fscrypt
QStringList supportedExternalPasskeyManagers();
QStringList buildKeyringSearchCommand(const QString &query);
QString generateUsbGuardLockPolicy();
QString generateMalcontentDnsFilterConfig(const QString &familyDns = "1.1.1.3");
QStringList buildTpmPcr7ResealCommand(const QString &luksDev);
QString generateArentoAppArmorProfile(const QString &binaryPath);

struct PrivacyAuditEvent {
    QDateTime timestamp;
    QString appName;
    QString resource; // "camera", "microphone", "location", "clipboard"
};

class PrivacyAuditLog {
public:
    static void record(const QString &appName, const QString &resource);
    static QList<PrivacyAuditEvent> eventsForDate(const QDate &date);
    static void clearForTests();
};

} // namespace PowerSecurity
