#pragma once
#include <QString>
#include <QStringList>
#include <QList>
#include <QObject>
#include <functional>

namespace SysBackends {

// ============================================================================
// 1. BlueZ D-Bus (org.bluez + org.bluez.Battery1 + PIN Confirmation)
// ============================================================================
struct BluetoothDevice {
    QString objectPath;
    QString address;
    QString name;
    QString icon;
    bool paired = false;
    bool connected = false;
    int batteryPct = -1; // -1 if Battery1 interface absent
};

QList<BluetoothDevice> listBluezDevices(); // blocks up to 1.2 s; prefer the async variant
// ctx must not be null; cb is not called once ctx is gone
void listBluezDevicesAsync(QObject *ctx, std::function<void(const QList<BluetoothDevice> &)> cb);
bool bluezPairWithPinConfirm(const BluetoothDevice &dev, QWidget *parent = nullptr);
bool bluezConnect(const QString &objectPath, bool connect);
bool bluezSetPowered(bool on);

// ============================================================================
// 2. PipeWire / PulseAudio Per-App Audio Mixer & Microphone Test
// ============================================================================
struct AppAudioStream {
    int index = -1;
    QString appName;
    int volumePct = 100;
    bool muted = false;
};

QList<AppAudioStream> parseSinkInputs(const QString &pactlOutput);
void listAppAudioStreamsAsync(QObject *ctx, std::function<void(const QList<AppAudioStream> &)> cb);
void setAppStreamVolume(int index, int volumePct);
void setAppStreamMuted(int index, bool muted);
void runMicrophoneTestAsync(QObject *ctx, std::function<void(const QString &status)> onStatus);

// ============================================================================
// 3. AccountsService D-Bus (org.freedesktop.Accounts)
// ============================================================================
struct SystemUser {
    QString objectPath;
    QString userName;
    QString realName;
    QString iconFile;
    bool isAdmin = false;
};

QList<SystemUser> listAccountsServiceUsers();
bool setUserProfileIcon(const QString &userObjPath, const QString &iconPath);
// Single label or FQDN, at most 64 characters (Linux HOST_NAME_MAX)
bool isValidHostName(const QString &name);
// Account name shape accepted by createSystemUser()
bool isValidUserName(const QString &name);
bool createSystemUser(const QString &userName, const QString &realName, bool isAdmin, QWidget *parent = nullptr);

// ============================================================================
// 4. NetworkManager D-Bus + Captive Portal + Inline Wi-Fi + Samba Sharing
// ============================================================================
struct WifiEntry {
    bool inUse = false;
    QString ssid;
    int signal = 0;
    QString security;
};

void connectWifiWithSecret(const QString &ssid, const QString &password, bool hidden = false);

enum class ConnectivityState { Unknown, None, Portal, Limited, Full };
ConnectivityState queryNmConnectivity();
bool isMeteredConnection();
// Splits a single `nmcli -t` line on unescaped ':' delimiters and unescapes '\:' / '\\'.
QStringList splitNmcliTerse(const QString &line);
QList<WifiEntry> parseNmcliWifi(const QString &output);
void scanWifiAsync(QObject *ctx, std::function<void(const QList<WifiEntry> &)> cb);
// Tests: scanWifiAsync() delivers a copy of *nets (still asynchronously) instead of running
// nmcli; nullptr restores the real scan.
void setWifiScanResultForTests(const QList<WifiEntry> *nets);
bool shareFolderSamba(const QString &folderPath, const QString &shareName, QString *errOut = nullptr);

// ============================================================================
// Night light (all outputs) and keyboard layout, shared by Settings and Quick Settings
// ============================================================================
QString nightLightGamma(int strengthPct); // xrandr --gamma value for a strength of 10..95
bool nightLightEnabled();
int nightLightStrength();
// Applies to every connected output and persists display/nightlight (+Strength when >= 0)
void setNightLight(bool on, int strengthPct = -1);
void restoreNightLight(); // at shell start
// xkb layout code such as "be" or "us": setxkbmap on X11, labwc environment on Wayland
bool isValidKeyboardLayout(const QString &xkb);
bool applyKeyboardLayout(const QString &xkb);
QString savedKeyboardLayout();
QString activeKeyboardLayout();
QString keyboardLayoutLabel(const QString &xkb);
// kind: "wifi" or "bluetooth"
bool radioHardwarePresent(const QString &kind);
void setRadioHardwareForTests(bool present);
bool hasBacklight();

// ============================================================================
// 5. Laptop Backlight via systemd-logind D-Bus (with xrandr fallback)
// ============================================================================
bool setBacklightBrightness(int percent); // 10..100

// ============================================================================
// 6. Radios, energy saver and mobile hotspot (shared by Quick Settings and Settings)
// ============================================================================
// Parses "nmcli -t -f WIFI,WWAN radio" (C locale), e.g. "enabled:disabled".
bool parseNmcliRadio(const QString &output, bool *wifi, bool *wwan);
bool wifiRadioEnabled();    // false when NetworkManager cannot be asked
bool airplaneModeEnabled(); // every NetworkManager radio is off
bool bluetoothPowered();
void setAirplaneMode(bool on);

bool powerSaverEnabled();
void setPowerSaver(bool on);

// NetworkManager's own name for the profile made by "nmcli dev wifi hotspot"
// Active hotspot profile, asynchronously (ok == false: detection failed)
void queryHotspot(QObject *ctx, std::function<void(bool ok, const QString &uuid)> onDone);
// Starts (re-using the saved profile and its password) or stops the hotspot; onDone gets
// false when NetworkManager refused (no Wi-Fi adapter, no permission, nmcli missing).
void setHotspot(bool on, QObject *ctx, std::function<void(bool ok)> onDone);

// ============================================================================
// 7. Projection (Win + P): PC screen only / duplicate / extend / second screen only
// ============================================================================
enum class Projection { PcOnly, Duplicate, Extend, SecondOnly };
// Connected output names from "xrandr --query", the primary (else first) one first.
QStringList parseConnectedOutputs(const QString &xrandrQuery);
// xrandr arguments for two or more outputs; empty when there is no second screen.
QStringList projectionArgs(Projection mode, const QStringList &outputs);

// ============================================================================
// 8. System proxy
// ============================================================================
// Accepts "host:port" or "http://host:port"; only plain host names / addresses.
bool parseProxyUrl(const QString &text, QString *host, int *port);
// Contents of ~/.config/arento/proxy.env (sourced by the session scripts).
QString proxyEnvFile(const QString &host, int port);
// Empty text switches the proxy off. Returns false (and changes nothing) on invalid input.
bool applySystemProxy(const QString &text);

} // namespace SysBackends
