#pragma once
#include <QWidget>

class QListWidget;
class QStackedWidget;

class SettingsApp : public QWidget
{
    Q_OBJECT
public:
    explicit SettingsApp(QWidget *parent = nullptr);

signals:
    void backgroundColorChanged(const QString &hexColor);
    void wallpaperChanged(const QString &imagePath);
    void themeChanged(bool darkMode);

private:
    QWidget *createHomePage();
    QWidget *createPersonalizationPage();
    QWidget *createSystemPage();
    QWidget *createDisplaySoundPage();
    QWidget *createAboutPage();

    QListWidget *m_nav;
    QStackedWidget *m_pages;
};
