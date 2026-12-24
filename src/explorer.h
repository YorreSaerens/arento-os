#pragma once
#include "winparity.h"
#include "newfile.h"
#include <QFileDevice>
#include <QDir>
#include <QPair>
class QMenu;
class QFocusEvent;
#include <QPersistentModelIndex>
#include <QPointer>
#include <QWidget>
#include <QStringList>
#include <QModelIndexList>
#include <atomic>
#include <functional>
#include <memory>

class ExplorerFsModel;
class QTreeWidgetItem;
class QListView;
class QTreeView;
class QTreeWidget;
class QSplitter;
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
class FileOpProgressDialog;
class FileTileDelegate;
class QAbstractItemDelegate;

class Explorer : public QWidget
{
    Q_OBJECT
public:
    enum class GroupByMode { None = 0, Name = 1, Date = 2, Type = 3, Size = 4 };

    explicit Explorer(const QString &startPath = QString(), QWidget *parent = nullptr);
    ~Explorer() override;

    void setDarkTheme(bool dark);
    QWidget *searchBox() const;

    // Explorer 100% Depth API (also unit-testable headless)
    void duplicateTab(int index = -1);
    bool reopenClosedTab();
    int tabCount() const;
    void toggleSplitView();
    bool isSplitView() const { return m_splitViewVisible; }
    void setGroupByMode(GroupByMode mode);
    GroupByMode groupByMode() const { return m_groupByMode; }
    // Name and number of every view, from the largest icons to the smallest
    static QList<QPair<QString, int>> viewModes();
    void setViewMode(int mode);
    int viewMode() const { return m_viewMode; }
    void stepViewMode(int step); // Ctrl+wheel: +1 is larger
    void setItemCheckboxesEnabled(bool enabled);
    bool itemCheckboxesEnabled() const { return m_itemCheckboxes; }
    void setSearchSizeFilterMb(int minMb);
    int searchSizeFilterMb() const { return m_searchMinMb; }
    void setSearchModifiedDays(int maxDays);
    int searchModifiedDays() const { return m_searchMaxDays; }
    void setSearchIncludeSubfolders(bool include);
    bool searchIncludeSubfolders() const { return m_searchSubfolders; }
    void openDiskTreemap(const QString &dirPath = QString());
    bool createFolder(const QString &name);
    bool createFolderIn(const QString &dir, const QString &name);
    void undoLastAction();
    void redoLastAction();
    int groupedHeaderCount() const;
    // Sort the folder (column 0 name, 1 size, 2 type, 3 modified); also re-sorts the grouped view
    void sortBy(int column, Qt::SortOrder order);
    QStringList groupedItemNames() const; // grouped view, in display order
    static QDir::SortFlags dirSortFlags(int column, Qt::SortOrder order);
    // zip plan for the selected paths: working dir = folder of the selection, args relative to it
    static QPair<QString, QStringList> compressPlan(const QStringList &paths);
    // Reservation key for an archive being written: the same file reached through a symlink gives one key
    static QString archiveTargetKey(const QString &path);
    // Extractor and arguments for an archive; it must never stop to ask for a password
    static QPair<QString, QStringList> extractPlan(const QString &archive, const QString &outDir);
    // Runs an archive tool in the background with a cancellable progress window (objectName
    // "archiveProgress"). onDone(ok, cancelled) is called exactly once, also if the
    // Explorer that started it is closed meanwhile (guard your captures).
    static void startArchiveJob(const QString &program, const QStringList &args, const QString &workDir,
                                const QString &title, std::function<void(bool ok, bool cancelled)> onDone);
    // Which pane selection actions use when split view is on (normally follows focus)
    void setSplitPaneActive(bool split);
    bool splitPaneActive() const { return m_splitPaneFocused; }
    int sortColumn() const { return m_sortColumn; }
    Qt::SortOrder sortOrder() const { return m_sortOrder; }
    int sidebarItemCount() const;
    void saveColumnWidthsForFolder(const QString &folder);
    void restoreColumnWidthsForFolder(const QString &folder);
    void setExtraColumnVisible(const QString &colKey, bool visible);
    bool isExtraColumnVisible(const QString &colKey) const;
    void navigateToPath(const QString &path) { navigate(path, true); }
    QString currentPath() const { return m_currentPath; }

