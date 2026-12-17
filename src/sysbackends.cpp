#include "sysbackends.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <memory>
#include "asyncproc.h"
#include "security.h"
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QProcess>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QRandomGenerator>
#include <QTimer>
#include <optional>

namespace SysBackends {

// ============================================================================
// 1. BlueZ D-Bus (org.bluez + org.bluez.Battery1 + PIN confirmation)
// ============================================================================
using InterfaceMap = QMap<QString, QVariantMap>;
using ManagedObjectsMap = QMap<QDBusObjectPath, InterfaceMap>;

static QDBusMessage bluezObjectsCall()
{
    return QDBusMessage::createMethodCall(
        "org.bluez", "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
}

// Devices from the GetManagedObjects reply (a{oa{sa{sv}}})
static QList<BluetoothDevice> parseBluezObjects(const QDBusArgument &arg)
{
    QList<BluetoothDevice> out;
    arg.beginMap();
    while (!arg.atEnd()) {
        arg.beginMapEntry();
        QDBusObjectPath path;
        arg >> path;
        InterfaceMap ifaces;
        arg.beginMap();
        while (!arg.atEnd()) {
            arg.beginMapEntry();
            QString ifaceName;
            QVariantMap props;
            arg >> ifaceName >> props;
            ifaces.insert(ifaceName, props);
            arg.endMapEntry();
        }
        arg.endMap();
        arg.endMapEntry();

        if (!ifaces.contains("org.bluez.Device1")) continue;
        const QVariantMap devProps = ifaces.value("org.bluez.Device1");
        BluetoothDevice d;
        d.objectPath = path.path();
        d.address    = devProps.value("Address").toString();
        d.name       = devProps.value("Alias").toString();
        if (d.name.isEmpty()) d.name = devProps.value("Name", d.address).toString();
        d.icon       = devProps.value("Icon").toString();
        d.paired     = devProps.value("Paired").toBool();
        d.connected  = devProps.value("Connected").toBool();
        if (ifaces.contains("org.bluez.Battery1")) {
            d.batteryPct = ifaces.value("org.bluez.Battery1").value("Percentage", -1).toInt();
        }
        out.append(d);
    }
    arg.endMap();
    return out;
}

QList<BluetoothDevice> listBluezDevices()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) return {};

    const QDBusMessage reply = bus.call(bluezObjectsCall(), QDBus::Block, 1200);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return {};
    return parseBluezObjects(reply.arguments().first().value<QDBusArgument>());
}

void listBluezDevicesAsync(QObject *ctx, std::function<void(const QList<BluetoothDevice> &)> cb)
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        QTimer::singleShot(0, ctx, [cb] {
            if (cb) cb({});
        });
        return;
    }
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(bluezObjectsCall(), 1200), ctx);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, ctx, [cb](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        const QDBusMessage reply = call->reply();
        QList<BluetoothDevice> devs;
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty())
            devs = parseBluezObjects(reply.arguments().first().value<QDBusArgument>());
        if (cb) cb(devs);
    });
}

bool bluezPairWithPinConfirm(const BluetoothDevice &dev, QWidget *parent)
{
    if (parent) {
        const auto res = QMessageBox::question(
            parent,
            "Bluetooth koppelen",
            QString("Wil je koppelen met <b>%1</b> (%2)?\n\n"
                    "Bevestig een eventuele koppelingscode rechtstreeks op het andere apparaat en in de systeemagent.")
                .arg(dev.name.toHtmlEscaped(), dev.address.toHtmlEscaped()),
            QMessageBox::Yes | QMessageBox::No);
        if (res != QMessageBox::Yes)
            return false;
    }
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected())
        return false;

    const QString objPath = dev.objectPath;
    QDBusMessage pairMsg = QDBusMessage::createMethodCall(
        QStringLiteral("org.bluez"), objPath, QStringLiteral("org.bluez.Device1"), QStringLiteral("Pair"));
    QDBusPendingCall call = bus.asyncCall(pairMsg, 30000);
    auto *watcher = new QDBusPendingCallWatcher(call, QCoreApplication::instance());
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher, [objPath](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError())
            return;
        // Only mark the device Trusted after BlueZ Pair actually succeeded.
        QDBusMessage setMsg = QDBusMessage::createMethodCall(
            QStringLiteral("org.bluez"), objPath,
            QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Set"));
        setMsg << QStringLiteral("org.bluez.Device1") << QStringLiteral("Trusted") << QVariant::fromValue(QDBusVariant(true));
        QDBusConnection::systemBus().asyncCall(setMsg);
    });
    return true;
}

