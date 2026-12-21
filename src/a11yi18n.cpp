#include "a11yi18n.h"
#include <QDir>
#include <QAbstractButton>
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>

namespace A11yI18n {

// ============================================================================
// Section 14: Toegankelijkheid (WCAG / AT-SPI)
// ============================================================================
int ensureAccessibleTree(QWidget *root)
{
    if (!root) return 0;
    int patched = 0;
    const auto all = root->findChildren<QWidget *>();
    for (QWidget *w : all) {
        if (!w || !w->accessibleName().isEmpty()) continue;
        if (auto *btn = qobject_cast<QAbstractButton *>(w)) {
            const QString nm = !btn->text().isEmpty() ? btn->text() : btn->toolTip();
            if (!nm.isEmpty()) {
                btn->setAccessibleName(nm);
                if (!btn->toolTip().isEmpty()) btn->setAccessibleDescription(btn->toolTip());
                ++patched;
            }
        } else if (auto *le = qobject_cast<QLineEdit *>(w)) {
            if (!le->placeholderText().isEmpty()) {
                le->setAccessibleName(le->placeholderText());
                ++patched;
            }
        } else if (auto *lbl = qobject_cast<QLabel *>(w)) {
            if (!lbl->text().isEmpty()) {
                lbl->setAccessibleName(lbl->text());
                ++patched;
            }
        }
    }
    return patched;
}

QString encodeUnicodeBraille(const QString &text)
{
    // Standard 6-dot Grade-1 Unicode Braille mapping (U+2800..U+283F)
    static const QMap<QChar, ushort> map = {
        {'a', 0x2801}, {'b', 0x2803}, {'c', 0x2809}, {'d', 0x2819}, {'e', 0x2811},
        {'f', 0x280B}, {'g', 0x281B}, {'h', 0x2813}, {'i', 0x280A}, {'j', 0x281A},
        {'k', 0x2805}, {'l', 0x2807}, {'m', 0x280D}, {'n', 0x281D}, {'o', 0x2815},
        {'p', 0x280F}, {'q', 0x281F}, {'r', 0x2817}, {'s', 0x280E}, {'t', 0x281E},
        {'u', 0x2825}, {'v', 0x2827}, {'w', 0x283A}, {'x', 0x282D}, {'y', 0x283D},
        {'z', 0x2835}, {' ', 0x2800}
    };
    QString out;
    out.reserve(text.size());
    for (const QChar &ch : text.toLower())
        out.append(QChar(map.value(ch, 0x2800)));
    return out;
}

QStringList buildWhisperModelDownloadCommand(const QString &modelName)
{
    static const QMap<QString, QString> kModels = {
        {"ggml-tiny", "ggml-tiny.bin"},
        {"ggml-base", "ggml-base.bin"},
        {"ggml-small", "ggml-small.bin"},
        {"ggml-medium", "ggml-medium.bin"}
    };
    const QString file = kModels.value(modelName.trimmed().toLower());
    if (file.isEmpty())
        return {};
    const QString outPath = QDir::homePath() + "/.local/share/arento/whisper/" + file;
    return {"curl", "-fL", "--create-dirs",
            "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/" + file,
            "-o", outPath};
}

VoiceCommandMatch parseVoiceAccessCommand(const QString &spoken)
{
    const QString s = spoken.trimmed().toLower();
    if (s.startsWith("klik op ")) return {"click", spoken.trimmed().mid(8).trimmed()};
    if (s.startsWith("click "))   return {"click", spoken.trimmed().mid(6).trimmed()};
    if (s.contains("scroll omlaag") || s.contains("scroll down")) return {"scroll_down", ""};
    if (s.contains("scroll omhoog") || s.contains("scroll up"))   return {"scroll_up", ""};
    if (s.contains("toon nummers") || s.contains("show numbers")) return {"show_numbers", ""};
    return {"none", ""};
}

QString generateColorFilterGlslMatrix(const QString &filterType)
{
    // GLSL mat3(...) arguments are column-major: col0 (R weights), col1 (G weights), col2 (B weights).
    const QString f = filterType.toLower();
    if (f == "deuteranopia")
        return "mat3(0.625, 0.700, 0.0,  0.375, 0.300, 0.300,  0.0, 0.0, 0.700)";
    if (f == "protanopia")
        return "mat3(0.567, 0.558, 0.0,  0.433, 0.442, 0.242,  0.0, 0.0, 0.758)";
    if (f == "tritanopia")
        return "mat3(0.950, 0.0, 0.0,  0.050, 0.433, 0.475,  0.0, 0.567, 0.525)";
    if (f == "grayscale")
        return "mat3(0.299, 0.299, 0.299,  0.587, 0.587, 0.587,  0.114, 0.114, 0.114)";
    return "mat3(1.0, 0.0, 0.0,  0.0, 1.0, 0.0,  0.0, 0.0, 1.0)";
}

QStringList magnifierModes()
{
    return {"Volledig scherm", "Lens", "Gedokt"};
}

void setMousePointerLocatorEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("a11y/mouseLocatorCtrl", enabled);
}

