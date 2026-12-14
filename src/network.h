#pragma once
#include <QWidget>
#include <QString>

#include <functional>

namespace Network {

// Outgoing RDP client to use: "xfreerdp", "remmina" or "xfreerdp3" (empty when none).
// Remmina goes before xfreerdp3 because it can ask for the password without a terminal.
QString pickRdpClient(const std::function<bool(const QString &)> &isInstalled);

// Returns the active NetworkManager connection name (e.g. "Wired connection 1")
QString activeConnectionName();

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