bool bluezConnect(const QString &objectPath, bool connect)
{
    // No QDBusInterface: its constructor introspects the device synchronously
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) return false;
    bus.asyncCall(QDBusMessage::createMethodCall("org.bluez", objectPath, "org.bluez.Device1",
                                                 connect ? "Connect" : "Disconnect"));
    return true;
}

bool bluezSetPowered(bool on)
{
    QString adapterPath = QStringLiteral("/org/bluez/hci0");
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.bluez"), QStringLiteral("/"),
        QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("GetManagedObjects"));
    QDBusMessage rep = QDBusConnection::systemBus().call(msg, QDBus::Block, 600);
    if (rep.type() == QDBusMessage::ReplyMessage && !rep.arguments().isEmpty()) {
        const auto arg = rep.arguments().first().value<QDBusArgument>();
        arg.beginMap();
        while (!arg.atEnd()) {
            QDBusObjectPath p;
            QVariantMap ifaces;
            arg.beginMapEntry();
            arg >> p >> ifaces;
            arg.endMapEntry();
            if (ifaces.contains(QStringLiteral("org.bluez.Adapter1"))) {
                adapterPath = p.path();
                break;
            }
        }
        arg.endMap();
    }
    QDBusInterface adapter("org.bluez", adapterPath, "org.freedesktop.DBus.Properties", QDBusConnection::systemBus());
    if (adapter.isValid()) {
        adapter.asyncCall("Set", "org.bluez.Adapter1", "Powered", QVariant::fromValue(QDBusVariant(on)));
        return true;
    }
    return QProcess::startDetached("bluetoothctl", {"power", on ? "on" : "off"});
}

// ============================================================================
// 2. PipeWire / PulseAudio Per-App Audio Mixer & Microphone Test
// ============================================================================
QList<AppAudioStream> parseSinkInputs(const QString &pactlOutput)
{
    QList<AppAudioStream> out;
    AppAudioStream cur;
    bool hasCur = false;
    auto flush = [&]() {
        if (hasCur && cur.index >= 0) {
            if (cur.appName.isEmpty()) cur.appName = QString("App #%1").arg(cur.index);
            out.append(cur);
        }
        cur = AppAudioStream{};
        hasCur = false;
    };

    static const QRegularExpression reIdx("^Sink Input #(\\d+)");
    static const QRegularExpression reVol("(\\d+)%");
    static const QRegularExpression reApp("application\\.name\\s*=\\s*\"([^\"]+)\"");

    for (const QString &raw : pactlOutput.split('\n')) {
        const QString ln = raw.trimmed();
        const auto mIdx = reIdx.match(ln);
        if (mIdx.hasMatch()) {
            flush();
            cur.index = mIdx.captured(1).toInt();
            hasCur = true;
            continue;
        }
        if (!hasCur) continue;
        if (ln.startsWith("Mute:")) {
            cur.muted = ln.contains("yes", Qt::CaseInsensitive);
        } else if (ln.startsWith("Volume:")) {
            const auto mv = reVol.match(ln);
            if (mv.hasMatch()) cur.volumePct = mv.captured(1).toInt();
        } else {
            const auto ma = reApp.match(ln);
            if (ma.hasMatch()) cur.appName = ma.captured(1);
        }
    }
    flush();
    return out;
}

void listAppAudioStreamsAsync(QObject *ctx, std::function<void(const QList<AppAudioStream> &)> cb)
{
    AsyncProc::run("pactl", {"list", "sink-inputs"}, ctx, [cb](int, const QString &out, const QString &) {
        if (cb) cb(parseSinkInputs(out));
    });
}

void setAppStreamVolume(int index, int volumePct)
{
    const int clamped = qBound(0, volumePct, 150);
    QProcess::startDetached("pactl", {"set-sink-input-volume", QString::number(index), QString::number(clamped) + "%"});
}

void setAppStreamMuted(int index, bool muted)
{
    QProcess::startDetached("pactl", {"set-sink-input-mute", QString::number(index), muted ? "1" : "0"});
}

