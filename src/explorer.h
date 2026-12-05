#pragma once
#include <QWidget>
#include <QStringList>

class QFileSystemModel;
class QListView;
class QLineEdit;
class QPushButton;
class QListWidget;
class QLabel;

class Explorer : public QWidget
{
    Q_OBJECT
public:
    explicit Explorer(const QString &startPath = QString(), QWidget *parent = nullptr);

private:
    void navigate(const QString &path, bool addToHistory = true);
    void goBack();
    void goForward();
    void goUp();
    void openItem(const QModelIndex &index);
    void showContextMenu(const QPoint &pos);
    void newFolder();
    void deleteSelected();
    void renameSelected();
    void toggleViewMode();
    void updateButtons();
    void updateStatus();

    QFileSystemModel *m_model;
    QListView *m_view;
    QLineEdit *m_pathEdit;
    QPushButton *m_back;
    QPushButton *m_forward;
    QPushButton *m_up;
    QListWidget *m_places;
    QLabel *m_status;
    QStringList m_history;
    int m_pos = -1;
};
