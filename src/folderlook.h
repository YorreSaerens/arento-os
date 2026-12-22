#pragma once
#include <QIcon>
#include <QString>

// "Aanpassen" of a folder: another colour or an own picture instead of the yellow folder icon.
// GUI thread only. The choice belongs to the path and is kept in the settings of the user.
namespace FolderLook {

// "#rrggbb", the path of a picture, or empty for the ordinary icon
QString look(const QString &folder);
void setLook(const QString &folder, const QString &look);
// Another Arento process may have changed the choices
void reload();
// Null for a folder with the ordinary icon
QIcon icon(const QString &folder, int size);

} // namespace FolderLook
