#include "hardwarepro.h"
#include <QStandardPaths>
#include <QCoreApplication>
#include "asyncproc.h"
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <cmath>

namespace HardwarePro {

// 1. NVIDIA 1-Click Install Wizard + Automatic MOK Signing
NvidiaMokPlan buildNvidiaMokInstallPlan(const QString &keyDir)
{
    NvidiaMokPlan p;
    const QString priv = keyDir + "/MOK.priv";
    const QString der = keyDir + "/MOK.der";
    p.opensslKeyGenCmd = {"pkexec", "sh", "-c",
                          "umask 077 && mkdir -p -- \"$1\" && openssl req -new -x509 -newkey rsa:2048 "
                          "-keyout \"$2\" -outform DER -out \"$3\" -nodes -days 36500 -subj \"/CN=Arento OS NVIDIA MOK/\" && chmod 0600 -- \"$2\"",
                          "arento-mok", keyDir, priv, der};
    p.mokutilImportCmd = {"pkexec", "mokutil", "--import", der};
    p.aptInstallCmd = {"pkexec", "apt-get", "install", "-y", "nvidia-driver", "nvidia-dkms"};
    p.uefiMokSteps = {
        "1. Herstart de pc — het blauwe UEFI MOK Manager-scherm verschijnt automatisch.",
        "2. Kies 'Enroll MOK' -> 'Continue' -> 'Yes'.",
        "3. Voer het eenmalige MOK-wachtwoord in en kies 'Reboot'."
    };
    return p;
}

// 2. Hybrid GPU UI Integration (switcheroo-control)
QMap<QString, QString> discreteGpuOffloadEnv(bool nvidiaPrime)
{
    if (nvidiaPrime) {
        return {
            {"__NV_PRIME_RENDER_OFFLOAD", "1"},
            {"__GLX_VENDOR_LIBRARY_NAME", "nvidia"},
            {"__VK_LAYER_NV_optimus", "NVIDIA_only"}
        };
    }
    return {{"DRI_PRIME", "1"}};
}

void launchWithDedicatedGpu(const QString &program, const QStringList &args)
{
    if (program.isEmpty()) return;
    const bool hasNvidia = QFileInfo::exists("/dev/nvidiactl") || QFileInfo::exists("/proc/driver/nvidia/version");
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const auto vars = discreteGpuOffloadEnv(hasNvidia);
    for (auto it = vars.cbegin(); it != vars.cend(); ++it)
        env.insert(it.key(), it.value());
    proc.setProcessEnvironment(env);
    proc.setProgram(program);
    proc.setArguments(args);
    proc.startDetached();
}

// 3. Touchpad Settings (libinput)
void saveTouchpadConfig(const TouchpadConfig &cfg)
{
    QSettings s("Arento", "ArentoOS");
    s.setValue("touchpad/tapToClick", cfg.tapToClick);
    s.setValue("touchpad/twoFingerRightClick", cfg.twoFingerRightClick);
    s.setValue("touchpad/naturalScroll", cfg.naturalScroll);
    s.setValue("touchpad/sensitivity", qBound(-1.0, cfg.sensitivity, 1.0));
    s.setValue("touchpad/disableWhileTyping", cfg.disableWhileTyping);
    s.setValue("touchpad/disableWithMouse", cfg.disableWhenMouseConnected);
}

TouchpadConfig loadTouchpadConfig()
{
    QSettings s("Arento", "ArentoOS");
    TouchpadConfig c;
    c.tapToClick = s.value("touchpad/tapToClick", true).toBool();
    c.twoFingerRightClick = s.value("touchpad/twoFingerRightClick", true).toBool();
    c.naturalScroll = s.value("touchpad/naturalScroll", true).toBool();
    c.sensitivity = s.value("touchpad/sensitivity", 0.0).toDouble();
    c.disableWhileTyping = s.value("touchpad/disableWhileTyping", true).toBool();
    c.disableWhenMouseConnected = s.value("touchpad/disableWithMouse", false).toBool();
    return c;
}

QList<QStringList> touchpadXinputArgs(const QString &device, const TouchpadConfig &cfg)
{
    auto prop = [&device](const char *name, const QStringList &values) {
        return QStringList{"set-prop", device, QString::fromLatin1(name)} + values;
    };
    auto flag = [](bool on) { return QStringList{on ? QStringLiteral("1") : QStringLiteral("0")}; };
    return {
        prop("libinput Tapping Enabled", flag(cfg.tapToClick)),
        // Click method: {button areas, clickfinger}
        prop("libinput Click Method Enabled", cfg.twoFingerRightClick ? QStringList{"0", "1"} : QStringList{"1", "0"}),
        prop("libinput Natural Scrolling Enabled", flag(cfg.naturalScroll)),
        prop("libinput Disable While Typing Enabled", flag(cfg.disableWhileTyping)),
        // Send events mode: {disabled, disabled on external mouse}
        prop("libinput Send Events Mode Enabled", QStringList{"0"} + flag(cfg.disableWhenMouseConnected)),
    };
}

void applyTouchpadConfig(const TouchpadConfig &cfg)
{
    if (!qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") || qEnvironmentVariableIsEmpty("DISPLAY")
        || QStandardPaths::findExecutable("xinput").isEmpty())
        return;
    AsyncProc::run("xinput", {"list", "--name-only"}, QCoreApplication::instance(),
                   [cfg](int code, const QString &out, const QString &) {
        if (code != 0)
            return;
        for (const QString &name : out.split('\n', Qt::SkipEmptyParts)) {
            if (!name.contains(QLatin1String("touchpad"), Qt::CaseInsensitive))
                continue;
            for (const QStringList &args : touchpadXinputArgs(name.trimmed(), cfg))
                QProcess::startDetached("xinput", args);
        }
    }, 5000);
}

// 4. Fn-Keys & Hardware OSD
HardwareOsdEvent mapFnKeyToOsd(const QString &fnKeyName, bool toggledOn, int levelPct)
{
    const QString k = fnKeyName.toLower();
    if (k == "kbd_backlight") return {"\u2328", "Toetsenbordverlichting", qBound(0, levelPct, 100)};
    if (k == "mic_mute")      return {"\U0001F3A4", toggledOn ? "Microfoon gedempt" : "Microfoon actief", -1};
    if (k == "touchpad_lock") return {"\U0001F5B1", toggledOn ? "Touchpad vergrendeld" : "Touchpad ingeschakeld", -1};
    if (k == "airplane")      return {"\u2708", toggledOn ? "Vliegtuigstand aan" : "Vliegtuigstand uit", -1};
    if (k == "camera_kill")   return {"\U0001F4F7", toggledOn ? "Camera uitgeschakeld" : "Camera ingeschakeld", -1};
    return {"\U0001F5A5", "Schermmodus wisselen (Win+P)", -1};
}

// 5. Lid-Close & Power-Button Behavior
void savePowerButtonLidConfig(const PowerButtonLidConfig &cfg)
{
    QSettings s("Arento", "ArentoOS");
    s.setValue("power/lidBattery", static_cast<int>(cfg.lidBattery));
    s.setValue("power/lidAc", static_cast<int>(cfg.lidAc));
    s.setValue("power/btnBattery", static_cast<int>(cfg.powerButtonBattery));
    s.setValue("power/btnAc", static_cast<int>(cfg.powerButtonAc));
}

PowerButtonLidConfig loadPowerButtonLidConfig()
{
    QSettings s("Arento", "ArentoOS");
    PowerButtonLidConfig c;
    c.lidBattery = static_cast<PowerAction>(qBound(0, s.value("power/lidBattery", 1).toInt(), 3));
    c.lidAc = static_cast<PowerAction>(qBound(0, s.value("power/lidAc", 0).toInt(), 3));
    c.powerButtonBattery = static_cast<PowerAction>(qBound(0, s.value("power/btnBattery", 1).toInt(), 3));
    c.powerButtonAc = static_cast<PowerAction>(qBound(0, s.value("power/btnAc", 3).toInt(), 3));
    return c;
}

static QString logindActionStr(PowerAction a)
{
    switch (a) {
    case PowerAction::Nothing:   return "ignore";
    case PowerAction::Suspend:   return "suspend";
    case PowerAction::Hibernate: return "hibernate";
    case PowerAction::Shutdown:  return "poweroff";
    }
    return "suspend";
}

QString generateLogindPowerConfig(const PowerButtonLidConfig &cfg)
{
    // logind has no power-source-specific power key setting, so powerButtonBattery is not written here
    // (HandlePowerKeyLongPress is about press duration and would also apply on AC).
    return QString("[Login]\nHandleLidSwitch=%1\nHandleLidSwitchExternalPower=%2\nHandlePowerKey=%3\n")
        .arg(logindActionStr(cfg.lidBattery), logindActionStr(cfg.lidAc), logindActionStr(cfg.powerButtonAc));
}

// 6. Keyboard Backlight Slider
QString findKeyboardBacklightPath()
{
    QDir leds("/sys/class/leds");
    for (const QString &name : leds.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (name.contains("kbd_backlight", Qt::CaseInsensitive))
            return leds.filePath(name);
    }
    return {};
}

void setKeyboardBacklightPercent(int pct)
{
    const int p = qBound(0, pct, 100);
    QSettings("Arento", "ArentoOS").setValue("hardware/kbdBacklightPct", p);
    // Prefer UPower KbdBacklight D-Bus (works unprivileged without root sysfs write access)
    auto bus = QDBusConnection::systemBus();
    if (bus.isConnected()) {
        QDBusInterface kbd("org.freedesktop.UPower", "/org/freedesktop/UPower/KbdBacklight",
                           "org.freedesktop.UPower.KbdBacklight", bus);
        if (kbd.isValid()) {
            QDBusReply<int> maxRep = kbd.call("GetMaxBrightness");
            if (maxRep.isValid() && maxRep.value() > 0) {
                kbd.asyncCall("SetBrightness", qRound(maxRep.value() * p / 100.0));
                return;
            }
        }
    }
    const QString sysPath = findKeyboardBacklightPath();
    if (!sysPath.isEmpty()) {
        QFile maxF(sysPath + "/max_brightness");
        int maxVal = 3;
        if (maxF.open(QIODevice::ReadOnly)) maxVal = qMax(1, QString::fromUtf8(maxF.readAll()).trimmed().toInt());
        QFile brF(sysPath + "/brightness");
        if (brF.open(QIODevice::WriteOnly | QIODevice::Truncate))
            brF.write(QByteArray::number(qRound(maxVal * p / 100.0)));
    }
}

int keyboardBacklightPercent()
{
    return qBound(0, QSettings("Arento", "ArentoOS").value("hardware/kbdBacklightPct", 50).toInt(), 100);
}

// 7. fwupd JSON Parser
QList<FirmwareUpdateEntry> parseFwupdUpdatesJson(const QByteArray &json)
{
    QList<FirmwareUpdateEntry> out;
    const auto doc = QJsonDocument::fromJson(json);
    if (!doc.isObject()) return out;
    for (const auto &dv : doc.object().value("Devices").toArray()) {
        const auto d = dv.toObject();
        const auto rels = d.value("Releases").toArray();
        if (rels.isEmpty()) continue;
        const auto rel = rels.first().toObject();
        FirmwareUpdateEntry e;
        e.deviceId = d.value("DeviceId").toString();
        e.deviceName = d.value("Name").toString();
        e.currentVersion = d.value("Version").toString();
        e.newVersion = rel.value("Version").toString();
        e.changelog = rel.value("Description").toString();
        if (!e.deviceId.isEmpty()) out << e;
    }
    return out;
}

QStringList buildFwupdUpdateCommand(const QString &deviceId)
{
    return {"fwupdmgr", "update", deviceId, "-y"};
}

// 8. Pen / Stylus Settings
double evaluateStylusPressureCurve(double rawPressure, double gamma)
{
    const double p = qBound(0.0, rawPressure, 1.0);
    return std::pow(p, qBound(0.25, gamma, 3.0));
}

void saveStylusConfig(const StylusConfig &cfg)
{
    QSettings s("Arento", "ArentoOS");
    s.setValue("stylus/gamma", cfg.pressureGamma);
    s.setValue("stylus/btn1", cfg.button1Action);
    s.setValue("stylus/btn2", cfg.button2Action);
    s.setValue("stylus/palmRejection", cfg.palmRejection);
    s.setValue("stylus/monitor", cfg.mappedMonitor);
}

StylusConfig loadStylusConfig()
{
    QSettings s("Arento", "ArentoOS");
    StylusConfig c;
    c.pressureGamma = s.value("stylus/gamma", 1.0).toDouble();
    c.button1Action = s.value("stylus/btn1", "RightClick").toString();
    c.button2Action = s.value("stylus/btn2", "Eraser").toString();
    c.palmRejection = s.value("stylus/palmRejection", true).toBool();
    c.mappedMonitor = s.value("stylus/monitor", "Primary").toString();
    return c;
}

// 9. Auto Screen Rotation & Tablet Mode
int orientationToRotationDegrees(const QString &iioOrientation)
{
    const QString o = iioOrientation.trimmed().toLower();
    if (o == "right-up") return 90;
    if (o == "bottom-up") return 180;
    if (o == "left-up") return 270;
    return 0;
}

void setTabletModeEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("hardware/tabletMode", enabled);
}

