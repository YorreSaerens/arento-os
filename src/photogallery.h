#pragma once
#include <QDateTime>
#include <QList>
#include <QStringList>
#include <QWidget>

class QLabel;
class QListWidget;

// Start page of Foto's: every picture below the folder Afbeeldingen, the favourites and one album
// per folder.
class PhotoGallery : public QWidget
{
    Q_OBJECT
public:
    explicit PhotoGallery(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void refresh();

    struct Photo {
        QString path;
        QDateTime taken;
    };
    struct Library {
        QList<Photo> photos; // newest first
        QStringList albums;  // folders directly below the root that hold pictures or are empty
    };
    static Library scan(const QString &root, int most = 20000);

signals:
    void photoChosen(const QString &path);
    void openRequested();

private:
    void showSelection();
    void loadVisible();
    void createAlbum();
    void copyToAlbum(const QStringList &paths, const QString &album);

    QListWidget *m_nav = nullptr;
    QListWidget *m_grid = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_count = nullptr;
    QString m_root;
    Library m_library;
    int m_scan = 0;
};
