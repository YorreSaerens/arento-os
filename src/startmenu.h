#pragma once
#include <QWidget>

class QLineEdit;

class StartMenu : public QWidget
{
    Q_OBJECT
public:
    explicit StartMenu(QWidget *parent = nullptr);
    void focusSearch();
    void setDarkTheme(bool dark);

signals:
    void openAppRequested(const QString &appId);
    void openPathRequested(const QString &path);
    void shutdownRequested();

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    QLineEdit *m_search;
    QWidget *m_mainPanel = nullptr;
    QWidget *m_phonePanel = nullptr;
    bool m_dark = false;
};
