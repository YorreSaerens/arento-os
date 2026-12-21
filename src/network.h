#pragma once
#include <QList>
#include <QWidget>
#include <QString>

#include <QStringList>

#include <functional>

class QDialog;

namespace Network {

// Outgoing RDP client to use: "xfreerdp", "remmina" or "xfreerdp3" (empty when none).
// Remmina goes before xfreerdp3 because it has a graphical sign-in.
QString pickRdpClient(const std::function<bool(const QString &)> &isInstalled);

// FreeRDP asks for the user name, password (NLA) and certificate trust on its terminal, so it
// runs on a PTY in a window of its own. The window closes when the client exits cleanly and
// stays open with the client's messages otherwise. Returns nullptr when it cannot be started.
QDialog *startRdpTerminal(const QStringList &command, const QString &host);

// Returns the primary local IPv4 address
QString localIpAddress();

// Wi-Fi QR payload ("WIFI:T:WPA;S:..;P:..;;") with \ ; , : " escaped
QString wifiQrEscape(const QString &text);
QString wifiQrPayload(const QString &ssid, const QString &password);

// Toggles the first configured WireGuard/OpenVPN connection on or off
// asynchronous (nmcli); onDone tells whether a VPN profile exists
void togglePrimaryVpn(bool enable, QObject *context, std::function<void(bool found)> onDone = {});

struct SavedWifi {
    QString name;
    QString uuid;
    bool autoConnect = true;
};
// Wi-Fi rows of `nmcli -t -f NAME,UUID,TYPE,AUTOCONNECT connection show`
QList<SavedWifi> parseSavedWifi(const QString &nmcliOutput);

// Subpages for Settings -> Netwerk en internet
QWidget *createWifiAdvancedSubpage(bool dark, QWidget *parent = nullptr);
QWidget *createHotspotSubpage(bool dark, QWidget *parent = nullptr);
QWidget *createVpnSubpage(bool dark, QWidget *parent = nullptr);
QWidget *createRemoteDesktopSubpage(bool dark, QWidget *parent = nullptr);

} // namespace Network
