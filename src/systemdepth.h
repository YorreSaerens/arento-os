#pragma once
#include <QDialog>
#include <QList>
#include <QMap>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QWidget>

namespace SystemDepth {

// ============================================================================
// 1. Visual Multi-Monitor Arrangement + Identify + Rotation + Clone/Extend + Hz
// ============================================================================
struct MonitorConfig {
    QString name;       // e.g. "HDMI-1", "DP-1"
    int x = 0;
    int y = 0;
    int width = 1920;
    int height = 1080;
    int rotation = 0;   // 0, 90, 180, 270
    double refreshHz = 60.0;
    QList<double> availableHz = {60.0, 75.0, 120.0, 144.0};
    bool primary = false;
    bool mirrorOfPrimary = false;
};

QList<MonitorConfig> detectMonitors();
QStringList buildXrandrArgs(const QList<MonitorConfig> &monitors, bool cloneMode = false);
void applyMonitorConfigs(const QList<MonitorConfig> &monitors, bool cloneMode = false);
void showMonitorIdentifyOverlays(const QList<MonitorConfig> &monitors, int durationMs = 2500);

class MonitorArrangementWidget : public QWidget
{
    Q_OBJECT
public:
    explicit MonitorArrangementWidget(const QList<MonitorConfig> &monitors, QWidget *parent = nullptr);
    void setMonitors(const QList<MonitorConfig> &monitors);
    QList<MonitorConfig> monitors() const { return m_monitors; }
    int selectedIndex() const { return m_selected; }
    void selectMonitor(int idx);

signals:
    void monitorSelected(int index);
    void arrangementChanged(const QList<MonitorConfig> &monitors);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QRectF monitorWidgetRect(int idx) const;
    QList<MonitorConfig> m_monitors;
    int m_selected = 0;
    int m_dragging = -1;
    QPoint m_dragStartPos;
    QPoint m_dragOrigMonitorPos;
};

// ============================================================================
// 2, 3, 4. PipeWire RNNoise / Voice Clarity, Per-App Audio Routing, Spatial + Balance + Test
// ============================================================================
struct AudioAppStream {
    int id = 0;
    QString appName;
    QString deviceName;
    bool isInput = false;
};

enum class SpatialAudioMode { Off = 0, VirtualHrtf = 1, Surround71 = 2 };

struct AudioDeviceInfo {
    QString id;
    QString description;
    bool isInput = false;
};

QString generatePipeWireVoiceClarityConfig(bool rnnoiseEnabled, bool echoCancelEnabled);
bool applyPipeWireVoiceClarity(bool rnnoiseEnabled, bool echoCancelEnabled);
bool isRnnoiseEnabled();
bool isEchoCancelEnabled();

// `pactl list sinks|sources` (LC_ALL=C) -> devices with the name people know them by
QList<AudioDeviceInfo> parseAudioDevices(const QString &pactlList, bool inputs);
QList<AudioDeviceInfo> listAudioDevices(bool inputs);
QList<AudioAppStream> listPerAppAudioStreams();
bool routeAppAudioStream(int streamId, const QString &targetDevice, bool isInput);

void setSpatialAudioMode(SpatialAudioMode mode);
SpatialAudioMode spatialAudioMode();
void setAudioBalance(int balance); // -100 (left) .. 0 (center) .. +100 (right)
int audioBalance();
QStringList buildChannelTestCommand(const QString &channelName);
void testSpeakerChannel(const QString &channelName);

// ============================================================================
// 5, 6. Bluetooth Codecs (SBC/AAC/aptX/aptX HD/LDAC/LC3) + LE Audio / Hearing Aid + Swift Pair
// ============================================================================
QStringList supportedBluetoothCodecs();
void setPreferredBluetoothCodec(const QString &codec);
QString preferredBluetoothCodec();
void setBluetoothLeAudioEnabled(bool enabled);
bool isBluetoothLeAudioEnabled();
void setHearingAidSupportEnabled(bool enabled);
bool isHearingAidSupportEnabled();
void setSwiftPairEnabled(bool enabled);
bool isSwiftPairEnabled();

class SwiftPairMonitor : public QObject
{
    Q_OBJECT
public:
    explicit SwiftPairMonitor(QObject *parent = nullptr);
    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }
    void simulateNearbyDevice(const QString &name, const QString &mac, int rssi);

signals:
    void nearbyPairableDeviceFound(const QString &name, const QString &mac, int rssi);

private:
    bool m_enabled = false;
    QStringList m_seenMacs;
};

// ============================================================================
// 7, 8, 9, 10. PAM-PIN (Brute-force + TPM2), Howdy IR + Dark Room Brightness, FIDO2, Dynamic Lock
// ============================================================================
QString generatePamPinScript(bool tpmBound);
QString generatePamExecConfigLine();
bool setUserPin(const QString &user, const QString &pin, bool tpmBound);
bool verifyUserPin(const QString &user, const QString &pin, int *lockoutSecondsOut = nullptr);
void resetPinLockout(const QString &user);
bool hasTpm2Device();

