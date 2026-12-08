#pragma once
#include <QColor>
#include <QIcon>
#include <QString>

class QWidget;

// Windows 11 typography and glyph icons for Arento OS.
//
// Selawik (Microsoft, SIL OFL 1.1) is metrically compatible with Segoe UI and
// becomes the application font. Fluent UI System Icons (Microsoft, MIT) replace
// emoji and hand-drawn glyphs so icons match the Segoe Fluent Icons look.
// Both fonts are embedded as Qt resources (assets/fonts).
namespace FluentFont {

// Registers the embedded fonts and sets Selawik as the application font
// (honours the saved text scale). Safe to call more than once.
void install();

// Makes Selawik the system UI font for other apps too (GTK, Qt, Electron,
// Openbox titles): copies the embedded fonts to ~/.local/share/fonts/arento and
// writes a fontconfig rule that prefers Selawik for sans-serif, system-ui and
// "Segoe UI". Only rewrites files that changed. Call from the shell process.
void exportForSystem();

// The fontconfig rule written by exportForSystem() (exposed for tests).
QString fontconfigRule();

// Family names as registered with QFontDatabase (empty if loading failed).
QString uiFamily();
QString iconFamily();

// Codepoint of a named Fluent glyph ("search", "cut", "volume", ...), or 0.
char32_t codepoint(const QString &name);

// True if the icon font is loaded and the name is known.
bool hasGlyph(const QString &name);

// The glyph as a one-character string, for use in labels/buttons together with
// a font from iconFont(). Empty if unknown.
QString glyph(const QString &name);

// Icon font at a pixel size.
QFont iconFont(int pixelSize);

// Renders the glyph into a QIcon (transparent background, HiDPI aware).
// Returns a null QIcon if the glyph is unknown or the font is missing.
QIcon icon(const QString &name, int size = 20, const QColor &ink = QColor("#1a1a1a"));

// Tags a button or label with a Fluent glyph; retint() then (re)draws it in the
// theme's ink. Returns false (and leaves the widget untouched) without the font,
// so the original text glyph stays as fallback.
bool tag(QWidget *w, const QString &name, int size = 16);

// Redraws every tagged descendant of root (and root itself) for light/dark.
void retint(QWidget *root, bool dark);

} // namespace FluentFont