void runMicrophoneTestAsync(QObject *ctx, std::function<void(const QString &status)> onStatus)
{
    const bool hasArecord = !QStandardPaths::findExecutable("arecord").isEmpty();
    const bool hasAplay   = !QStandardPaths::findExecutable("aplay").isEmpty();
    if (!hasArecord || !hasAplay) {
        if (onStatus) onStatus("Microfoontest vereist arecord/aplay (alsa-utils).");
        return;
    }
    auto tmpDir = std::make_shared<QTemporaryDir>();
    if (!tmpDir->isValid()) {
        if (onStatus) onStatus("Kon tijdelijke map voor microfoontest niet aanmaken.");
        return;
    }
    const QString tmpWav = tmpDir->filePath("mic-test.wav");
    if (onStatus) onStatus("Microfoon opnemen (3 seconden)... Spreek nu!");
    AsyncProc::run("arecord", {"-d", "3", "-f", "cd", "-q", tmpWav}, ctx, [ctx, tmpDir, tmpWav, onStatus](int code, const QString &, const QString &) {
        if (code != 0) {
            if (onStatus) onStatus("Geen microfoon gevonden of opname mislukt.");
            return;
        }
        if (onStatus) onStatus("Opname afspelen...");
        AsyncProc::run("aplay", {"-q", tmpWav}, ctx, [tmpDir, onStatus](int, const QString &, const QString &) {
            if (onStatus) onStatus("Microfoontest voltooid.");
        });
    });
}

// ============================================================================
// 3. AccountsService D-Bus (org.freedesktop.Accounts)
// ============================================================================
QList<SystemUser> listAccountsServiceUsers()
{
    QList<SystemUser> out;
    QDBusInterface acc("org.freedesktop.Accounts", "/org/freedesktop/Accounts",
                       "org.freedesktop.Accounts", QDBusConnection::systemBus());
    if (!acc.isValid()) return out;

    QDBusReply<QList<QDBusObjectPath>> reply = acc.call("ListCachedUsers");
    if (!reply.isValid()) return out;

    for (const QDBusObjectPath &p : reply.value()) {
        QDBusInterface u("org.freedesktop.Accounts", p.path(),
                         "org.freedesktop.Accounts.User", QDBusConnection::systemBus());
        if (!u.isValid()) continue;
        SystemUser su;
        su.objectPath = p.path();
        su.userName   = u.property("UserName").toString();
        su.realName   = u.property("RealName").toString();
        if (su.realName.isEmpty()) su.realName = su.userName;
        su.iconFile   = u.property("IconFile").toString();
        su.isAdmin    = u.property("AccountType").toInt() == 1;
        out.append(su);
    }
    return out;
}

bool setUserProfileIcon(const QString &userObjPath, const QString &iconPath)
{
    QDBusInterface u("org.freedesktop.Accounts", userObjPath,
                     "org.freedesktop.Accounts.User", QDBusConnection::systemBus());
    if (!u.isValid()) return false;
    QDBusMessage rep = u.call("SetIconFile", iconPath);
    return rep.type() != QDBusMessage::ErrorMessage;
}

bool isValidHostName(const QString &name)
{
    if (name.size() > 64) return false; // Linux HOST_NAME_MAX
    static const QRegularExpression hostRe(QStringLiteral(
        "\\A[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?(?:\\.[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?)*\\z"));
    return hostRe.match(name).hasMatch();
}

bool isValidUserName(const QString &name)
{
    static const QRegularExpression userRe(QStringLiteral("\\A[a-z_][a-z0-9_-]{0,31}\\z"));
    return userRe.match(name).hasMatch();
}

bool createSystemUser(const QString &userName, const QString &realName, bool isAdmin, QWidget *parent)
{
    const QString cleanUser = userName.trimmed();
    if (!isValidUserName(cleanUser)) return false;
    QString cleanReal = realName.isEmpty() ? cleanUser : realName;
    cleanReal.remove(QRegularExpression(QStringLiteral("[:\\r\\n\\x00]")));
    QStringList args = {"-m", "-s", "/bin/bash", "-c", cleanReal};
    if (isAdmin) args << "-G" << "sudo";
    args << "--" << cleanUser;
    return Security::runElevatedCommand("Gebruiker aanmaken: " + cleanUser, "useradd", args, parent);
}

