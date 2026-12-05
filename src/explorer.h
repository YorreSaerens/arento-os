#pragma once
#include <QWidget>
#include <QStringList>
#include <memory>

class QFileSystemModel;
class QFileIconProvider;
class QListView;
class QLineEdit;
class QPushButton;
class QListWidget;
class QLabel;
class QTabBar;

class Explorer : public QWidget
{
    Q_OBJECT
public:
    explicit Explorer(const QString &startPath = QString(), QWidget *parent = nullptr);
    ~Explorer() override;

private:
    struct TabState {
        QStringList history;
        int pos = -1;
    };

    void addTab(const QString &path);
    void switchTab(int index);
    void closeTab(int index);
    void navigate(const QString &path, bool addToHistory = true);
    void goBack();
    void goForward();
    void goUp();
    void refreshView();
    void openItem(const QModelIndex &index);
    void showContextMenu(const QPoint &pos);
    void newFolder();
    void newTextFile();
    void copySelected(bool cut);
    void pasteClipboard();
    void deleteSelected();
    void renameSelected();
    void setViewMode(int mode);
    void toggleDetailsPane();
    void updateButtons();
    void updateStatus();
    void updateDetailsPane();

    QTabBar *m_tabs;
    QList<TabState> m_tabStates;
    std::unique_ptr<QFileIconProvider> m_iconProvider;
    QFileSystemModel *m_model;
    QWidget *m_homePills = nullptr;
    QListView *m_view;
    QLineEdit *m_pathEdit;
    QLineEdit *m_searchEdit;
    QPushButton *m_back;
    QPushButton *m_forward;
    QPushButton *m_up;
    QPushButton *m_refresh;
    QListWidget *m_places;
    QWidget *m_detailsPane;
    QLabel *m_detIcon;
    QLabel *m_detTitle;
    QLabel *m_detMeta;
    QLabel *m_status;

    QStringList m_clipPaths;
    bool m_clipCut = false;
};
