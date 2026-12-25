#pragma once
#include <QWidget>
#include <QAbstractButton>
#include <QColor>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QStringList>
#include <functional>

class QListWidget;
class QStackedWidget;
class QLineEdit;
class QPushButton;
class QLabel;

// Windows 11 style theme thumbnail: a painted miniature desktop (wallpaper, app window, taskbar)
// with the theme name below it. Behaves like a button (click, Space/Enter, focus, hover).
class ThemeTile : public QAbstractButton
{
    Q_OBJECT
public:
    ThemeTile(const QString &name, const QColor &wallpaper, bool darkWindow, QWidget *parent = nullptr);
    QString themeName() const { return text(); }
    QColor wallpaperColor() const { return m_color; }
    bool isSelectedTheme() const { return m_selected; }
    void setSelectedTheme(bool selected);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    QColor m_color;
    bool m_dark = false;
    bool m_selected = false;
    bool m_hover = false;
};

struct DesktopAppEntry;

// What the package managers know about an installed app (Apps > Geïnstalleerde apps)
struct InstalledAppFacts
{
    qint64 bytes = 0;    // 0 = unknown
    QDateTime installed; // or updated: dpkg only keeps the last date
};
// out: "dpkg-query -S", "dpkg-query -W" and "flatpak list", with a line "==" in between
QHash<QString, InstalledAppFacts> parseInstalledAppFacts(const QString &out, const QList<DesktopAppEntry> &apps);

class SettingsApp : public QWidget
{
    Q_OBJECT
public:
    explicit SettingsApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    // Jump straight to a page: display, sound, personalization, network, taskbar, accounts, yourinfo
    void openPage(const QString &page);
    QStringList breadcrumb() const; // titles of the page path shown, e.g. Systeem > Beeldscherm
    QWidget *takeHeaderBar();
    // Shell start: re-create the mono remap sink when "Mono-audio" was left on
    static void restoreMonoAudio();
    // mpv.conf hwdec= in the global section only; [profile] sections are left alone
    static QString mpvConfWithHwdec(const QString &conf, bool on);
    static bool mpvConfHwdec(const QString &conf);

signals:
    void backgroundColorChanged(const QString &hexColor);
    void wallpaperChanged(const QString &imagePath);
    void themeChanged(bool darkMode);
    void taskbarAlignmentChanged(bool centered);
    void taskbarItemsChanged(bool showSearch, bool showTaskView, bool showWidgets);
    void taskbarCombineModeChanged(int mode);
    void taskbarMultiMonitorChanged(bool showOnAllMonitors, bool onlyThisScreen);
    void micaMaterialChanged(int materialMode);
    void lockRequested();

protected:
    void changeEvent(QEvent *event) override;
    bool event(QEvent *event) override;

private:
    struct NavEntry {
        QString title;
        QWidget *page = nullptr;
    };

    void openSection(int sectionIdx);
    void showSection(int row);
    void showSearchResults(const QString &query);
    void pushSubpage(const QString &title, QWidget *content);
    void popToDepth(int depth);
    void goBack();
    QWidget *wrapSubpage(const QStringList &breadcrumbs, QWidget *content);
    QWidget *makeNavRow(const QString &iconGlyph, const QString &title, const QString &subtitle,
                        QWidget *parent, std::function<void()> onClick);

    // Root sections (12 Windows 11 sections)
    QWidget *createHomePage();
    QWidget *createSystemPage();
    QWidget *createBluetoothPage();
    QWidget *createAddDeviceSubpage();
    QWidget *createNetworkPage();
    QWidget *createPersonalizationPage();
    QWidget *createAppsPage();
    QWidget *createAccountsPage();
    QWidget *makeAccountHeader(QWidget *parent, int pictureSize);
    QWidget *createTimeLanguagePage();
    QWidget *createGamingPage();
    QWidget *createAccessibilityPage();
    QWidget *createPrivacyPage();
    QWidget *createUpdatePage();

    // Deep subpages matching the Windows 11 video walkthrough
    QWidget *createDisplaySubpage();
    QWidget *createNightLightSubpage();
    QWidget *createAdvancedDisplaySubpage();
    QWidget *createSoundSubpage();
    QWidget *createStorageSubpage();
    QWidget *createAboutSubpage();
    QWidget *createTaskbarSubpage();
    QWidget *createBackgroundSubpage();
    QWidget *createColorsSubpage();
    QWidget *createInstalledAppsSubpage();
    void openAppPermissions();
    QWidget *createDefaultAppsSubpage();
    QWidget *createSignInOptionsSubpage();
    QWidget *createDateTimeSubpage();
    QWidget *createTypingSubpage();
    QWidget *createContrastThemesSubpage();
    QWidget *createMouseSubpage();
    QWidget *createPrintersSubpage();
    QWidget *createUsbSubpage();
    QWidget *createCamerasSubpage();
    QWidget *createEthernetSubpage();
    QWidget *createProxySubpage();
    QWidget *createFontsSubpage();
    QWidget *createStartupAppsSubpage();
    QWidget *createTextSizeSubpage();
    QWidget *createUserInfoSubpage();
    QWidget *createOtherUsersSubpage();
    QWidget *createLockScreenSubpage();

    // The header usually lives in the WinWindow title bar (outside SettingsApp): guarded pointers
    QPointer<QWidget> m_headerBar;
    bool m_headerInTitleBar = false;
    void reclaimHeaderBar();
    QLineEdit *m_search;
    QPointer<QPushButton> m_backBtn;
    QListWidget *m_nav;
    QObject *m_navDelegate = nullptr;
    QStackedWidget *m_pageStack;
    QList<NavEntry> m_navStack;
    int m_currentSection = 0;
    bool m_dark = false;
    class QLabel *m_accountPicture = nullptr;
    QPointer<QLabel> m_titleLabel;
    class QAction *m_searchIcon = nullptr;
    void refreshAccountPicture();
    void refreshNavIcons();
    void updateBackButton();
};
