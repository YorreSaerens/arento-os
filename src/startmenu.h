#pragma once
#include <QWidget>
#include <QList>
#include <QStringList>

class QLineEdit;
class QGridLayout;

struct StartFolder {
    QString id;
    QString name;
    QStringList appIds;
};

class StartMenu : public QWidget
{
    Q_OBJECT
public:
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

signals:
    void openAppRequested(const QString &appId);
    void openPathRequested(const QString &path);
    void shutdownRequested();

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    void rebuildPinnedGrid();
    void openFolderDialog(const QString &folderId);

    QLineEdit *m_search;
    QWidget *m_mainPanel = nullptr;
    QWidget *m_phonePanel = nullptr;
    QWidget *m_pinnedHost = nullptr;
    QWidget *m_recSection = nullptr;
    QStringList m_pinnedIds;
    QList<StartFolder> m_folders;
    LayoutMode m_layoutMode = LayoutMode::Standard;
    bool m_dark = false;
};
