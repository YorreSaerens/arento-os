#pragma once
#include <QWidget>
#include <QDateTime>
#include <QSize>
#include <QPixmap>
#include <QList>
#include <QStringList>
#include "appindex.h"

class QLineEdit;
class QAction;
class QGridLayout;
class QListWidget;
class QListWidgetItem;
class QLabel;
class QPushButton;
class QMenu;

struct StartFolder {
    QString id;
    QString name;
    QStringList appIds;
};

class StartMenu : public QWidget
{
    Q_OBJECT
public:
    // Switch user via the display manager (LightDM/GDM), else lock the session.
    void switchUser();
    enum class LayoutMode {
        Standard            = 0,
        MorePins            = 1,
        MoreRecommendations = 2,
        NoRecommendations   = 3
    };

    explicit StartMenu(QWidget *parent = nullptr);
    void pinPath(const QString &path) { pinApp("path:" + path); } // a file or folder
    void focusSearch();
    void setDarkTheme(bool dark);

    // Drag-to-folder, layout mode & unpinning API (unit-testable)
    QString createFolderFromDrop(const QString &dragAppId, const QString &targetAppId);
    bool renameFolder(const QString &folderId, const QString &newName);
    int folderCount() const { return m_folders.size(); }
    void unpinApp(const QString &appId);
    // Adds an app (built-in id or AppIndex::pinIdForApp) at the end of "Vastgemaakt"
    void pinApp(const QString &appId);
    // On the grid itself or in one of its folders
    bool isPinned(const QString &appId) const;
    void savePinnedState() const;
    void loadPinnedState();
    // Dropped on the edge of another tile, or "Naar voren verplaatsen" (empty target)
    void movePinned(const QString &appId, const QString &nextTo, bool after);
    QStringList pinnedIds() const { return m_pinnedIds; }
    void setLayoutMode(LayoutMode mode);
    LayoutMode layoutMode() const { return m_layoutMode; }

    // Search API (unit-testable): runs the shared AppIndex::unifiedSearch engine
    void setSearchText(const QString &text);
    QString searchText() const;
    int searchResultCount() const { return m_hits.size(); }
    UnifiedSearchHit searchResult(int row) const { return m_hits.value(row); }
    bool isSearchActive() const;

    // Windows 11 "Alle apps" page (A-Z list with "Terug"); replaces the pinned/recommended page
    void showAllApps(bool visible);
    bool isAllAppsShown() const { return m_allAppsShown; }
    int allAppsCount() const;
    enum class AllAppsView { Name, Category, Grid };
    static AllAppsView allAppsView();
    void setAllAppsView(AllAppsView view);
    // Letters to jump to, shown after a click on a letter header
    void showLetterIndex(bool visible);
    void jumpToLetter(const QString &letter);
    // Counts for "Meest gebruikt" (startmenu/launches)
    static void recordLaunch(const QString &appId);

    // Pinned grid paging (18 per page in the standard layout, dots on the right)
    int pinnedPageCount() const;
    int pinnedPage() const { return m_pinPage; }
    void setPinnedPage(int page);

    // Optional Phone Link side panel (setting startmenu/showPhoneLink, default off)
    bool isPhoneLinkPanelEnabled() const;
    // Re-reads startmenu/showPhoneLink and startmenu/showRecent (Settings may run in another process)
    void applySettings();

    // "Aanbevolen" subtitle: "Zojuist", "5 min. geleden", "2 uur geleden", "Gisteren om 14:05", "3 okt."
    static QString relativeTimeText(const QDateTime &then, const QDateTime &now);
    // Recomputes the "Aanbevolen" subtitles against `now` (done every time Start opens)
    void refreshRecommendedTimes(const QDateTime &now);

    // Responsive layout: pinned columns that fit the panel width, and the pinned / recommended
    // rows that fit the panel height (recommendations give way first, then pinned rows).
    struct HomeRows { int pins; int recs; };
    static int pinColumnsForWidth(int panelWidth);
    static HomeRows homeRowsForHeight(int panelHeight, int pinRows, int recRows);

    // Built-in app id an installed .desktop entry launches (`arento --app=<id>`), else empty
    static QString builtinIdForDesktopEntry(const DesktopAppEntry &entry);

    // Real account info (passwd GECOS full name before the first comma, fallback login name)
    static QString currentUserDisplayName();
    static QString userInitial(const QString &displayName);
    // ~/.face or the AccountsService icon as a round avatar (null pixmap if none)
    static QPixmap userFace(int size);

signals:
    void openAppRequested(const QString &appId);
    void openPathRequested(const QString &path);
    void shutdownRequested();
    void systemActionRequested(const QString &actionId);
    void taskbarPinRequested(const QString &appId, bool pinned);

protected:
    void paintEvent(QPaintEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void hideEvent(QHideEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void updateSearch(const QString &text);
    void updatePreview(int row);
    void activateHit(int row);
    void moveSelection(int delta);

    void rebuildPinnedGrid();
    void rebuildAllAppsList();
    void launchAllAppsItem(QListWidgetItem *item);
    void showAllAppsMenu(const QPoint &pos);
    void addTaskbarPinAction(QMenu *menu, const QString &appId);
    void applyRecommendationLayout();
    void updatePages();
    int pinsPerPage() const;
    HomeRows homeRows() const;
    void openFolderDialog(const QString &folderId);

    QLineEdit *m_search;
    QWidget *m_mainPanel = nullptr;
    QWidget *m_phonePanel = nullptr;
    QWidget *m_pinnedHost = nullptr;
    QWidget *m_recSection = nullptr;
    QList<QWidget *> m_recItems;
    struct RecTime { QLabel *label; QDateTime modified; };
    QList<RecTime> m_recTimes;
    QSize m_panelSize;
    QWidget *m_pinDots = nullptr;
    int m_pinPage = 0;
    QWidget *m_homePage = nullptr;
    QWidget *m_allAppsPage = nullptr;
    QListWidget *m_allAppsList = nullptr;
    QWidget *m_letterPage = nullptr;
    QList<DesktopAppEntry> m_installedApps;
    bool m_allAppsShown = false;
    bool m_allAppsBuilt = false;
    bool m_mostUsedShown = true;
    QAction *m_searchIcon = nullptr;
    QPushButton *m_powerBtn = nullptr;
    void rebuildFooterFolders();
    QWidget *m_footerFolders = nullptr;
    QPushButton *m_accountName = nullptr;
    QPushButton *m_sortAppsBtn = nullptr;
    QWidget *m_searchPage = nullptr;
    QListWidget *m_resultsList = nullptr;
    QLabel *m_prevIcon = nullptr;
    QLabel *m_prevTitle = nullptr;
    QLabel *m_prevKind = nullptr;
    QLabel *m_prevDetail = nullptr;
    QPushButton *m_prevOpenBtn = nullptr;
    QPushButton *m_prevLocBtn = nullptr;
    QLabel *m_noResults = nullptr;
    QList<UnifiedSearchHit> m_hits;
    QStringList m_pinnedIds;
    QList<StartFolder> m_folders;
    LayoutMode m_layoutMode = LayoutMode::Standard;
    bool m_dark = false;
    QLabel *m_accountPicture = nullptr;
};