    // Windows 11 look: the tab strip lives in the title bar of the hosting WinWindow
    // (in the shell and as a standalone process). Without a WinWindow it stays on top
    // of Explorer's own layout. Called automatically on show. Only embeds while Explorer is
    // the sole, direct content of its WinWindow (not a tab of a tabbed window).
    bool embedTabStripInTitleBar();
    bool tabStripInTitleBar() const { return m_tabStripInTitleBar; }
    QString currentTabTitle() const;
    // Visible texts of the navigation pane (separators skipped)
    QStringList navigationItemTexts() const;
    // (text, target) of every navigation row, in order (separators skipped)
    QList<QPair<QString, QString>> navigationItems() const;
    // Texts of the command bar's "..." (Meer weergeven) menu, submenus by title, without shortcuts
    QStringList moreMenuActionTexts();
    // The home page is called "Start" in Windows 11 nl-NL (settings keys stay unchanged)
    static QString homePageTitle() { return QStringLiteral("Start"); }
    // Windows drive letters for mounted volumes: "/" is C:, the other mount points get
    // D:, E:, ... in sorted mount point order (stable across runs). Null QChar past Z:.
    static QChar driveLetterFor(const QString &mountPoint, const QStringList &mountPoints);
    // "Lokale schijf (C:)" for the root, else "<label> (D:)" or "Gegevens (D:)" without a label
    static QString driveDisplayName(const QString &mountPoint, const QString &label,
                                    const QStringList &mountPoints);
    // Typed "C:", "c:\" or "D:\map" -> the folder on that drive; other text is returned unchanged
    static QString pathForDriveInput(const QString &typed, const QStringList &mountPoints);
    // Windows 11 context menu (icon row, Fluent items, "Meer opties weergeven") for a file or
    // folder in the current view, or for the folder background when path is empty. Not shown;
    // the menu deletes itself when closed (or delete it yourself if never shown).
    QMenu *contextMenuForPath(const QString &path);
    // Shift+F10 / Menu key in a file view: opens the classic ("Meer opties") menu directly
    QMenu *openClassicContextMenuFromKeyboard(QAbstractItemView *view);

signals:
    void openImageRequested(const QString &path);
    void detachTabRequested(const QString &path);

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;

private:
    struct TabState {
        QStringList history;
        int pos = -1;
    };