bool isTabletModeEnabled()
{
    return QSettings("Arento", "ArentoOS").value("hardware/tabletMode", false).toBool();
}

// 10. Thunderbolt / USB4 Authorization
QStringList buildBoltAuthorizeCommand(const QString &uuid)
{
    return {"boltctl", "enroll", "--policy", "auto", uuid};
}

// 11. eGPU Safe Eject
QStringList buildEgpuSafeEjectCommand(const QString &pciAddress)
{
    // Only a well-formed PCI address (domain:bus:slot.function) may reach the root shell.
    static const QRegularExpression bdf(QStringLiteral("^[0-9a-fA-F]{4}:[0-9a-fA-F]{2}:[0-9a-fA-F]{2}\\.[0-7]$"));
    if (!bdf.match(pciAddress).hasMatch())
        return {};
    // The address is passed as a positional argument, never interpolated into the script.
    return {"pkexec", "sh", "-c", "echo 1 > \"/sys/bus/pci/devices/$1/remove\"", "sh", pciAddress};
}

// 12. Printer Queue & SANE Scanner
QList<PrintJobInfo> parseLpstatJobs(const QString &lpstatOutput)
{
    QList<PrintJobInfo> out;
    for (const QString &ln : lpstatOutput.split('\n', Qt::SkipEmptyParts)) {
        const QStringList cols = ln.simplified().split(' ');
        if (cols.size() >= 3) {
            PrintJobInfo j;
            j.jobId = cols[0];
            j.printer = cols[0].section('-', 0, -2);
            j.owner = cols[1];
            j.sizeBytes = cols[2].toInt();
            out << j;
        }
    }
    return out;
}

