#include "powersecurity.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSaveFile>
#include <QSettings>
#include <QUuid>
#include <QtMath>

namespace PowerSecurity {

// ============================================================================
// Section 10: Energiebeheer & Thermiek
// ============================================================================
void savePowerTimersConfig(const PowerTimersConfig &cfg)
{
    QSettings s("Arento", "ArentoOS");
    s.setValue("power/sleepMode", cfg.sleepMode);
    s.setValue("power/screenOffBat", cfg.screenOffBatteryMin);
    s.setValue("power/screenOffAc", cfg.screenOffAcMin);
    s.setValue("power/sleepBat", cfg.sleepBatteryMin);
    s.setValue("power/sleepAc", cfg.sleepAcMin);
}

PowerTimersConfig loadPowerTimersConfig()
{
    QSettings s("Arento", "ArentoOS");
    PowerTimersConfig c;
    c.sleepMode = s.value("power/sleepMode", "s2idle").toString();
    c.screenOffBatteryMin = s.value("power/screenOffBat", 5).toInt();
    c.screenOffAcMin = s.value("power/screenOffAc", 15).toInt();
    c.sleepBatteryMin = s.value("power/sleepBat", 15).toInt();
    c.sleepAcMin = s.value("power/sleepAc", 30).toInt();
    return c;
}

QString generateBtrfsHibernateGrubParams(const QString &resumeUuid, qint64 swapResumeOffset)
{
    return QString("resume=UUID=%1 resume_offset=%2").arg(resumeUuid).arg(swapResumeOffset);
}

BatteryHealthInfo computeBatteryHealth(qint64 energyFull, qint64 energyFullDesign, int cycles,
                                       double powerWatts, qint64 energyNow, bool charging)
{
    BatteryHealthInfo info;
    info.healthPercent = (energyFullDesign > 0) ? qBound(0.0, (100.0 * energyFull) / energyFullDesign, 100.0) : 100.0;
    info.cycleCount = qMax(0, cycles);
    info.powerWatts = qMax(0.0, powerWatts);
    info.charging = charging;
    if (powerWatts > 0.2) {
        // energyNow / energyFull in microWatt-hours (uWh) -> convert to Wh
        const double nowWh = energyNow / 1e6;
        const double fullWh = energyFull / 1e6;
        const double hours = charging ? qMax(0.0, (fullWh - nowWh) / powerWatts) : (nowWh / powerWatts);
        info.estimatedRemainingMinutes = qRound(hours * 60.0);
    }
    return info;
}

QString formatBatteryEtaTooltip(const BatteryHealthInfo &info)
{
    const int h = info.estimatedRemainingMinutes / 60;
    const int m = info.estimatedRemainingMinutes % 60;
    return QString("%1: %2u %3m • Gezondheid: %4% (%5 cycli) • %6 W")
        .arg(info.charging ? "Volledig opgeladen over" : "Resterende accutijd")
        .arg(h).arg(m)
        .arg(info.healthPercent, 0, 'f', 0)
        .arg(info.cycleCount)
        .arg(info.powerWatts, 0, 'f', 1);
}

QStringList knownChargeLimitSysfsPaths()
{
    return {
        "/sys/class/power_supply/BAT0/charge_control_end_threshold",
        "/sys/class/power_supply/BAT1/charge_control_end_threshold",
        "/sys/bus/platform/drivers/ideapad_acpi/VPC2004:00/conservation_mode"
    };
}

void setHardwareChargeLimit(int maxPercent)
{
    const int p = qBound(50, maxPercent, 100);
    QSettings s("Arento", "ArentoOS");
    s.setValue("power/hwChargeLimit", p);
    s.setValue("power/chargeLimit80", p <= 80);
}

int hardwareChargeLimit()
{
    QSettings s("Arento", "ArentoOS");
    if (s.contains("power/hwChargeLimit"))
        return qBound(50, s.value("power/hwChargeLimit", 80).toInt(), 100);
    if (s.contains("power/chargeLimit80"))
        return s.value("power/chargeLimit80", false).toBool() ? 80 : 100;
    if (s.contains("power/battery80"))
        return s.value("power/battery80", false).toBool() ? 80 : 100;
    return 80;
}

QStringList buildWakeOnLanCommand(const QString &iface, bool enable)
{
    return {"pkexec", "ethtool", "-s", iface, "wol", enable ? "g" : "d"};
}

void setWakeOnUsbEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("power/wakeOnUsb", enabled);
}

bool isWakeOnUsbEnabled()
{
    return QSettings("Arento", "ArentoOS").value("power/wakeOnUsb", true).toBool();
}

bool isThermalOverheating(int cpuTempC, int thresholdC)
{
    return cpuTempC >= thresholdC;
}