    struct UndoEntry {
        enum Kind { Move, Rename, Trash, NewFolder };
        Kind kind;
        QList<QPair<QString, QString>> pairs; // (oldPath, newPath)
        // Empty folders removed by a merge-move, with their permissions (undo re-creates them)
        QList<QPair<QString, QFileDevice::Permissions>> removedDirs;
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
    void popupContextMenu(const QPersistentModelIndex &idx, const QPoint &globalPos);
    QMenu *createContextMenu(const QPersistentModelIndex &idx);
    void buildItemContextMenu(QMenu *menu, const QPersistentModelIndex &idx);
    void buildBackgroundContextMenu(QMenu *menu);
    // targetDir: folder for Plakken / Nieuwe map / Nieuw tekstdocument; empty = main pane folder
    void fillClassicContextMenu(QMenu *menu, const QPersistentModelIndex &idx, const QString &targetDir = QString());
    void newFolder();
    void newFolderIn(const QString &dir);
    void newFileIn(const NewFile::Kind &kind, const QString &dir);
    void newShortcutIn(const QString &dir);
    // Folder, shortcut and every document kind; empty dir = the folder of the pane in use
    void fillNewMenu(QMenu *menu, const QString &dir = QString());
    // "Snelkoppeling maken" for the selected items, next to them
    void createShortcuts();
    void focusAddressBar();
    void stepTab(int step);
    void focusNextPane();
    void toggleFullScreen();
    void copySelected(bool cut);
    void shareSelected();
    // "Delen": e-mail the file or hand over to LocalSend when installed
    void showShareMenu(const QString &path);
    void pasteClipboard();
    void pasteClipboardInto(const QString &dir);
    QStringList clipboardFilePaths(bool *cut = nullptr) const;
    FileOpProgressDialog *runFileOperation(const QStringList &sources, const QString &destDir, bool move);
    void copyOrMoveSelectedTo(bool move);
    void startFileDrag(QAbstractItemView *view);
    QString dropTargetDir(QObject *viewport, const QPoint &pos) const;
    bool handleFileDropEvent(QObject *viewport, QEvent *event);
    void deleteSelected();
    // Shift+Delete: past the Prullenbak, after a warning
    void deletePermanently();
    void renameSelected();
    void showProperties();
    void extractArchive(const QString &path);
    void mountIsoFile(const QString &path);
    void compressSelected();
    void showOpenWithDialog(const QString &path);
    void togglePinFolder(const QString &path);
    void ejectExternalDrive(const QString &mountPoint);
    void runContentSearch();
    void showGvfsConnectDialog();
    void showCustomizeContextMenuDialog();
    void showDetailsColumnMenu(const QPoint &pos);
    void rebuildGroupedView();
    void rebuildTagView(const QString &tag);
    void emptyTrash();
    void restoreFromTrash();
    void toggleDetailsPane();
    void showFolderOptions();
    void applyFolderOptions();
    // Erases a removable drive, after a warning
    void formatDrive(const QString &mountPoint);
    void showDriveMenu(const QString &mountPoint, const QPoint &globalPos);
    void applyNameFilters();
    bool searchNeedsScan() const;
    bool searchActive() const;
    // The filter menu and what is typed ("grootte:>10mb") together
    int searchMinMb() const { return qMax(m_searchMinMb, m_typed.minMb); }
    int searchMaxDays() const { return m_typed.maxDays > 0 ? m_typed.maxDays : m_searchMaxDays; }
    QStringList typeFilters() const { return m_typed.types.isEmpty() ? m_typeFilters : m_typed.types; }
    void saveSearch();
    void openSavedSearch(int index);
    void rebuildLibraryView(const QString &library);
    void addLibraryMenu(QMenu *menu, const QString &library);
    void addToArchive(const QStringList &paths, const QString &archive);
    void folderLookChanged();
    void showSearchResults(const QStringList &paths);
    // Headers and rows of the grouped page by the chosen group mode; labels are relative to labelBase
    void addGroups(const QStringList &paths, const QDir *labelBase);
    void addGroupedItem(QTreeWidgetItem *parent, const QString &path, const QString &label);
    // Open a file or folder from any of the file views (Enter, double-click)
    void openInView(QAbstractItemView *view, const QModelIndex &index);
    void openGroupedItem(QTreeWidgetItem *item);
    void rebuildBreadcrumbs(const QString &path);
    void rebuildThisPcPage();
    void rebuildGalleryPage();
    void rebuildNetworkPage();
    void rebuildPlaces();
    void refreshLockedVolumes();
    void unlockVolume(const QString &device);
    void populateMoreMenu(QMenu *menu);
    void addGroupBySubmenu(QMenu *menu);
    void applyTabStripStyle();
    // Move the tab strip from the title bar back to the top of Explorer's own layout
    void reclaimTabStrip();
    void syncViewToggles();
    void updateButtons();
    void updateStatus();
    void updateDetailsPane();
    // Fills the details text of the pane for path
    void setDetailsText(const QString &path, const QString &extraMeta);
    QAbstractItemView *activeView() const;
    QModelIndexList selectedFileIndexes() const;
    QString currentDirPath() const;