QStringList buildCancelPrintJobCommand(const QString &jobId)
{
    return {"cancel", jobId};
}

QStringList buildSaneScanCommand(const QString &format, int dpi, const QString &outputFile)
{
    const QString fmt = (format.compare("pdf", Qt::CaseInsensitive) == 0) ? "pdf" : "png";
    return {"scanimage", "--format=" + fmt, "--resolution", QString::number(qBound(75, dpi, 1200)), "-o", outputFile};
}

// 13. Color Calibration & colord ICC Manager
QStringList buildColordAssignIccCommand(const QString &deviceId, const QString &iccPath)
{
    // --filter/--value-only print the bare ID (the field label is translated). An already imported
    // profile is reused, because importing the same file again fails.
    return {"sh", "-c",
            "dest=\"${XDG_DATA_HOME:-$HOME/.local/share}/icc/${2##*/}\"; pid=; "
            "if cmp -s -- \"$2\" \"$dest\"; then "
            "pid=$(colormgr find-profile-by-filename --filter=profile-id --value-only \"$dest\") || pid=; fi; "
            "[ -n \"$pid\" ] || pid=$(colormgr find-profile-by-filename --filter=profile-id --value-only \"$2\") || pid=; "
            "[ -n \"$pid\" ] || pid=$(colormgr import-profile --filter=profile-id --value-only \"$2\") || exit 1; "
            "[ -n \"$pid\" ] && colormgr device-add-profile \"$1\" \"$pid\"",
            "--", deviceId, iccPath};
}

} // namespace HardwarePro
