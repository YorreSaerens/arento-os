#include "shellipc.h"
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFileInfo>
#include <QUrl>

ShellIpc::ShellIpc(QObject *parent)
    : QObject(parent)
{
}

bool ShellIpc::registerService()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    return bus.registerService(QString::fromLatin1(kService))
        && bus.registerObject(QString::fromLatin1(kPath), this, QDBusConnection::ExportAllSlots);
}

bool ShellIpc::isFileApp(const QString &appId)
{
    static const QStringList apps = {"notepad", "photos", "paint", "mediaplayer"};
    return apps.contains(appId);
}

QStringList ShellIpc::normalizeFileArgs(const QStringList &args, const QString &cwd)
{
    QStringList out;
    const QDir base(cwd.isEmpty() ? QDir::currentPath() : cwd);
    for (const QString &raw : args) {
        if (raw.isEmpty())
            continue;
        QString path = raw;
        if (raw.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
            const QUrl url(raw);
            if (!url.isLocalFile())
                continue;
            path = url.toLocalFile();
        } else if (raw.contains(QLatin1String("://"))) {
            out << raw; // netwerk-URI (bv. stream voor de mediaspeler)
            continue;
        }
        out << QDir::cleanPath(base.absoluteFilePath(path));
    }
    return out;
}

bool ShellIpc::forwardToRunningShell(const QString &appId, const QStringList &files)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    auto *iface = bus.interface();
    if (!iface || !iface->isServiceRegistered(QString::fromLatin1(kService)).value())
        return false;
    QDBusMessage msg = QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                                      QString::fromLatin1(kInterface), QStringLiteral("OpenApp"));
    msg << appId << files;
    const QDBusMessage reply = bus.call(msg, QDBus::Block, 5000);
    // A timeout does not withdraw the request: a busy shell still carries it out later, so opening
    // the app here as well would give two windows. Only when the shell is gone is it really lost.
    if (reply.type() == QDBusMessage::ErrorMessage
        && QDBusError(reply).type() == QDBusError::NoReply
        && iface->isServiceRegistered(QString::fromLatin1(kService)).value())
        return true;
    return reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()
        && reply.arguments().constFirst().toBool();
}

void ShellIpc::forwardToRunningShellAsync(const QString &appId, const QStringList &files, QObject *context,
                                          std::function<void(bool)> done)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (done) done(false);
        return;
    }
    // No registration check first (that would block): without a shell the call itself fails
    QDBusMessage msg = QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                                      QString::fromLatin1(kInterface), QStringLiteral("OpenApp"));
    msg << appId << files;
    msg.setAutoStartService(false);
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg, 5000), context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [context, done](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<bool> reply = *w;
        if (!reply.isError() || reply.error().type() != QDBusError::NoReply) {
            if (done) done(!reply.isError() && reply.value());
            return;
        }
        // NoReply: a busy shell still carries the request out later, but a shell that went away
        // does not (see forwardToRunningShell). Ask the bus which of the two it is.
        QDBusMessage ask = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
            QStringLiteral("org.freedesktop.DBus"), QStringLiteral("NameHasOwner"));
        ask << QString::fromLatin1(kService);
        auto *owner = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(ask, 5000), context);
        QObject::connect(owner, &QDBusPendingCallWatcher::finished, context, [done](QDBusPendingCallWatcher *o) {
            o->deleteLater();
            const QDBusPendingReply<bool> there = *o;
            if (done) done(!there.isError() && there.value());
        });
    });
}

bool ShellIpc::isKnownSetting(const QString &key)
{
    static const QStringList keys = {"theme", "wallpaper", "backgroundColor", "taskbarAlignment",
                                     "taskbarItems", "taskbarCombine", "taskbarMultiMonitor",
                                     "mica", "lock", "trayIcon", "textScale", "taskbarBehaviour", "proxyApply",
                                     "systemAction", "pinStart", "shortcut", "desktopIcons"};
    return keys.contains(key);
}

void ShellIpc::sendSetting(const QString &key, const QStringList &values, QObject *context,
                           std::function<void(bool)> done)
{
    auto bus = QDBusConnection::sessionBus();
    if (!isKnownSetting(key) || !bus.isConnected()) {
        if (done) done(false);
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                                      QString::fromLatin1(kInterface), QStringLiteral("ApplySetting"));
    msg << key << values;
    const QDBusPendingCall call = bus.asyncCall(msg, 3000);
    if (!done || !context)
        return;
    auto *watcher = new QDBusPendingCallWatcher(call, context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [done](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<bool> reply = *w;
        done(!reply.isError() && reply.value());
    });
}

bool ShellIpc::notify(const QString &appName, const QString &summary, const QString &body)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    msg << appName << uint(0) << QString() << summary << body << QStringList() << QVariantMap() << int(-1);
    return bus.send(msg);
}

bool ShellIpc::broadcastSnipFinished(bool captured, const QString &error)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    QDBusMessage msg = QDBusMessage::createSignal(QString::fromLatin1(kPath), QString::fromLatin1(kInterface),
                                                  QStringLiteral("SnipFinished"));
    msg << captured << error;
    return bus.send(msg);
}

bool ShellIpc::ApplySetting(const QString &key, const QStringList &values)
{
    if (!isKnownSetting(key))
        return false;
    const bool outer = m_refused; // a nested call must not wipe the outer verdict
    m_refused = false;
    emit settingRequested(key, values);
    const bool accepted = !m_refused;
    m_refused = outer;
    return accepted;
}

ThemeFollower::ThemeFollower(QObject *parent)
    : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        m_connected = bus.connect(QString(), QStringLiteral("/org/arento/Settings"),
                                  QStringLiteral("org.arento.Settings"), QStringLiteral("ThemeChanged"),
                                  this, SLOT(onThemeChanged(bool)));
    }
}

void ThemeFollower::onThemeChanged(bool dark)
{
    emit darkThemeChanged(dark);
}

bool ShellIpc::OpenApp(const QString &app, const QStringList &files)
{
    const QString id = app.trimmed().toLower();
    if (!isFileApp(id))
        return false;
    QStringList clean;
    for (const QString &f : files) {
        // Alleen absolute paden of netwerk-URI's; voorkomt verrassingen met de cwd van de shell.
        if (f.contains(QLatin1String("://")) || QFileInfo(f).isAbsolute())
            clean << f;
    }
    emit openAppRequested(id, clean);
    return true;
}

SnipFollower::SnipFollower(QObject *parent)
    : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        m_connected = bus.connect(QString(), QString::fromLatin1(ShellIpc::kPath),
                                  QString::fromLatin1(ShellIpc::kInterface), QStringLiteral("SnipFinished"),
                                  this, SLOT(onSnipFinished(bool,QString)));
    }
}

void SnipFollower::onSnipFinished(bool captured, const QString &error)
{
    emit snipFinished(captured, error);
}
