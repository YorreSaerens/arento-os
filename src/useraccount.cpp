#include "useraccount.h"

#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusObjectPath>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QImage>
#include <QPainter>
#include <QPainterPath>

#include <cstdio>
#include <grp.h>
#include <pwd.h>
#include <unistd.h>

namespace UserAccount {
namespace {

// Short-lived lookup of this user's AccountsService object (no system bus in tests/CI)
QDBusInterface *accountsUser()
{
    // Tests (and sandboxes) can keep the real account's AccountsService data untouched
    if (qEnvironmentVariableIsSet("ARENTO_NO_ACCOUNTS_SERVICE"))
        return nullptr;
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected())
        return nullptr;
    QDBusInterface mgr("org.freedesktop.Accounts", "/org/freedesktop/Accounts",
                       "org.freedesktop.Accounts", bus);
    if (!mgr.isValid())
        return nullptr;
    mgr.setTimeout(800);
    QDBusReply<QDBusObjectPath> path = mgr.call("FindUserById", qlonglong(getuid()));
    if (!path.isValid())
        return nullptr;
    auto *u = new QDBusInterface("org.freedesktop.Accounts", path.value().path(),
                                 "org.freedesktop.Accounts.User", bus);
    u->setTimeout(800);
    if (!u->isValid()) {
        delete u;
        return nullptr;
    }
    return u;
}

QString accountsProperty(const char *name)
{
    QScopedPointer<QDBusInterface> u(accountsUser());
    return u ? u->property(name).toString() : QString();
}

QByteArray fileHash(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(&f);
    return h.result();
}

} // namespace

QString userName()
{
    if (const passwd *pw = getpwuid(getuid()); pw && pw->pw_name && *pw->pw_name)
        return QString::fromLocal8Bit(pw->pw_name);
    const QString env = qEnvironmentVariable("USER");
    return env.isEmpty() ? QStringLiteral("Gebruiker") : env;
}

QString chooseDisplayName(const QString &accountsRealName, const QString &gecos, const QString &login)
{
    if (!accountsRealName.trimmed().isEmpty())
        return accountsRealName.trimmed();
    const QString full = gecos.section(QLatin1Char(','), 0, 0).trimmed();
    if (!full.isEmpty())
        return full;
    return login.isEmpty() ? QStringLiteral("Gebruiker") : login;
}

QString displayName()
{
    QString gecos;
    if (const passwd *pw = getpwuid(getuid()); pw && pw->pw_gecos)
        gecos = QString::fromLocal8Bit(pw->pw_gecos);
    return chooseDisplayName(accountsProperty("RealName"), gecos, userName());
}

bool isAdministrator()
{
    gid_t groups[128];
    int n = 128;
    const passwd *pw = getpwuid(getuid());
    if (!pw || getgrouplist(pw->pw_name, pw->pw_gid, groups, &n) < 0)
        return false;
    for (int i = 0; i < n; ++i) {
        if (const group *g = getgrgid(groups[i])) {
            const QByteArray name(g->gr_name);
            if (name == "sudo" || name == "wheel" || name == "admin")
                return true;
        }
    }
    return false;
}

QString accountTypeLabel()
{
    return QStringLiteral("Lokaal account");
}

bool isSkeletonDefault(const QString &path, const QString &skelDir)
{
    const QByteArray mine = fileHash(QFileInfo(path).canonicalFilePath());
    if (mine.isEmpty())
        return false;
    for (const QString &name : {QStringLiteral(".face"), QStringLiteral(".face.icon")}) {
        const QString skel = QFileInfo(QDir(skelDir).filePath(name)).canonicalFilePath();
        if (!skel.isEmpty() && fileHash(skel) == mine)
            return true;
    }
    return false;
}

QString pickPicture(const QStringList &candidates, const QString &skelDir)
{
    for (const QString &path : candidates) {
        if (path.isEmpty() || !QFileInfo(path).isFile())
            continue;
        if (QImage(path).isNull())
            continue;
        if (isSkeletonDefault(path, skelDir))
            continue; // the distribution's logo, never chosen by the user
        return path;
    }
    return {};
}

QString picturePath()
{
    QStringList candidates;
    candidates << accountsProperty("IconFile") << QDir::homePath() + "/.face" << QDir::homePath() + "/.face.icon"
               << QStringLiteral("/var/lib/AccountsService/icons/") + userName();
    return pickPicture(candidates);
}

