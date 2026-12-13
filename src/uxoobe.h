#pragma once
#include <QColor>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QWidget>
#include <functional>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;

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

// ----------------------------------------------------------------------------
// Windows 11-style first-run setup (OOBE): illustration on the left, a 28 px
// question title with rounded list rows on the right, accent "Ja"/"Volgende"
// button bottom right and "Overslaan" where Windows offers it. Covers the same
// steps as the classic OobeWizard (region/language, keyboard, network,
// personalisation, app packs, privacy, summary) plus setup type and name, and
// emits the same signals so it can replace it 1:1.
// ----------------------------------------------------------------------------
class OobeIllustration;

class SetupWizard : public QWidget
{
    Q_OBJECT
public:
    enum Page {
        RegionPage = 0,
        KeyboardPage,
        NetworkPage,
        SetupTypePage,
        UserPage,
        PersonalizePage,
        ExperiencePage,
        PrivacyPage,
        DonePage,
        PageCount
    };

    explicit SetupWizard(QWidget *parent = nullptr);

    static QStringList pageTitles();
    int pageCount() const { return PageCount; }
    int currentPage() const { return m_page; }
    QString currentTitle() const;
    void setCurrentPage(int page);
    void goNext();
    void goBack();

    QPushButton *primaryButton() const { return m_primary; }
    QPushButton *skipButton() const { return m_skip; }
    QColor accentColor() const { return m_accent; }
    bool isDarkTheme() const { return m_dark; }
    void setDarkTheme(bool dark);

signals:
    void themeSelected(bool dark);
    void alignmentSelected(bool centered);
    void finishedWizard();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QWidget *buildRegionPage();
    QWidget *buildKeyboardPage();
    QWidget *buildNetworkPage();
    QWidget *buildSetupTypePage();
    QWidget *buildUserPage();
    QWidget *buildPersonalizePage();
    QWidget *buildExperiencePage();
    QWidget *buildPrivacyPage();
    QWidget *buildDonePage();
    QListWidget *makeList(QWidget *parent);
    void applyStyle();
    void scanNetworks();
    // Saves the layout and applies it to the session (also when the row did not change)
    void applyKeyboardLayout(const QString &code);
    void updateSummary();
    void finish();

    int m_page = 0;
    bool m_dark = false;
    bool m_networkScanned = false;
    int m_scanGeneration = 0; // results of an older (asynchronous) network scan are dropped
    QString m_keyboardCode = QStringLiteral("be");
    QColor m_accent;
    QString m_language = QStringLiteral("Nederlands (België)");
    QString m_keyboard = QStringLiteral("Belgisch (punt)");
    QString m_usage = QStringLiteral("personal");
    bool m_centered = true;

    OobeIllustration *m_art = nullptr;
    QPushButton *m_back = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_subtitle = nullptr;
    QStackedWidget *m_stack = nullptr;
    QPushButton *m_skip = nullptr;
    QPushButton *m_primary = nullptr;

    QListWidget *m_wifiList = nullptr;
    QLineEdit *m_wifiPass = nullptr;
    QLabel *m_netStatus = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QLabel *m_nameError = nullptr;
    QListWidget *m_appList = nullptr;
    QListWidget *m_privacyList = nullptr;
    QLabel *m_summary = nullptr;
    QList<QPushButton *> m_swatches;
};

} // namespace UxOobe
