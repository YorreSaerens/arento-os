#pragma once
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTime>
#include <functional>

class QWidget;
class QTimer;
namespace SystemDepth { class DynamicLockMonitor; }

// Extra pages and cards of Instellingen. Each function returns a widget that uses the style
// names of SettingsApp ("card", "cardTitle", "secondaryBtn", ...) and never blocks the GUI.
namespace SettingsExtra {

QWidget *powerCards(QWidget *parent);          // timers on battery, sleep, power button and lid
QWidget *connectionsPage();                    // IP address, DNS, metered and private address per network
QWidget *enterpriseWifiPage();                 // 802.1X (eduroam)
QWidget *firewallRulesPage();
QWidget *dynamicLockCard(QWidget *parent);
QWidget *passwordCard(QWidget *parent);
QWidget *slideshowCard(QWidget *parent);
QWidget *desktopIconsPage();                  // which system icons, and their pictures
QWidget *screenWallpaperCard(QWidget *parent); // only with more than one screen, else null
QWidget *themeScheduleCard(QWidget *parent);
QWidget *fontInstallCard(QWidget *parent);
QWidget *regionCard(QWidget *parent);
QWidget *timeServerCard(QWidget *parent);
QWidget *extraClocksCard(QWidget *parent);
QWidget *driveHealthPage();
QWidget *scannerPage();
QWidget *addPrinterCard(QWidget *parent, const std::function<void()> &onAdded);
QWidget *appListCard(QWidget *parent);         // export and import the list of apps
QWidget *webAppCard(QWidget *parent);

// --- logic without widgets ---
bool isIpv4(const QString &text);
bool isIpv4WithPrefix(const QString &text);    // 192.168.1.20/24
// "ipv4.method:manual" lines of nmcli -t -e no
QHash<QString, QString> parseNmcliFields(const QString &output);
struct Ipv4Settings {
    bool manual = false;
    QString address; // with prefix
    QString gateway;
    QString dns;     // separated by spaces or commas
};
// Arguments after "nmcli connection modify uuid X"; empty with *error set when something is wrong
QStringList ipv4ModifyArgs(const Ipv4Settings &settings, QString *error);
struct FirewallRule {
    int number = 0;
    QString text; // the whole line, to check that the number still means the same rule
};
QList<FirewallRule> parseUfwRules(const QString &output);
// "ufw allow 8080/tcp"; empty for an invalid port
QStringList ufwAddArgs(bool allow, const QString &port, const QString &protocol);
// Dark between from and to, also when that passes midnight
bool isDarkAt(const QTime &now, const QTime &from, const QTime &to);
QString nextPicture(const QStringList &pictures, const QString &current);
QString localeEnv(const QString &locale);      // empty for a name that is not a locale
// 1 = switch energy saving on, 0 = off again, -1 = leave it
int autoSaverStep(bool onBattery, int percent, int limit, bool saverOn, bool startedByUs);
bool sleepIsDue(qint64 idleMs, int minutes, bool inhibited);
// Second line(s) for the tooltip of the clock: "Tokio 21:05"
QStringList extraClockLines(const QDateTime &now, const QStringList &zones);

} // namespace SettingsExtra

// Work of the shell that follows the clock: light/dark on a schedule, the slideshow and
// locking when the phone leaves.
class PersonalSchedule : public QObject
{
    Q_OBJECT
public:
    explicit PersonalSchedule(QObject *parent = nullptr);
    void showNextPicture(); // now, whatever the interval says

signals:
    void darkThemeWanted(bool dark);
    void wallpaperWanted(const QString &path);
    void lockWanted();

private:
    void check();
    void checkTheme();
    void checkSlideshow();
    void loadNextPicture(const QString &folder);
    void checkPhone();
    void checkBattery();

    QTimer *m_timer = nullptr;
    SystemDepth::DynamicLockMonitor *m_phoneLock = nullptr;
    int m_lastDark = -1; // -1: not decided yet
    bool m_phoneSeen = false;
    bool m_askingPhone = false;
    bool m_listing = false;
    bool m_savingPower = false; // switched on by checkBattery, so it may also switch it off
};
