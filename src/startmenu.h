#pragma once
#include <QWidget>
#include <QPixmap>
#include <QList>
#include <QStringList>
#include "appindex.h"

class QLineEdit;
class QGridLayout;
class QListWidget;
class QLabel;
class QPushButton;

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
    void focusSearch();
    void setDarkTheme(bool dark);

    // Drag-to-folder, layout mode & unpinning API (unit-testable)
    QString createFolderFromDrop(const QString &dragAppId, const QString &targetAppId);
    bool renameFolder(const QString &folderId, const QString &newName);
    int folderCount() const { return m_folders.size(); }
    void unpinApp(const QString &appId);
    void setLayoutMode(LayoutMode mode);
    LayoutMode layoutMode() const { return m_layoutMode; }

    // Search API (unit-testable): runs the shared AppIndex::unifiedSearch engine
    void setSearchText(const QString &text);
    QString searchText() const;
    int searchResultCount() const { return m_hits.size(); }
    UnifiedSearchHit searchResult(int row) const { return m_hits.value(row); }
    bool isSearchActive() const;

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
    void openFolderDialog(const QString &folderId);

    QLineEdit *m_search;
    QWidget *m_mainPanel = nullptr;
    QWidget *m_phonePanel = nullptr;
    QWidget *m_pinnedHost = nullptr;
    QWidget *m_recSection = nullptr;
    QWidget *m_homePage = nullptr;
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
