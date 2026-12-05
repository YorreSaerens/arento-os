#pragma once
#include <QWidget>

class QLineEdit;

class StartMenu : public QWidget
{
    Q_OBJECT
public:
    explicit StartMenu(QWidget *parent = nullptr);
    void focusSearch();

signals:
    void openAppRequested(const QString &appId);
    void openPathRequested(const QString &path);
    void shutdownRequested();

private:
    QLineEdit *m_search;
};
