#pragma once
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

class QWidget;
class QTimer;
class QDBusMessage;

// Pages and cards of Instellingen for hardware: headphones, docks, firmware, pens, sensors and wake-up
namespace DeviceSettings {

QWidget *soundCards(QWidget *parent);     // spatial sound and playing on two devices at once
QWidget *bluetoothCards(QWidget *parent); // LE Audio, hearing aids and nearby devices
QWidget *sensorCards(QWidget *parent);    // rotation and adaptive brightness
QWidget *wakeCards(QWidget *parent);      // wake-up through the network and USB
QWidget *connectedPage();                 // Thunderbolt, firmware and external graphics cards
QWidget *penPage();

void setSpatialSound(bool on); // also used by Snelle instellingen
bool spatialSound();
bool rotationLocked();
void setRotationLocked(bool locked);
void applyPenSettings();       // Wacom settings are lost at every login

// --- logic without widgets ---
QString spatialSoundConfig();  // PipeWire filter chain: each ear also hears the other channel, softer and later

struct BoltDevice {
    QString uuid;
    QString name;
    QString status; // "authorized", "connected" or "disconnected"
};
QList<BoltDevice> parseBoltctl(const QString &output);

// Control points of the Wacom pressure curve: gamma below 1 is a soft pen, above 1 a firm one
QStringList penCurve(double gamma);
QStringList penButton(const QString &action); // value for "xsetwacom set <pen> Button 2"
QStringList parsePens(const QString &xsetwacomDevices);

// Brightness in percent for the light around the screen
int brightnessForLux(double lux);
// Argument for xrandr --rotate; empty for a position the sensor does not know
QString xrandrRotation(const QString &sensorOrientation);
bool isConvertible(int chassisType); // tablets and laptops with a turning screen (SMBIOS type)
QString usbWakeRule();

} // namespace DeviceSettings

// Follows the position and light sensors (iio-sensor-proxy) while the settings ask for it, and
// looks now and then for new Bluetooth devices nearby
class DeviceWatcher : public QObject
{
    Q_OBJECT
public:
    explicit DeviceWatcher(QObject *parent = nullptr);

signals:
    void toastRequested(const QString &title, const QString &message);

private slots:
    void sensorChanged(const QDBusMessage &message);

private:
    void check();
    void claim(const QString &sensor, bool on);
    void readSensors();
    void rotate(const QString &orientation);
    void adaptBrightness(double lux);
    void lookForDevices();

    QTimer *m_timer = nullptr;
    QSet<QString> m_claimed;
    QString m_orientation;
    int m_brightness = -1;
    int m_ticks = 0;
    bool m_scanning = false;
};
