#pragma once
#include <QWidget>
#include <QString>
#include <QList>

class QLabel;
class QProgressBar;
class QTimer;

struct HardwareDevice {
    QString category; // GPU, Netwerk / Wi-Fi, Audio, USB / Thunderbolt
    QString name;
    QString driverInUse;
    QString recommendedPkg;
};

namespace Hardware {
// Devices from the text of `lspci -nnk` (no process is started here)
QList<HardwareDevice> parsePciDevices(const QString &lspciOutput);
QStringList scanBluetoothBattery();
bool hasBatteryChargeLimit();
void setBatteryChargeLimit(int percent);
} // namespace Hardware

// Authentic Windows 11 Bottom-Center Frosted Acrylic OSD (Volume / Brightness / Caps Lock)
class OsdPopup : public QWidget
{
    Q_OBJECT
public:
    explicit OsdPopup(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void showLevel(const QString &iconText, const QString &label, int percent, const QSize &desktopSize);
    void showState(const QString &iconText, const QString &label, const QSize &desktopSize);

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    QLabel *m_icon = nullptr;
    QLabel *m_label = nullptr;
    QProgressBar *m_bar = nullptr;
    QLabel *m_val = nullptr;
    QTimer *m_hideTimer = nullptr;
    bool m_dark = false;
};

// Automatic Driver Manager (Stuurprogrammabeheer — NVIDIA, AMD, Wi-Fi, PipeWire, CUPS/SANE)
class DriverManagerApp : public QWidget
{
    Q_OBJECT
public:
    explicit DriverManagerApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

private:
    void refreshDevices();
    QWidget *m_listBox = nullptr;
    QLabel *m_status = nullptr;
    bool m_dark = false;
};