void setHowdyEnabled(bool enabled);
bool isHowdyEnabled();
void setDarkRoomBrightnessEnabled(bool enabled);
bool isDarkRoomBrightnessEnabled();
int computeDarkRoomBoostPercent(int currentAmbientLux);
void triggerDarkRoomBrightnessBoost();

bool isFido2KeyEnrolled();
QString fido2KeysFilePath();

class Fido2EnrollDialog : public QDialog
{
    Q_OBJECT
public:
    explicit Fido2EnrollDialog(bool dark, QWidget *parent = nullptr);
};

class DynamicLockMonitor : public QObject
{
    Q_OBJECT
public:
    explicit DynamicLockMonitor(QObject *parent = nullptr);
    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }
    void setPairedPhoneMac(const QString &mac);
    QString pairedPhoneMac() const { return m_phoneMac; }
    void setGraceSeconds(int seconds) { m_graceSeconds = qMax(5, seconds); }
    int graceSeconds() const { return m_graceSeconds; }
    void reportDevicePresence(bool inRange);
    bool isGraceCountdownActive() const { return m_graceTimer.isActive(); }

signals:
    void autoLockTriggered();
    void presenceChanged(bool inRange);

private:
    bool m_enabled = false;
    QString m_phoneMac;
    int m_graceSeconds = 30;
    QTimer m_graceTimer;
};

// ============================================================================
// 11. Family Accounts & Ephemeral Guest Account
// ============================================================================
struct ChildAccountConfig {
    QString username;
    int dailyLimitMinutes = 120;
    int allowedStartHour = 8;
    int allowedEndHour = 20;
};

QString generateGuestSessionScript();
bool isGuestAccountEnabled();
void setGuestAccountEnabled(bool enabled);
void saveChildAccountConfig(const ChildAccountConfig &cfg);
ChildAccountConfig loadChildAccountConfig(const QString &username);
QStringList listChildAccounts();
bool isChildWithinAllowedHours(const ChildAccountConfig &cfg, int currentHour);

// ============================================================================
// 12, 13, 14. World Timezone Map, Custom NTP, Regional Formats, IBus/Fcitx5, Live Language Switch
// ============================================================================
class WorldTimezoneMapWidget : public QWidget
{
    Q_OBJECT
public:
    explicit WorldTimezoneMapWidget(const QString &currentTz = "Europe/Brussels", QWidget *parent = nullptr);
    void setSelectedTimezone(const QString &tz);
    QString selectedTimezone() const { return m_selectedTz; }

signals:
    void timezoneSelected(const QString &tz);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    struct TzPin { QString id; QString label; double lon; double lat; };
    QPointF pointFor(double lon, double lat) const;
    QList<TzPin> m_pins;
    QString m_selectedTz;
};

QString generateTimesyncdConfig(const QStringList &ntpServers);
void setCustomNtpServers(const QStringList &ntpServers);
QStringList customNtpServers();

struct RegionalFormat {
    int firstDayOfWeek = 1; // 1=Monday, 7=Sunday
    QString shortDateFormat = "dd-MM-yyyy";
    QString longDateFormat = "dddd d MMMM yyyy";
    QString decimalSeparator = ",";
    QString currencySymbol = "\u20AC";
};

void saveRegionalFormat(const RegionalFormat &fmt);
RegionalFormat loadRegionalFormat();
QString formatSampleCurrency(double amount, const RegionalFormat &fmt);

struct InputMethodSpec {
    QString id;
    QString label;
    QString ibusEngine;
    QString fcitxEngine;
};

QList<InputMethodSpec> availableInputMethods();
void setInputMethodFramework(const QString &fw); // "ibus" or "fcitx5"
QString inputMethodFramework();
void setEnabledInputMethods(const QStringList &ids);
QStringList enabledInputMethods();

class LanguageManager : public QObject
{
    Q_OBJECT
public:
    static LanguageManager &instance();
    void setLanguage(const QString &langCode); // "nl_NL", "en_US", "fr_FR", "de_DE", "es_ES"
    QString currentLanguage() const { return m_lang; }
    QString translate(const QString &key) const;

signals:
    void languageChanged(const QString &langCode);

private:
    explicit LanguageManager(QObject *parent = nullptr);
    QString m_lang = "nl_NL";
};

// ============================================================================
// 15. Granular Per-App Permissions (24H2/25H2: xdg-desktop-portal + flatpak override)
// ============================================================================
enum class AppPermission {
    Camera = 0,
    Microphone = 1,
    Location = 2,
    Notifications = 3,
    Background = 4,
    Filesystem = 5,
    Network = 6
};

struct AppPermissionEntry {
    QString appId;
    QString displayName;
    QMap<AppPermission, bool> grants;
};

QString permissionKey(AppPermission p);
QString permissionLabel(AppPermission p);
QStringList buildFlatpakOverrideArgs(const QString &appId, AppPermission perm, bool granted);
QList<AppPermissionEntry> listInstalledPermissionApps();
void setAppPermission(const QString &appId, AppPermission perm, bool granted);
bool isAppPermissionGranted(const QString &appId, AppPermission perm);

} // namespace SystemDepth
