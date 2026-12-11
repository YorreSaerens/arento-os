#pragma once
#include <QPixmap>
#include <QString>
#include <QStringList>

// The signed-in account as Windows shows it everywhere (Start, Settings, lock screen):
// full name, "Lokaal account", and the account picture or the grey default silhouette.
namespace UserAccount {

QString userName();
// AccountsService RealName, else the GECOS full name, else the login name
QString displayName();
QString chooseDisplayName(const QString &accountsRealName, const QString &gecos, const QString &login);
bool isAdministrator(); // member of sudo/wheel/admin
QString accountTypeLabel(); // "Lokaal account" (Windows' wording for a non-Microsoft account)

// The picture the user chose, or empty: AccountsService IconFile, ~/.face, ~/.face.icon,
// /var/lib/AccountsService/icons/<user>. A byte-identical copy of the distribution's
// /etc/skel/.face (Debian's logo) is not a chosen picture.
QString picturePath();
QString pickPicture(const QStringList &candidates, const QString &skelDir = QStringLiteral("/etc/skel"));
bool isSkeletonDefault(const QString &path, const QString &skelDir = QStringLiteral("/etc/skel"));

// Circular account picture of size x size, or the Windows default silhouette
QPixmap avatar(int size, bool dark);
QPixmap defaultAvatar(int size, bool dark);
QPixmap circular(const QPixmap &src, int size);

// Use a new picture: copied to ~/.face and set as AccountsService IconFile when available
bool setPicture(const QString &imagePath, QString *error = nullptr);

// Sets the account's full name (AccountsService RealName), which displayName() returns.
// true without a change when the name is already the display name.
bool setDisplayName(const QString &name, QString *error = nullptr);

} // namespace UserAccount
