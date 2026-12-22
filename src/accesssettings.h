#pragma once
#include <QList>
#include <QString>
#include <QStringList>

class QWidget;

// Pages and cards of Instellingen for signing in, other people on this pc, the network and recovery
namespace AccessSettings {

QWidget *signInPinCard(QWidget *parent);   // PIN on the sign-in screen and for administrator prompts
QWidget *otherPeopleCards(QWidget *parent); // guest, kiosk and screen time
QWidget *vaultCard(QWidget *parent);       // folder behind a password
QWidget *safeModeCards(QWidget *parent);   // extra entries in the start menu of the pc
QWidget *proxyScriptCard(QWidget *parent); // PAC
QWidget *mobileCard(QWidget *parent);      // SIM card
QWidget *trustCards(QWidget *parent);      // public or private network
QWidget *windowsNextDoorPage();            // installing next to Windows with BitLocker
bool addVpnDialog(QWidget *parent);        // false when cancelled or no plugin is installed

// Age set by an administrator for the current user; 0 when there is none
int childAge();

// --- logic without widgets ---
struct ScreenTime {
    QString user;
    int minutes = 0; // per day, 0 = no limit
    int from = 0;    // hours; from == until: the whole day
    int until = 0;
    int age = 0;     // 0 = no age limit in the Store
};
QList<ScreenTime> parseScreenTime(const QString &text);
QString screenTimeFile(const QList<ScreenTime> &rules);
bool isValidSignInPin(const QString &pin); // 6 to 12 digits, not one digit repeated
bool isValidWebAddress(const QString &address);
QStringList installedVpnTypes(const QString &pluginDir);
// Arguments for nmcli; empty when a value is not usable
QStringList vpnArguments(const QString &type, const QString &name, const QString &server, const QString &user);

// Programs that are installed as root; exposed so they can be checked
QString pinCheckScript();
QString screenTimeScript();
QString kioskScript();
QString safeModeScript();

} // namespace AccessSettings
