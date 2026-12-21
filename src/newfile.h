#pragma once
#include <QList>
#include <QString>

// The files behind "Nieuw" in Verkenner and on the desktop
namespace NewFile {

struct Kind {
    QString id;           // "text", "rtf", "bitmap", "zip" or "template"
    QString label;
    QString icon;         // ContextMenu glyph key
    QString defaultName;
    QString templatePath; // "template" only
};

// Built-in kinds, then the files in the user's own templates folder (XDG_TEMPLATES_DIR)
QList<Kind> kinds();
QList<Kind> kinds(const QString &templatesDir);

// Writes a new, valid, empty document. Never replaces an existing file.
bool create(const Kind &kind, const QString &path);

// "Naam - Snelkoppeling" next to it, or in `dir`: a symbolic link to target. Returns its path,
// empty when it could not be made.
QString createShortcut(const QString &target, const QString &dir);

} // namespace NewFile
