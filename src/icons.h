#pragma once
#include <QIcon>
#include <QColor>

namespace WinIcons {
// Colorful Fluent app & file icons
QIcon startLogo(int size = 32);
QIcon explorer(int size = 48);
QIcon folder(int size = 48);
QIcon fileDoc(int size = 48);
QIcon notepad(int size = 48);
QIcon calculator(int size = 48);
QIcon thisPc(int size = 48);
QIcon trash(int size = 48);
QIcon browser(int size = 48);
QIcon terminal(int size = 48);
QIcon settings(int size = 48);
QIcon store(int size = 48);
QIcon weather(int size = 24);
QIcon paint(int size = 48);          // Artist palette + brush (Paint)
QIcon taskManager(int size = 48);    // Window with live activity chart (Taakbeheer)
QIcon diskDrive(int size = 48);      // Drive with activity LED (Schijfbeheer / Lokale schijf)
QIcon account(int size = 24);        // Round avatar (Accounts)
QIcon personalize(int size = 24);    // Paint brush (Persoonlijke instellingen)
QIcon gaming(int size = 24);         // Gamepad (Gaming)
QIcon timeLanguage(int size = 24);   // Globe + clock (Tijd en taal)
QIcon privacyShield(int size = 24);  // Shield with check (Privacy en beveiliging)

// Central built-in app id -> icon mapping ("paint", "taskmgr", "disks", ...).
// Returns a folder icon for unknown ids.
QIcon forAppId(const QString &appId, int size = 34);

// Crisp thin-line Fluent UI icons (tintable for light/active states)
QIcon search(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon volume(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon soundMixer(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon network(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon bluetooth(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon airplane(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon nightLight(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon hotspot(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon accessibility(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon captions(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon share(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon castScreen(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon project(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon taskView(int size = 24, const QColor &ink = QColor("#1a1a1a"));
QIcon chevronUp(int size = 16, const QColor &ink = QColor("#1a1a1a"));
// How full the battery is; charging adds a small bolt
QIcon batteryLevel(int size, const QColor &ink, int percent, bool charging);
QIcon battery(int size = 20, const QColor &ink = QColor("#1a1a1a"));
QIcon bell(int size = 18, const QColor &ink = QColor("#1a1a1a"));
QIcon performance(int size = 20, const QColor &ink = QColor("#0067c0"));
QIcon userPerson(int size = 20, const QColor &ink = QColor("#52525b"));
QIcon fluentGlyph(const QString &key, int size = 18, const QColor &ink = QColor("#1a1a1a"));
} // namespace WinIcons
