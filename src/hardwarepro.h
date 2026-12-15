#pragma once
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace HardwarePro {

// 1. NVIDIA 1-Click Install Wizard + Automatic MOK Signing
struct NvidiaMokPlan {
    QStringList opensslKeyGenCmd;
    QStringList mokutilImportCmd;
    QStringList aptInstallCmd;
    QStringList uefiMokSteps;
};

NvidiaMokPlan buildNvidiaMokInstallPlan(const QString &keyDir = "/var/lib/shim-signed/mok");

// 2. Hybrid GPU UI Integration (switcheroo-control)
QMap<QString, QString> discreteGpuOffloadEnv(bool nvidiaPrime = true);
void launchWithDedicatedGpu(const QString &program, const QStringList &args = {});

// 3. Touchpad Settings (libinput)
struct TouchpadConfig {
    bool tapToClick = true;
    bool twoFingerRightClick = true;
    bool naturalScroll = true;
    double sensitivity = 0.0; // -1.0 .. +1.0
    bool disableWhileTyping = true;
    bool disableWhenMouseConnected = false;
};

void saveTouchpadConfig(const TouchpadConfig &cfg);
TouchpadConfig loadTouchpadConfig();
// xinput argument lists that apply cfg to one libinput touchpad
QList<QStringList> touchpadXinputArgs(const QString &device, const TouchpadConfig &cfg);
// Applies cfg to every touchpad of the running X session (no-op on Wayland)
void applyTouchpadConfig(const TouchpadConfig &cfg);

// 4. Fn-Keys & Hardware OSD
struct HardwareOsdEvent {
    QString iconGlyph;
    QString label;
    int percent = -1; // -1 for toggle events
};

HardwareOsdEvent mapFnKeyToOsd(const QString &fnKeyName, bool toggledOn, int levelPct = -1);

// 5. Lid-Close & Power-Button Behavior (AC vs Battery)
enum class PowerAction { Nothing = 0, Suspend = 1, Hibernate = 2, Shutdown = 3 };

struct PowerButtonLidConfig {
    PowerAction lidBattery = PowerAction::Suspend;
    PowerAction lidAc = PowerAction::Nothing;
    PowerAction powerButtonBattery = PowerAction::Suspend;
    PowerAction powerButtonAc = PowerAction::Shutdown;
};

void savePowerButtonLidConfig(const PowerButtonLidConfig &cfg);
PowerButtonLidConfig loadPowerButtonLidConfig();
QString generateLogindPowerConfig(const PowerButtonLidConfig &cfg);

// 6. Keyboard Backlight Slider (/sys/class/leds/*kbd_backlight*)
QString findKeyboardBacklightPath();
void setKeyboardBacklightPercent(int pct);
int keyboardBacklightPercent();

// 7. Real fwupd D-Bus / JSON Firmware Updates UI
struct FirmwareUpdateEntry {
    QString deviceId;
    QString deviceName;
    QString currentVersion;
    QString newVersion;
    QString changelog;
};

QList<FirmwareUpdateEntry> parseFwupdUpdatesJson(const QByteArray &json);
QStringList buildFwupdUpdateCommand(const QString &deviceId);

// 8. Pen / Stylus & Drawing Tablet Settings (Wacom / libinput)
struct StylusConfig {
    double pressureGamma = 1.0; // 0.5 (soft) .. 2.0 (firm)
    QString button1Action = "RightClick";
    QString button2Action = "Eraser";
    bool palmRejection = true;
    QString mappedMonitor = "Primary";
};

double evaluateStylusPressureCurve(double rawPressure, double gamma);
void saveStylusConfig(const StylusConfig &cfg);
StylusConfig loadStylusConfig();

// 9. Auto Screen Rotation & Tablet Mode (iio-sensor-proxy)
int orientationToRotationDegrees(const QString &iioOrientation); // normal->0, right-up->90, bottom-up->180, left-up->270
void setTabletModeEnabled(bool enabled);
bool isTabletModeEnabled();

// 10. Thunderbolt / USB4 Authorization (boltd D-Bus)
struct ThunderboltDevice {
    QString uuid;
    QString name;
    QString securityLevel; // "none", "user", "secure", "dponly"
    bool authorized = false;
};

QStringList buildBoltAuthorizeCommand(const QString &uuid);

// 11. External GPU (eGPU) Hot-Plug Safe Eject
QStringList buildEgpuSafeEjectCommand(const QString &pciAddress);

// 12. Printer Queue, Ink Levels & SANE Scanner App
struct PrintJobInfo {
    QString jobId;
    QString printer;
    QString owner;
    int sizeBytes = 0;
};

QList<PrintJobInfo> parseLpstatJobs(const QString &lpstatOutput);
QStringList buildCancelPrintJobCommand(const QString &jobId);
QStringList buildSaneScanCommand(const QString &format, int dpi, const QString &outputFile);

// 13. Color Calibration Wizard & ICC Profile Manager (colord)
QStringList buildColordAssignIccCommand(const QString &deviceId, const QString &iccPath);

} // namespace HardwarePro
