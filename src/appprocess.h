#pragma once
#include <QSize>
#include <QString>
#include <QStringList>

// Built-in apps in their own process (`arento --app=<id> --standalone`).
//
// Like Windows apps next to Explorer.exe: each app is a real top-level X11
// window that Openbox manages, and it keeps running (with unsaved work) when
// the shell crashes or is restarted by the watchdog.
//
// The window gets WM_CLASS "arento-<id>" (via QCoreApplication::applicationName),
// so the shell's X11 tracker can map it back to the app id for the taskbar icon,
// the "app is open" indicator on pinned buttons and Alt+Tab.
namespace AppProcess {

// Apps that work on their own: they need no signals from or to the Desktop.
bool supportsSeparateProcess(const QString &appId);

// Settings key "apps/separateProcesses" (default on). ARENTO_INPROCESS_APPS=1 turns it off.
bool enabled();

// Command-line arguments for the child process (without the program path).
QStringList arguments(const QString &appId, const QStringList &files = {}, const QString &dir = {});

// Starts the app as its own process. false = not supported, turned off or failed
// to start; the caller then opens the app inside the shell as before.
bool launch(const QString &appId, const QStringList &files = {}, const QString &dir = {});

// True inside an `arento --app=<id>` process (not the shell itself)
bool isAppProcess();

QString windowClassFor(const QString &appId);              // "notepad" -> "arento-notepad"
QString appIdFromWindowClass(const QString &wmClass);      // "arento-notepad" -> "notepad", else ""

struct WindowInfo
{
    QString title;
    QSize size;
};
// Title and first size of the standalone window (the same as inside the shell).
WindowInfo windowInfo(const QString &appId);

} // namespace AppProcess