// ============================================================================
// Section 11: Beveiliging, Privacy & Identiteit
// ============================================================================
static QString defaultQuarantineDir()
{
    return QDir::homePath() + "/.local/share/arento-quarantine";
}

static bool moveFileSafe(const QString &src, const QString &dst)
{
    if (QFile::rename(src, dst))
        return true;
    // Cross-filesystem (EXDEV) fallback: copy then unlink source
    if (!QFile::copy(src, dst))
        return false;
    if (!QFile::remove(src)) {
        QFile::remove(dst);
        return false;
    }
    return true;
}

static QMap<QString, int> &quarantineOrigPerms()
{
    static QMap<QString, int> perms;
    return perms;
}

static QString &quarantineMetaPath()
{
    static QString path = defaultQuarantineDir() + "/metadata.json";
    return path;
}

static void saveQuarantineMetadata(const QList<QuarantineEntry> &store)
{
    const QString metaPath = quarantineMetaPath();
    QDir().mkpath(QFileInfo(metaPath).absolutePath());
    QJsonArray arr;
    for (const auto &e : store) {
        QJsonObject o;
        o["id"] = e.id;
        o["originalPath"] = e.originalPath;
        o["quarantinedPath"] = e.quarantinedPath;
        o["threatName"] = e.threatName;
        o["detectedAt"] = e.detectedAt.toString(Qt::ISODate);
        if (quarantineOrigPerms().contains(e.id))
            o["origPerms"] = quarantineOrigPerms().value(e.id);
        arr.append(o);
    }
    QSaveFile sf(metaPath);
    if (sf.open(QIODevice::WriteOnly)) {
        sf.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        if (sf.commit())
            QFile::setPermissions(metaPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
}

static QList<QuarantineEntry> &quarantineStore()
{
    static QList<QuarantineEntry> store;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        QFile f(quarantineMetaPath());
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonArray arr = QJsonDocument::fromJson(f.readAll()).array();
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                QuarantineEntry e;
                e.id = o["id"].toString();
                e.originalPath = o["originalPath"].toString();
                e.quarantinedPath = o["quarantinedPath"].toString();
                e.threatName = o["threatName"].toString();
                e.detectedAt = QDateTime::fromString(o["detectedAt"].toString(), Qt::ISODate);
                if (!e.id.isEmpty() && QFileInfo::exists(e.quarantinedPath)) {
                    store.append(e);
                    if (o.contains("origPerms"))
                        quarantineOrigPerms().insert(e.id, o["origPerms"].toInt());
                }
            }
        }
    }
    return store;
}

