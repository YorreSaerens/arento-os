#pragma once
#include <QWidget>
#include <QString>

namespace Network {

// Returns the active NetworkManager connection name (e.g. "Wired connection 1")
QString activeConnectionName();

// Returns the primary local IPv4 address
QString localIpAddress();

// Toggles the first configured WireGuard/OpenVPN connection on or off
void togglePrimaryVpn(bool enable, QObject *context); // asynchronous (nmcli)

// Subpages for Settings -> Netwerk en internet
QWidget *createWifiAdvancedSubpage(bool dark, QWidget *parent = nullptr);
QWidget *createHotspotSubpage(bool dark, QWidget *parent = nullptr);
QWidget *createVpnSubpage(bool dark, QWidget *parent = nullptr);
QWidget *createRemoteDesktopSubpage(bool dark, QWidget *parent = nullptr);

} // namespace Network
