#pragma once
#include <QWidget>
#include <QString>

namespace Network {

// Returns the active NetworkManager connection name (e.g. "Wired connection 1")
QString activeConnectionName();
// Wi-Fi QR payload ("WIFI:T:WPA;S:..;P:..;;") with \ ; , : " escaped
QString wifiQrEscape(const QString &text);
QString wifiQrPayload(const QString &ssid, const QString &password);

// Returns the primary local IPv4 address
QString localIpAddress();

// Toggles the first configured WireGuard/OpenVPN connection on or off
bool togglePrimaryVpn(bool enable);

// Subpages for Settings -> Netwerk en internet
QWidget *createWifiAdvancedSubpage(bool dark, QWidget *parent = nullptr);
QWidget *createHotspotSubpage(bool dark, QWidget *parent = nullptr);
QWidget *createVpnSubpage(bool dark, QWidget *parent = nullptr);
QWidget *createRemoteDesktopSubpage(bool dark, QWidget *parent = nullptr);

} // namespace Network