bool isMousePointerLocatorEnabled()
{
    return QSettings("Arento", "ArentoOS").value("a11y/mouseLocatorCtrl", false).toBool();
}

static bool writeCursorEnv(int size, const QString &theme)
{
    const QString dir = QDir::homePath() + QStringLiteral("/.config/arento");
    if (!QDir().mkpath(dir))
        return false;
    QSaveFile env(dir + QStringLiteral("/cursor.env"));
    if (!env.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    env.write(QStringLiteral("export XCURSOR_SIZE=%1\n").arg(size).toUtf8());
    if (!theme.isEmpty())
        env.write(QStringLiteral("export XCURSOR_THEME='%1'\n").arg(theme).toUtf8());
    return env.commit();
}

bool setCursorSize(int sizePx)
{
    QSettings cfg("Arento", "ArentoOS");
    const int size = qBound(24, sizePx, 96);
    if (!writeCursorEnv(size, cfg.value("a11y/cursorTheme").toString()))
        return false;
    cfg.setValue("a11y/cursorSize", size);
    return true;
}

bool setCursorTheme(const QString &name)
{
    // The shell of the session reads the file: only a plain name goes in
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9 ._-]*$"));
    if (!safe.match(name).hasMatch() || name.contains('\n') || !writeCursorEnv(cursorSizePx(), name))
        return false;
    QSettings("Arento", "ArentoOS").setValue("a11y/cursorTheme", name);
    return true;
}

int cursorSizePx()
{
    return qBound(24, QSettings("Arento", "ArentoOS").value("a11y/cursorSize", 24).toInt(), 96);
}

QStringList buildXkbAccessibilityArgs(bool stickyKeys, bool filterKeys, bool mouseKeys)
{
    return {"xkbset",
            stickyKeys ? "sticky" : "-sticky",
            filterKeys ? "sl" : "-sl",
            mouseKeys ? "m" : "-m"};
}

void setVisualSoundFlashEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("a11y/visualSoundFlash", enabled);
}

bool isVisualSoundFlashEnabled()
{
    return QSettings("Arento", "ArentoOS").value("a11y/visualSoundFlash", false).toBool();
}

QString generatePipeWireMonoAudioConfig(bool enabled)
{
    if (!enabled) return "# Mono audio disabled\n";
    return "context.modules = [\n"
           "  { name = libpipewire-module-loopback\n"
           "    args = {\n"
           "      node.description = \"Arento Mono Audio\"\n"
           "      capture.props = { media.class = Audio/Sink audio.position = [ MONO ] }\n"
           "      playback.props = { audio.position = [ MONO ] }\n"
           "    }\n"
           "  }\n"
           "]\n";
}

// ============================================================================
// Section 15: Internationalisatie & Lokalisatie
// ============================================================================
QStringList supportedTwelveLocales()
{
    return {"en_US", "nl_NL", "fr_FR", "de_DE", "es_ES", "it_IT", "pt_PT", "pl_PL", "tr_TR", "ar_SA", "zh_CN", "ja_JP"};
}

bool isRtlLocale(const QString &localeCode)
{
    const QString l = localeCode.left(2).toLower();
    return l == "ar" || l == "he" || l == "fa" || l == "ur";
}

void applyLayoutDirectionForLocale(const QString &localeCode)
{
    if (qApp)
        qApp->setLayoutDirection(isRtlLocale(localeCode) ? Qt::RightToLeft : Qt::LeftToRight);
}

QString formatLocalizedFileSize(qint64 bytes, const QLocale &loc)
{
    return loc.formattedDataSize(bytes, 1, QLocale::DataSizeIecFormat);
}

QString weblateProjectUrl()
{
    return "https://hosted.weblate.org/projects/arento-os/arento-shell/";
}

} // namespace A11yI18n
