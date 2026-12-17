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
// 5. Laptop Backlight via systemd-logind D-Bus (with xrandr fallback)
// ============================================================================
bool setBacklightBrightness(int percent); // 10..100

} // namespace SysBackends
