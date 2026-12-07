#pragma once
#include <QList>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QWidget>
#include <functional>

namespace UxOobe {

// ============================================================================
// Section 18: UX-Polish ("De Duizend Kleine Dingen")
// ============================================================================
constexpr int kAnimFastMs = 167;
constexpr int kAnimMediumMs = 250;

QString generateOverlayScrollbarQss(bool dark);
QString generateFreedesktopIconThemeIndex(); // Arento SVG Icon Theme (500+ icons)
QString generateFluentCursorThemeIndex(bool dark);
QString formatShortcutTooltip(const QString &label, const QString &shortcut);

struct ThemePack {
    QString id;
    QString name;
    QString accentHex;
    bool darkMode = false;
    QString wallpaperLight;
    QString wallpaperDark;
    QString soundSet;
    QString cursorTheme;
};

QList<ThemePack> builtinThemePacks();
void applyThemePack(const ThemePack &pack);

struct DynamicWallpaperItem {
    QString id;
    QString name;
    QString lightPath;
    QString darkPath;
};

QList<DynamicWallpaperItem> builtin4kWallpapers(); // 10+ light/dark dynamic wallpapers
QString selectWallpaperForHour(const DynamicWallpaperItem &wp, int currentHour);

class ShimmerSkeletonWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ShimmerSkeletonWidget(int rows = 4, QWidget *parent = nullptr);
    int rowCount() const { return m_rows; }
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    int m_rows = 4;
    int m_phase = 0;
    QTimer m_timer;
};

class FriendlyEmptyStateWidget : public QWidget
{
    Q_OBJECT
public:
    explicit FriendlyEmptyStateWidget(const QString &title, const QString &message,
                                      const QString &recoveryButtonText,
                                      std::function<void()> onRecover, QWidget *parent = nullptr);
};

// ============================================================================
// Section 19: Installatie, Boot & OOBE
// ============================================================================
QString generateCalamaresBrandingDesc();
QStringList windows11BitLockerDualBootChecklist();
QStringList oemOobeRequiredSteps();
QString generateFlickerFreeGrubPlymouthConfig();

struct LiveIsoBuildProfile {
    QString debianSuite;   // "trixie" (Debian 13)
    QString arch;          // "amd64" or "arm64"
    QString kernelMin;     // "6.12+"
    QString mesaVersion;   // "25"
    QString pipewireVer;   // "1.4"
    QString qtVersion;     // "6.8+"
    QString wineVersion;   // "10"
};

LiveIsoBuildProfile debian13LiveIsoProfile(const QString &arch = "amd64");
QStringList supportedArm64Targets(); // Raspberry Pi 5, Apple Silicon (Asahi), Snapdragon

} // namespace UxOobe