bool QuarantineManager::quarantineFile(const QString &filePath, const QString &threatName, const QString &quarantineDir)
{
    const QFileInfo fi(filePath);
    // Refuse symlinks so quarantine cannot merely move a link while leaving the target intact
    if (fi.isSymLink() || !fi.exists() || !fi.isFile()) return false;
    const QFileDevice::Permissions origPerms = QFile::permissions(filePath);
    const QString qDir = quarantineDir.isEmpty() ? defaultQuarantineDir() : quarantineDir;
    QDir().mkpath(qDir);
    quarantineMetaPath() = QDir(qDir).filePath("metadata.json");
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString dst = QDir(qDir).filePath(id + "_" + fi.fileName() + ".quarantine");
    if (!moveFileSafe(filePath, dst)) return false;
    QFile::setPermissions(dst, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    quarantineOrigPerms().insert(id, static_cast<int>(origPerms));
    quarantineStore().append({id, filePath, dst, threatName, QDateTime::currentDateTime()});
    saveQuarantineMetadata(quarantineStore());
    return true;
}

bool QuarantineManager::restoreFile(const QString &id)
{
    auto &st = quarantineStore();
    for (int i = 0; i < st.size(); ++i) {
        if (st[i].id == id) {
            if (moveFileSafe(st[i].quarantinedPath, st[i].originalPath)) {
                if (quarantineOrigPerms().contains(id)) {
                    QFile::setPermissions(st[i].originalPath,
                        static_cast<QFileDevice::Permissions>(quarantineOrigPerms().take(id)));
                }
                st.removeAt(i);
                saveQuarantineMetadata(st);
                return true;
            }
            return false;
        }
    }
    return false;
}

bool QuarantineManager::deletePermanently(const QString &id)
{
    auto &st = quarantineStore();
    for (int i = 0; i < st.size(); ++i) {
        if (st[i].id == id) {
            if (QFileInfo::exists(st[i].quarantinedPath) && !QFile::remove(st[i].quarantinedPath))
                return false;
            quarantineOrigPerms().remove(id);
            st.removeAt(i);
            saveQuarantineMetadata(st);
            return true;
        }
    }
    return false;
}

QList<QuarantineEntry> QuarantineManager::entries() { return quarantineStore(); }
void QuarantineManager::clearForTests() { quarantineStore().clear(); quarantineOrigPerms().clear(); }

SmartScreenVerdict evaluateSmartScreen(const QString &filePath, const QString &originUrl)
{
    SmartScreenVerdict v;
    v.originUrl = originUrl;
    const QFileInfo fi(filePath);
    QFile f(filePath);
    if (f.open(QIODevice::ReadOnly)) {
        QCryptographicHash h(QCryptographicHash::Sha256);
        h.addData(&f);
        v.sha256Hex = QString::fromLatin1(h.result().toHex());
    }
    const QString ext = fi.suffix().toLower();
    static const QStringList risky = {"appimage", "sh", "desktop", "exe", "msi"};
    if (risky.contains(ext) && !originUrl.isEmpty()) {
        v.trusted = false;
        v.warningReason = QString("Niet-vertrouwd uitvoerbaar bestand (.%1) gedownload van %2").arg(ext, originUrl);
    }
    return v;
}

QString networkZoneName(NetworkZone z)
{
    if (z == NetworkZone::Home) return "home";
    if (z == NetworkZone::Work) return "work";
    return "public";
}

QStringList buildFirewalldZoneCommand(const QString &iface, NetworkZone zone)
{
    return {"pkexec", "sh", "-c",
            "firewall-cmd --zone=\"$1\" --change-interface=\"$2\" --permanent && firewall-cmd --reload",
            "--", networkZoneName(zone), iface};
}

void setAppFirewallRule(const QString &appId, NetworkZone zone, bool allowOutbound)
{
    QSettings s("Arento", "ArentoOS");
    QVariantMap m = s.value("security/firewallRulesMap").toMap();
    m.insert(appId + "|" + networkZoneName(zone), allowOutbound);
    s.setValue("security/firewallRulesMap", m);
}

bool isAppFirewallAllowed(const QString &appId, NetworkZone zone)
{
    QSettings s("Arento", "ArentoOS");
    const QVariantMap m = s.value("security/firewallRulesMap").toMap();
    return m.value(appId + "|" + networkZoneName(zone), true).toBool();
}

QStringList buildPersonalDataEncryptionCommand(const QString &username)
{
    // `homectl update` does not accept --storage=fscrypt; `homectl create` configures fscrypt storage.
    return {"pkexec", "homectl", "create", "--storage=fscrypt", "--", username};
}

QStringList supportedExternalPasskeyManagers()
{
    return {"KeePassXC (FIDO2/WebAuthn)", "Bitwarden Desktop", "Arento Sleutelhanger (libfido2)"};
}

QStringList buildKeyringSearchCommand(const QString &query)
{
    return {"secret-tool", "search", "--all", "label", query};
}

QString generateUsbGuardLockPolicy()
{
    // Valid USBGuard rule syntax: newly attached mass-storage (08) and HID (03: keyboards,
    // mice, BadUSB) interfaces are rejected while the screen is locked.
    return "# Arento OS USBGuard Lock-Screen Policy (block new USB storage / BadUSB while locked)\n"
           "reject with-interface one-of { 08:*:* 03:*:* }\n";
}

QString generateMalcontentDnsFilterConfig(const QString &familyDns)
{
    return QString("[Resolve]\nDNS=%1\nDNSOverTLS=opportunistic\n").arg(familyDns);
}

QStringList buildTpmPcr7ResealCommand(const QString &luksDev)
{
    return {"pkexec", "systemd-cryptenroll", "--wipe-slot=tpm2", "--tpm2-device=auto", "--tpm2-pcrs=7", luksDev};
}

QString generateArentoAppArmorProfile(const QString &binaryPath)
{
    return QString("#include <tunables/global>\nprofile %1 flags=(attach_disconnected) {\n"
                   "  #include <abstractions/base>\n"
                   "  #include <abstractions/X>\n"
                   "  #include <abstractions/wayland>\n"
                   "  #include <abstractions/dbus-session-strict>\n"
                   "  #include <abstractions/fonts>\n"
                   "  %1 mr,\n"
                   "  /home/*/.config/Arento/** rw,\n"
                   "  /home/*/.cache/arento/** rw,\n"
                   "  deny /etc/shadow r,\n"
                   "}\n")
        .arg(binaryPath);
}

static QList<PrivacyAuditEvent> &auditLogStore()
{
    static QList<PrivacyAuditEvent> log;
    return log;
}

void PrivacyAuditLog::record(const QString &appName, const QString &resource)
{
    auditLogStore().append({QDateTime::currentDateTime(), appName, resource});
}

QList<PrivacyAuditEvent> PrivacyAuditLog::eventsForDate(const QDate &date)
{
    QList<PrivacyAuditEvent> out;
    for (const auto &ev : auditLogStore()) {
        if (ev.timestamp.date() == date) out << ev;
    }
    return out;
}

void PrivacyAuditLog::clearForTests() { auditLogStore().clear(); }

} // namespace PowerSecurity