QPixmap circular(const QPixmap &src, int size)
{
    if (src.isNull())
        return {};
    const QPixmap scaled = src.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QPixmap out(size, size);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addEllipse(0, 0, size, size);
    p.setClipPath(clip);
    p.drawPixmap((size - scaled.width()) / 2, (size - scaled.height()) / 2, scaled);
    return out;
}

QPixmap defaultAvatar(int size, bool dark)
{
    // Windows 11's default account picture: a grey disc with a lighter head-and-shoulders figure
    QPixmap out(size, size);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor disc = dark ? QColor(0x5d, 0x61, 0x68) : QColor(0xc9, 0xcd, 0xd3);
    const QColor figure = dark ? QColor(0xb4, 0xb8, 0xbf) : QColor(0xf5, 0xf6, 0xf8);
    QPainterPath circle;
    circle.addEllipse(0, 0, size, size);
    p.fillPath(circle, disc);
    p.setClipPath(circle);
    p.setPen(Qt::NoPen);
    p.setBrush(figure);
    const qreal s = size;
    p.drawEllipse(QRectF(s * 0.32, s * 0.18, s * 0.36, s * 0.36));     // head
    p.drawEllipse(QRectF(s * 0.17, s * 0.60, s * 0.66, s * 0.62));     // shoulders
    return out;
}

QPixmap avatar(int size, bool dark)
{
    const QString path = picturePath();
    if (!path.isEmpty()) {
        const QPixmap pic = circular(QPixmap(path), size);
        if (!pic.isNull())
            return pic;
    }
    return defaultAvatar(size, dark);
}

bool setDisplayName(const QString &name, QString *error)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        if (error) *error = QStringLiteral("Voer een naam in.");
        return false;
    }
    if (trimmed == displayName())
        return true;
    QScopedPointer<QDBusInterface> u(accountsUser());
    if (!u) {
        if (error)
            *error = QStringLiteral("De naam kon niet worden gewijzigd: de accountservice is niet beschikbaar. "
                                    "Gebruik de huidige naam of probeer het later opnieuw.");
        return false;
    }
    const QDBusMessage reply = u->call("SetRealName", trimmed);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        if (error)
            *error = QStringLiteral("De naam kon niet worden gewijzigd (%1).").arg(reply.errorMessage());
        return false;
    }
    return true;
}

bool setPicture(const QString &imagePath, QString *error)
{
    const QImage img(imagePath);
    if (img.isNull()) {
        if (error) *error = QStringLiteral("Dit bestand is geen afbeelding.");
        return false;
    }
    // ~/.face: what lightdm and other session tools read; square PNG like Windows' crop
    const int side = qMin(img.width(), img.height());
    const QImage square = img.copy((img.width() - side) / 2, (img.height() - side) / 2, side, side)
                              .scaled(448, 448, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const QString face = QDir::homePath() + "/.face";
    // Write a separate temporary file and rename it over ~/.face only when complete: a full disk
    // keeps the old picture, and a ~/.face symlink is replaced itself, never the file it points to
    QTemporaryFile tmp(QDir::homePath() + "/.face-XXXXXX");
    bool written = tmp.open() && square.save(&tmp, "PNG") && tmp.flush();
    tmp.close();
    // QTemporaryFile is 0600; the greeter (LightDM) must be able to read ~/.face like before
    if (written)
        written = tmp.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                     | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    if (written)
        written = ::rename(QFile::encodeName(tmp.fileName()).constData(), QFile::encodeName(face).constData()) == 0;
    if (!written) {
        if (error) *error = QStringLiteral("De foto kon niet worden opgeslagen.");
        return false;
    }
    tmp.setAutoRemove(false); // renamed away: nothing left to remove
    const QString icon = QDir::homePath() + "/.face.icon";
    if (QFileInfo(icon).symLinkTarget() != QFileInfo(face).absoluteFilePath()) {
        QFile::remove(icon);
        QFile::link(face, icon);
    }
    // AccountsService feeds the sign-in screen; its IconFile also wins in picturePath()
    QScopedPointer<QDBusInterface> u(accountsUser());
    if (u) {
        const QDBusMessage reply = u->call("SetIconFile", face);
        if (reply.type() == QDBusMessage::ErrorMessage) {
            if (error)
                *error = QStringLiteral("De foto is opgeslagen, maar het aanmeldscherm kon niet worden bijgewerkt (%1).")
                             .arg(reply.errorMessage());
            return false;
        }
    }
    return true;
}

} // namespace UserAccount