    QTabBar *m_tabs;
    QPointer<QWidget> m_tabStrip;
    bool m_tabStripInTitleBar = false;
    // WinWindow title bar geometry recorded before setTitleBarContent(), restored on reclaim
    struct SavedTitleBar {
        QPointer<QWidget> bar;
        bool valid = false;
        bool pip = false; // WinWindow's PiP state when recorded (its sizes differ per mode)
        int minHeight = 0;
        int maxHeight = 0;
        bool hasMargins = false;
        QMargins margins;
        QList<QPair<QPointer<QWidget>, QPair<QSize, QSize>>> buttons; // button, (min, max)
    };
    SavedTitleBar m_savedTitleBar;
    bool m_thisPcExpanded = true;
    QList<TabState> m_tabStates;
    ExplorerFsModel *m_model;
    ExplorerFsModel *m_splitModel; // own model: search filters of the main pane stay there
    QWidget *m_homePills = nullptr;
    QWidget *m_trashBar = nullptr;
    QStackedWidget *m_pathStack = nullptr;
    QWidget *m_breadcrumbBar = nullptr;
    QHBoxLayout *m_breadcrumbLayout = nullptr;
    QStackedWidget *m_viewStack = nullptr;
    QListView *m_view;
    QTreeView *m_treeView = nullptr;
    bool m_initialFocusDone = false;
    void focusFileView();
    void forgetSearch();
    QScrollArea *m_thisPcPage = nullptr;
    QScrollArea *m_galleryPage = nullptr;
    QScrollArea *m_networkPage = nullptr;
    QLineEdit *m_pathEdit;
    QLineEdit *m_searchEdit;
    QPushButton *m_back;
    QPushButton *m_forward;
    QPushButton *m_up;
    QPushButton *m_refresh;
    QListWidget *m_places;
    QStringList m_lockedVolumes; // encrypted partitions that are not open yet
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
    WinParity::SearchWords m_typed;
    QStringList m_typeFilters;
    bool m_contentSearchMode = false;
    int m_viewMode = 1; // 0=Large, 1=Medium, 2=List, 3=Details, 4=Compact, 5=Extra large, 6=Tiles, 7=Content
    QAbstractItemDelegate *m_plainDelegate = nullptr;
    FileTileDelegate *m_tileDelegate = nullptr;
    bool m_dark = false;
    QStringList m_clipPaths;
    bool m_clipCut = false;
    QList<UndoEntry> m_undoStack;
    QList<UndoEntry> m_redoStack;
    QStringList m_closedTabPaths;
    QSplitter *m_paneSplitter = nullptr;
    QTreeWidget *m_groupedTree = nullptr;
    QPushButton *m_viewDetailsBtn = nullptr;
    QPushButton *m_viewTilesBtn = nullptr;
    QTreeView *m_splitView = nullptr;
    bool m_splitViewVisible = false;
    QMetaObject::Connection m_focusConn;
    bool m_splitPaneFocused = false; // last focus was in the split (second) pane
    int m_sortColumn = 0;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;
    QAbstractItemView *focusedFileView() const;
    // Folder shown by the pane the user works in (split pane root, or the current path)
    QString activePanePath() const;
    void updateStatusFor(int itemCount);
    // Remember a sort choice made elsewhere (column header) and regroup if grouping is shown
    void rememberSort(int column, Qt::SortOrder order);
    GroupByMode m_groupByMode = GroupByMode::None;
    bool m_itemCheckboxes = false;
    int m_searchMinMb = 0;
    int m_searchMaxDays = 0;
    bool m_searchSubfolders = true;
    bool m_showingResults = false; // the grouped page holds search results
    bool m_contentSearch = false;  // the last search was a content search (Enter)
    bool m_restoringColumns = false;
    // Bumped to drop the results of superseded background work (shared with the workers)
    std::shared_ptr<std::atomic_int> m_detailsGeneration = std::make_shared<std::atomic_int>(0);
    std::shared_ptr<std::atomic_int> m_searchGeneration = std::make_shared<std::atomic_int>(0);
    std::shared_ptr<std::atomic_int> m_galleryGeneration = std::make_shared<std::atomic_int>(0);
};