// ============================================================================
// 4. NetworkManager D-Bus + Captive Portal + Inline Wi-Fi + Samba Sharing
// ============================================================================
ConnectivityState queryNmConnectivity()
{
    QDBusInterface nm("org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager",
                      "org.freedesktop.NetworkManager", QDBusConnection::systemBus());
    if (!nm.isValid()) return ConnectivityState::Unknown;
    const uint c = nm.property("Connectivity").toUInt();
    // NMConnectivityState: 0=UNKNOWN, 1=NONE, 2=PORTAL, 3=LIMITED, 4=FULL
    switch (c) {
    case 1: return ConnectivityState::None;
    case 2: return ConnectivityState::Portal;
    case 3: return ConnectivityState::Limited;
    case 4: return ConnectivityState::Full;
    default: return ConnectivityState::Unknown;
    }
}

bool isMeteredConnection()
{
    QDBusInterface nm("org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager",
                      "org.freedesktop.NetworkManager", QDBusConnection::systemBus());
    if (!nm.isValid()) return false;
    const uint m = nm.property("Metered").toUInt();
    // NMMetered: 1 = YES, 3 = GUESS_YES
    return (m == 1 || m == 3);
}

QStringList splitNmcliTerse(const QString &line)
{
    QStringList parts;
    QString cur;
    bool escaped = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar ch = line.at(i);
        if (escaped) {
            cur.append(ch);
            escaped = false;
        } else if (ch == QLatin1Char('\\')) {
            escaped = true;
        } else if (ch == QLatin1Char(':')) {
            parts.append(cur);
            cur.clear();
        } else {
            cur.append(ch);
        }
    }
    if (escaped)
        cur.append(QLatin1Char('\\'));
    parts.append(cur);
    return parts;
}

QList<WifiEntry> parseNmcliWifi(const QString &output)
{
    QList<WifiEntry> out;
    QSet<QString> seen;
    for (const QString &raw : output.split('\n', Qt::SkipEmptyParts)) {
        const QStringList p = splitNmcliTerse(raw);
        if (p.size() < 4) continue;
        WifiEntry w;
        w.inUse    = p[0].trimmed() == "*";
        w.ssid     = p[1].trimmed();
        w.signal   = p[2].trimmed().toInt();
        w.security = p[3].trimmed();
        if (w.ssid.isEmpty() || seen.contains(w.ssid)) continue;
        seen.insert(w.ssid);
        out.append(w);
    }
    return out;
}

static std::optional<QList<WifiEntry>> &wifiScanResultForTests()
{
    static std::optional<QList<WifiEntry>> result;
    return result;
}

void setWifiScanResultForTests(const QList<WifiEntry> *nets)
{
    if (nets)
        wifiScanResultForTests() = *nets;
    else
        wifiScanResultForTests().reset();
}

