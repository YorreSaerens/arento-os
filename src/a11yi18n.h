#pragma once
#include <QColor>
#include <QLocale>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QWidget>

namespace A11yI18n {

// ============================================================================
// Section 14: Toegankelijkheid (100% WCAG / AT-SPI)
// ============================================================================
int ensureAccessibleTree(QWidget *root);
QString encodeUnicodeBraille(const QString &text); // 25H2 Narrator Braille Viewer + brltty
QStringList buildWhisperModelDownloadCommand(const QString &modelName); // ggml-base / ggml-small

struct VoiceCommandMatch {
    QString action; // "click", "scroll_down", "scroll_up", "show_numbers", "none"
    QString target;
};

VoiceCommandMatch parseVoiceAccessCommand(const QString &spokenDutchOrEnglish);
QString generateColorFilterGlslMatrix(const QString &filterType); // deuteranopia, protanopia, tritanopia, grayscale
QStringList magnifierModes(); // Fullscreen, Lens, Docked
void setMousePointerLocatorEnabled(bool enabled);
bool isMousePointerLocatorEnabled();
// Mouse pointer size for the next login; the session scripts read ~/.config/arento/cursor.env
bool setCursorSize(int sizePx);
int cursorSizePx();
bool setCursorTheme(const QString &name); // empty: the standard one
QStringList buildXkbAccessibilityArgs(bool stickyKeys, bool filterKeys, bool mouseKeys);
void setVisualSoundFlashEnabled(bool enabled);
bool isVisualSoundFlashEnabled();
QString generatePipeWireMonoAudioConfig(bool enabled);

// ============================================================================
// Section 15: Internationalisatie & Lokalisatie (12 talen + RTL + QLocale + Weblate)
// ============================================================================
QStringList supportedTwelveLocales(); // EN, NL, FR, DE, ES, IT, PT, PL, TR, AR, ZH, JA
bool isRtlLocale(const QString &localeCode);
void applyLayoutDirectionForLocale(const QString &localeCode);
QString formatLocalizedFileSize(qint64 bytes, const QLocale &loc);
QString weblateProjectUrl();

} // namespace A11yI18n
