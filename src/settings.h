#pragma once
#include <QWidget>

class QListWidget;
class QStackedWidget;
class QLineEdit;

class SettingsApp : public QWidget
{
    Q_OBJECT
public:
    explicit SettingsApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

signals:
    void backgroundColorChanged(const QString &hexColor);
    void wallpaperChanged(const QString &imagePath);
    void themeChanged(bool darkMode);
    void taskbarAlignmentChanged(bool centered);

private:
    QWidget *wrapScroll(QWidget *content);
    QWidget *createHomePage();
    QWidget *createSystemPage();
    QWidget *createBluetoothPage();
    QWidget *createNetworkPage();
    QWidget *createPersonalizationPage();
    QWidget *createAppsPage();
    QWidget *createAccountsPage();
    QWidget *createTimeLanguagePage();
    QWidget *createGamingPage();
    QWidget *createAccessibilityPage();
    QWidget *createPrivacyPage();
    QWidget *createUpdatePage();

    QLineEdit *m_search;
    QListWidget *m_nav;
    QStackedWidget *m_pages;
};
