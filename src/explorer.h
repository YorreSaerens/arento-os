#pragma once
#include <QWidget>
#include <QStringList>
#include <QModelIndexList>

class QFileSystemModel;
class QListView;
class QTreeView;
class QStackedWidget;
class QScrollArea;
class QLineEdit;
class QPushButton;
class QListWidget;
class QLabel;
class QTabBar;
class QHBoxLayout;
class QAbstractItemView;
class QPlainTextEdit;

class Explorer : public QWidget
{
    Q_OBJECT
public:
    explicit Explorer(const QString &startPath = QString(), QWidget *parent = nullptr);
    ~Explorer() override;

    void setDarkTheme(bool dark);

signals:
    void openImageRequested(const QString &path);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    struct TabState {
        QStringList history;
        int pos = -1;
    };

    struct UndoEntry {
        enum Kind { Move, Rename, Trash };
        Kind kind;
        QList<QPair<QString, QString>> pairs; // (oldPath, newPath)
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
    void shareSelected();
    void pasteClipboard();
    void deleteSelected();
    void renameSelected();
    void showProperties();
    void extractArchive(const QString &path);
    void mountIsoFile(const QString &path);
    void compressSelected();
    void showOpenWithDialog(const QString &path);
    void togglePinFolder(const QString &path);
    void ejectExternalDrive(const QString &mountPoint);
    void undoLastAction();
    void runContentSearch();
    void emptyTrash();
    void restoreFromTrash();
    void setViewMode(int mode);
    void toggleDetailsPane();
    void applyNameFilters();
    void rebuildBreadcrumbs(const QString &path);
    void rebuildThisPcPage();
    void rebuildGalleryPage();
    void rebuildNetworkPage();
    void rebuildPlaces();
    void updateButtons();
    void updateStatus();
    void updateDetailsPane();
    QAbstractItemView *activeView() const;
    QModelIndexList selectedFileIndexes() const;
    QString currentDirPath() const;

    QTabBar *m_tabs;
    QList<TabState> m_tabStates;
    QFileSystemModel *m_model;
    QWidget *m_homePills = nullptr;
    QWidget *m_trashBar = nullptr;
    QStackedWidget *m_pathStack = nullptr;
    QWidget *m_breadcrumbBar = nullptr;
    QHBoxLayout *m_breadcrumbLayout = nullptr;
    QStackedWidget *m_viewStack = nullptr;
    QListView *m_view;
    QTreeView *m_treeView = nullptr;
    QScrollArea *m_thisPcPage = nullptr;
    QScrollArea *m_galleryPage = nullptr;
    QScrollArea *m_networkPage = nullptr;
    QLineEdit *m_pathEdit;
    QLineEdit *m_searchEdit;
    QPushButton *m_contentSearchBtn = nullptr;
    QPushButton *m_back;
    QPushButton *m_forward;
    QPushButton *m_up;
    QPushButton *m_refresh;
    QListWidget *m_places;
    QWidget *m_detailsPane;
    QLabel *m_detIcon;
    QLabel *m_detTitle;
    QLabel *m_detMeta;
    QPlainTextEdit *m_detTextPreview = nullptr;
    QPushButton *m_detOpenBtn = nullptr;
    QPushButton *m_detPropsBtn = nullptr;
    QLabel *m_status;

    QString m_currentPath;
    QString m_searchQuery;
    QStringList m_typeFilters;
    bool m_contentSearchMode = false;
    int m_viewMode = 1; // 0=Large, 1=Medium, 2=List, 3=Details, 4=Compact
    bool m_dark = false;
    QStringList m_clipPaths;
    bool m_clipCut = false;
    QList<UndoEntry> m_undoStack;
};
