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
#include <QDBusReply>
#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QProcess>
#include <QPointer>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QSettings>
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

QList<BluetoothDevice> listBluezDevices()
{
    QList<BluetoothDevice> out;
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) return out;

    QDBusMessage call = QDBusMessage::createMethodCall(
        "org.bluez", "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
    QDBusMessage reply = bus.call(call, QDBus::Block, 1200);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return out;

    const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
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
    QDBusInterface iface("org.bluez", objectPath, "org.bluez.Device1", QDBusConnection::systemBus());
    if (!iface.isValid()) return false;
    iface.asyncCall(connect ? "Connect" : "Disconnect");
    return true;
}

bool bluezSetPowered(bool on)
{
    QDBusInterface adapter("org.bluez", "/org/bluez/hci0", "org.freedesktop.DBus.Properties", QDBusConnection::systemBus());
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

bool createSystemUser(const QString &userName, const QString &realName, bool isAdmin, QWidget *parent)
{
    if (userName.trimmed().isEmpty()) return false;
    QStringList args = {"-m", "-c", realName.isEmpty() ? userName : realName};
    if (isAdmin) args << "-G" << "sudo";
    args << userName.trimmed();
    return Security::runElevatedCommand("Gebruiker aanmaken: " + userName, "useradd", args, parent);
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

QList<WifiEntry> parseNmcliWifi(const QString &output)
{
    QList<WifiEntry> out;
    QSet<QString> seen;
    for (const QString &raw : output.split('\n', Qt::SkipEmptyParts)) {
        const QStringList p = raw.split(':');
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
// Night light (all outputs) and keyboard layout
// ============================================================================
QString nightLightGamma(int strengthPct)
{
    const double t = qBound(0.1, strengthPct / 100.0, 0.95);
    return QString("1.0:%1:%2").arg(1.0 - 0.25 * t, 0, 'f', 2).arg(1.0 - 0.55 * t, 0, 'f', 2);
}

bool nightLightEnabled()
{
    return QSettings("Arento", "ArentoOS").value("display/nightlight", false).toBool();
}

int nightLightStrength()
{
    return qBound(10, QSettings("Arento", "ArentoOS").value("display/nightlightStrength", 50).toInt(), 95);
}

void setNightLight(bool on, int strengthPct)
{
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue("display/nightlight", on);
    if (strengthPct >= 0)
        cfg.setValue("display/nightlightStrength", strengthPct);
    const QString gamma = on ? nightLightGamma(nightLightStrength()) : QStringLiteral("1.0:1.0:1.0");
    // Gamma is per output: walk through every connected one
    QProcess::startDetached("/bin/sh", {"-c",
        "xrandr --query | awk '/ connected/{print $1}' | while read -r o; do xrandr --output \"$o\" --gamma " + gamma + "; done"});
}

void restoreNightLight()
{
    if (nightLightEnabled())
        setNightLight(true);
}

bool isValidKeyboardLayout(const QString &xkb)
{
    static const QRegularExpression re(QStringLiteral("^[a-z]{2,3}$"));
    return re.match(xkb).hasMatch();
}

QString savedKeyboardLayout()
{
    return QSettings("Arento", "ArentoOS").value("input/keyboard").toString();
}

bool applyKeyboardLayout(const QString &xkb)
{
    if (!isValidKeyboardLayout(xkb))
        return false;
    QSettings("Arento", "ArentoOS").setValue("input/keyboard", xkb);
    if (!qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
        // labwc reads XKB_* from its environment file; setxkbmap would only change XWayland
        const QString dir = QDir::homePath() + "/.config/labwc";
        QDir().mkpath(dir);
        const QString path = dir + "/environment";
        QStringList lines;
        QFile in(path);
        if (in.open(QIODevice::ReadOnly | QIODevice::Text)) {
            for (const QString &ln : QString::fromUtf8(in.readAll()).split('\n', Qt::SkipEmptyParts))
                if (!ln.startsWith(QLatin1String("XKB_DEFAULT_LAYOUT=")))
                    lines << ln;
            in.close();
        }
        lines << QStringLiteral("XKB_DEFAULT_LAYOUT=") + xkb;
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Text))
            return false;
        out.write(lines.join('\n').toUtf8() + "\n");
        if (!out.commit())
            return false;
        QProcess::startDetached("labwc", {"--reconfigure"});
        return true;
    }
    return QProcess::startDetached("setxkbmap", {xkb});
}

// ============================================================================
// 5. Laptop Backlight via systemd-logind D-Bus (with xrandr fallback)
// ============================================================================
bool setBacklightBrightness(int percent)
{
    const int pct = qBound(10, percent, 100);
    const QStringList backlights = QDir("/sys/class/backlight").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (!backlights.isEmpty()) {
        const QString dev = backlights.first();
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

// ============================================================================
// 6. Radios, energy saver and mobile hotspot
// ============================================================================
static QString runCLocale(const QString &program, const QStringList &args, bool *ok = nullptr)
{
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    p.setProcessEnvironment(env);
    p.start(program, args);
    const bool done = p.waitForFinished(1200);
    if (ok)
        *ok = done && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    if (!done) {
        p.kill();
        p.waitForFinished(200);
        return QString();
    }
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

bool parseNmcliRadio(const QString &output, bool *wifi, bool *wwan)
{
    const QStringList parts = output.trimmed().split(':');
    if (parts.size() < 2)
        return false;
    auto isState = [](const QString &v) { return v == QLatin1String("enabled") || v == QLatin1String("disabled"); };
    if (!isState(parts[0]) || !isState(parts[1]))
        return false;
    if (wifi) *wifi = parts[0] == QLatin1String("enabled");
    if (wwan) *wwan = parts[1] == QLatin1String("enabled");
    return true;
}

bool wifiRadioEnabled()
{
    bool wifi = false;
    parseNmcliRadio(runCLocale("nmcli", {"-t", "-f", "WIFI,WWAN", "radio"}), &wifi, nullptr);
    return wifi;
}

bool airplaneModeEnabled()
{
    bool wifi = true, wwan = true;
    if (!parseNmcliRadio(runCLocale("nmcli", {"-t", "-f", "WIFI,WWAN", "radio"}), &wifi, &wwan))
        return false;
    return !wifi && !wwan;
}

bool bluetoothPowered()
{
    return runCLocale("bluetoothctl", {"show"}).contains(QLatin1String("Powered: yes"));
}

void setAirplaneMode(bool on)
{
    QProcess::startDetached("nmcli", {"radio", "all", on ? "off" : "on"});
    QProcess::startDetached("bluetoothctl", {"power", on ? "off" : "on"});
}

bool powerSaverEnabled()
{
    return QSettings("Arento", "ArentoOS").value("power/saverMode", false).toBool();
}

void setPowerSaver(bool on)
{
    QSettings c("Arento", "ArentoOS");
    c.setValue("power/saverMode", on);
    c.setValue("ui/animations", !on);
    QProcess::startDetached("powerprofilesctl", {"set", on ? "power-saver" : "balanced"});
}

// UUID of a Wi-Fi profile in access-point mode (active ones only, or any saved one); empty if none.
// Matching on the type and mode keeps an ordinary connection that happens to be called "Hotspot" safe.
static QString hotspotProfileUuid(bool activeOnly)
{
    QStringList args = {"-t", "-f", "UUID,TYPE", "con", "show"};
    if (activeOnly)
        args << "--active";
    const QString out = runCLocale("nmcli", args);
    for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) {
        const QStringList parts = ln.split(':');
        if (parts.size() < 2 || parts.at(1) != QLatin1String("802-11-wireless"))
            continue;
        if (runCLocale("nmcli", {"-g", "802-11-wireless.mode", "con", "show", "uuid", parts.at(0)}).trimmed() == "ap")
            return parts.at(0);
    }
    return {};
}

bool isHotspotActive()
{
    return !hotspotProfileUuid(true).isEmpty();
}

void setHotspot(bool on, QObject *ctx, std::function<void(bool ok)> onDone)
{
    auto report = [onDone](int code) {
        if (onDone)
            onDone(code == 0);
    };
    // Last requested state wins: a slow "up" must not start a hotspot after the user chose "off"
    static int s_generation = 0;
    const int generation = ++s_generation;
    if (!on) {
        const QString uuid = hotspotProfileUuid(true);
        if (uuid.isEmpty()) {
            report(0); // nothing active: already off
            return;
        }
        AsyncProc::run("nmcli", {"con", "down", "uuid", uuid}, ctx,
                       [report](int code, const QString &, const QString &) { report(code); }, 30000);
        return;
    }
    QPointer<QObject> guard(ctx);
    const QString savedUuid = hotspotProfileUuid(false);
    const QStringList upArgs = savedUuid.isEmpty() ? QStringList{"-t", "-f", "NAME", "con", "show", "--active"}
                                                    : QStringList{"con", "up", "uuid", savedUuid};
    AsyncProc::run("nmcli", upArgs, ctx,
                   [guard, report, generation, savedUuid](int code, const QString &, const QString &) {
        if (generation != s_generation) {
            report(code); // superseded by a later request
            return;
        }
        if ((!savedUuid.isEmpty() && code == 0) || !guard) {
            report(code);
            return;
        }
        // No saved profile yet: NetworkManager creates one with a random password
        QString ssid = QSettings("Arento", "ArentoOS").value("hotspot/ssid", "Arento-Hotspot").toString().trimmed();
        if (ssid.isEmpty())
            ssid = QStringLiteral("Arento-Hotspot");
        AsyncProc::run("nmcli", {"dev", "wifi", "hotspot", "ssid", ssid}, guard.data(),
                       [report](int c, const QString &, const QString &) { report(c); }, 30000);
    }, 30000);
}

// ============================================================================
// 7. Projection (Win + P)
// ============================================================================
QStringList parseConnectedOutputs(const QString &xrandrQuery)
{
    // The first entry is the "pc screen": the built-in panel when there is one, otherwise the first
    // output. The xrandr "primary" mark is ignored: "second screen only" moves it to the external output.
    QStringList out;
    static const QRegularExpression re(QStringLiteral("^(\\S+) connected"), QRegularExpression::MultilineOption);
    auto it = re.globalMatch(xrandrQuery);
    while (it.hasNext()) {
        const QString name = it.next().captured(1);
        const bool internal = name.startsWith("eDP", Qt::CaseInsensitive) || name.startsWith("LVDS", Qt::CaseInsensitive)
                              || name.startsWith("DSI", Qt::CaseInsensitive);
        if (internal)
            out.prepend(name);
        else
            out.append(name);
    }
    return out;
}

QStringList projectionArgs(Projection mode, const QStringList &outputs)
{
    if (outputs.size() < 2)
        return {};
    const QString &pc = outputs.at(0);
    QStringList args;
    if (mode == Projection::SecondOnly) {
        args << "--output" << outputs.at(1) << "--auto" << "--primary" << "--output" << pc << "--off";
        for (int i = 2; i < outputs.size(); ++i)
            args << "--output" << outputs.at(i) << "--off";
        return args;
    }
    args << "--output" << pc << "--auto" << "--primary";
    QString previous = pc;
    for (int i = 1; i < outputs.size(); ++i) {
        args << "--output" << outputs.at(i);
        if (mode == Projection::PcOnly) {
            args << "--off";
            continue;
        }
        args << "--auto" << (mode == Projection::Duplicate ? "--same-as" : "--right-of")
             << (mode == Projection::Duplicate ? pc : previous);
        previous = outputs.at(i);
    }
    return args;
}

// ============================================================================
// 8. System proxy
// ============================================================================
bool parseProxyUrl(const QString &text, QString *host, int *port)
{
    static const QRegularExpression re(QStringLiteral(
        "^(?:http://)?([A-Za-z0-9](?:[A-Za-z0-9.-]{0,251}[A-Za-z0-9])?):([0-9]{1,5})/?$"));
    const auto m = re.match(text.trimmed());
    if (!m.hasMatch())
        return false;
    const int p = m.captured(2).toInt();
    if (p < 1 || p > 65535)
        return false;
    if (host) *host = m.captured(1);
    if (port) *port = p;
    return true;
}

QString proxyEnvFile(const QString &host, int port)
{
    if (host.isEmpty())
        return QString();
    const QString url = QStringLiteral("http://%1:%2").arg(host).arg(port);
    QString out;
    for (const char *name : {"http_proxy", "https_proxy", "HTTP_PROXY", "HTTPS_PROXY"})
        out += QStringLiteral("export %1='%2'\n").arg(QLatin1String(name), url);
    out += QStringLiteral("export no_proxy='localhost,127.0.0.1,::1'\n");
    return out;
}

bool applySystemProxy(const QString &text)
{
    const QString trimmed = text.trimmed();
    QString host;
    int port = 0;
    if (!trimmed.isEmpty() && !parseProxyUrl(trimmed, &host, &port))
        return false;
    QSettings("Arento", "ArentoOS").setValue("network/proxy", trimmed);
    const QString dir = QDir::homePath() + "/.config/arento";
    QDir().mkpath(dir);
    const QString envPath = dir + "/proxy.env";
    if (host.isEmpty()) {
        QFile::remove(envPath);
        for (const char *name : {"http_proxy", "https_proxy", "HTTP_PROXY", "HTTPS_PROXY", "no_proxy"})
            qunsetenv(name);
    } else {
        QSaveFile f(envPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
            return false;
        f.write(proxyEnvFile(host, port).toUtf8());
        if (!f.commit())
            return false;
        const QByteArray url = QStringLiteral("http://%1:%2").arg(host).arg(port).toUtf8();
        for (const char *name : {"http_proxy", "https_proxy", "HTTP_PROXY", "HTTPS_PROXY"})
            qputenv(name, url);
        qputenv("no_proxy", "localhost,127.0.0.1,::1");
    }
    // Apps that read the desktop proxy settings (GTK, Chromium, Flatpak portal)
    if (!QStandardPaths::findExecutable("gsettings").isEmpty()) {
        if (!host.isEmpty()) {
            for (const char *scheme : {"org.gnome.system.proxy.http", "org.gnome.system.proxy.https"}) {
                QProcess::execute("gsettings", {"set", scheme, "host", host});
                QProcess::execute("gsettings", {"set", scheme, "port", QString::number(port)});
            }
        }
        QProcess::startDetached("gsettings", {"set", "org.gnome.system.proxy", "mode",
                                              host.isEmpty() ? "none" : "manual"});
    }
    return true;
}

} // namespace SysBackends