void connectWifiWithSecret(const QString &ssid, const QString &password, bool hidden)
{
    if (ssid.isEmpty()) return;
    if (password.isEmpty()) {
        QStringList args = {"dev", "wifi", "connect", "--", ssid};
        if (hidden) args << "hidden" << "yes";
        QProcess::startDetached("nmcli", args);
        return;
    }
    // Pass Wi-Fi PSK via a 0600 passwd-file instead of argv so /proc/<pid>/cmdline never leaks secrets
    auto tmpDir = std::make_shared<QTemporaryDir>();
    if (!tmpDir->isValid()) return;
    const QString pwFile = tmpDir->filePath("nm-psk.conf");
    QFile f(pwFile);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    QFile::setPermissions(pwFile, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write("802-11-wireless-security.psk:");
    f.write(password.toUtf8());
    f.write("\n");
    f.close();

    const QString script = QStringLiteral(
        "nmcli connection delete -- \"$1\" >/dev/null 2>&1 || true; "
        "nmcli connection add type wifi ifname '*' con-name \"$1\" ssid \"$1\" "
        "wifi-sec.key-mgmt wpa-psk >/dev/null 2>&1 && "
        "nmcli connection up -- \"$1\" passwd-file \"$2\"");
    AsyncProc::run("sh", {"-c", script, "arento-wifi", ssid, pwFile}, QCoreApplication::instance(),
                   [tmpDir](int, const QString &, const QString &) {
        Q_UNUSED(tmpDir);
    }, 20000);
}

void scanWifiAsync(QObject *ctx, std::function<void(const QList<WifiEntry> &)> cb)
{
    if (const std::optional<QList<WifiEntry>> &fake = wifiScanResultForTests()) {
        const QList<WifiEntry> nets = *fake;
        QTimer::singleShot(0, ctx, [cb, nets] {
            if (cb) cb(nets);
        });
        return;
    }
    AsyncProc::run("nmcli", {"-t", "-f", "IN-USE,SSID,SIGNAL,SECURITY", "dev", "wifi", "list"}, ctx,
                   [cb](int, const QString &out, const QString &) {
        if (cb) cb(parseNmcliWifi(out));
    });
}

bool shareFolderSamba(const QString &folderPath, const QString &shareName, QString *errOut)
{
    if (QStandardPaths::findExecutable("net").isEmpty()) {
        if (errOut) *errOut = "Samba ('net usershare') is niet geïnstalleerd (installeer samba).";
        return false;
    }
    QString cleanName = shareName.trimmed();
    cleanName.replace(QRegularExpression("[^a-zA-Z0-9_-]"), "_");
    while (cleanName.startsWith('-')) cleanName.remove(0, 1);
    if (cleanName.isEmpty()) cleanName = "ArentoShare";

    QProcess p;
    p.start("net", {"usershare", "add", "--", cleanName, folderPath,
                    "Gedeeld vanuit Arento Verkenner", "everyone:R", "guest_ok=n"});
    if (!p.waitForFinished(4000)) {
        if (errOut) *errOut = "Samba-commando time-out.";
        return false;
    }
    if (p.exitCode() != 0) {
        if (errOut) *errOut = QString::fromUtf8(p.readAllStandardError()).trimmed();
        return false;
    }
    return true;
}

// ============================================================================
// 5. Laptop Backlight via systemd-logind D-Bus (with xrandr fallback)
// ============================================================================
bool setBacklightBrightness(int percent)
{
    const int pct = qBound(10, percent, 100);
    const QStringList backlights = QDir("/sys/class/backlight").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (!backlights.isEmpty()) {
        // Prefer real hardware raw/GPU backlights over firmware/platform acpi_video0
        auto rankBacklight = [](const QString &name) -> int {
            QFile tf("/sys/class/backlight/" + name + "/type");
            if (tf.open(QIODevice::ReadOnly)) {
                const QString t = QString::fromUtf8(tf.readAll()).trimmed();
                if (t == QLatin1String("raw")) return 0;
                if (t == QLatin1String("platform")) return 1;
                if (t == QLatin1String("firmware")) return 2;
            }
            if (name.startsWith("intel_") || name.startsWith("amdgpu_") || name.startsWith("nvidia_") || name.startsWith("radeon_"))
                return 0;
            return 3;
        };
        QString dev = backlights.first();
        int bestRank = rankBacklight(dev);
        for (const QString &cand : backlights) {
            const int r = rankBacklight(cand);
            if (r < bestRank) { bestRank = r; dev = cand; }
        }
        QFile mf("/sys/class/backlight/" + dev + "/max_brightness");
        if (mf.open(QIODevice::ReadOnly)) {
            const uint maxVal = QString::fromUtf8(mf.readAll()).trimmed().toUInt();
            if (maxVal > 0) {
                const uint target = qMax<uint>(1, (maxVal * static_cast<uint>(pct)) / 100u);
                QDBusInterface sess("org.freedesktop.login1", "/org/freedesktop/login1/session/auto",
                                    "org.freedesktop.login1.Session", QDBusConnection::systemBus());
                if (sess.isValid()) {
                    QDBusMessage rep = sess.call("SetBrightness", "backlight", dev, target);
                    if (rep.type() != QDBusMessage::ErrorMessage)
                        return true;
                }
            }
        }
    }
    // Clean fallback for desktop monitors & VMs via xrandr
    const QString gamma = QString::number(pct / 100.0, 'f', 2);
    return QProcess::startDetached("sh", {"-c", QString("xrandr --output $(xrandr | awk '/ connected/{print $1; exit}') --brightness %1").arg(gamma)});
}

} // namespace SysBackends
