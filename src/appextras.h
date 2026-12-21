#pragma once
#include <QColor>
#include <QHash>
#include <QImage>
#include <QList>
#include <QPixmap>
#include <QPointF>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QWidget>
#include <functional>

// Parts of the built-in apps: unit converter and graphs (Rekenmachine), photo editing (Foto's),
// the map (Kaarten), the equalizer (Mediaspeler) and the tile views of Verkenner.
namespace AppExtras {

// ---- Rekenmachine ----
struct Unit {
    QString name;
    double factor = 1.0; // value in the base unit = value * factor + offset
    double offset = 0.0;
};
struct UnitCategory {
    QString name;
    QList<Unit> units;
};
const QList<UnitCategory> &unitCategories();
double convertUnit(const Unit &from, const Unit &to, double value);
QWidget *unitConverter(QWidget *parent);
QWidget *graphCalculator(QWidget *parent);

// ---- Foto's ----
// Rotates a little and cuts away the empty corners, keeping the aspect ratio
QImage straighten(const QImage &image, double degrees);
// Dialog with crop, straighten, light and colour. A null image when it is cancelled.
QImage editPhoto(const QImage &image, QWidget *parent);

// ---- Kaarten ----
struct Route {
    double meters = 0;
    double seconds = 0;
    QList<QPointF> points; // x = longitude, y = latitude
};
Route parseOsrmRoute(const QByteArray &json);
// Position in pixels on the map of the whole world at this zoom level, and back
QPointF worldPixel(double lat, double lon, int zoom);
QPointF latLonAt(const QPointF &worldPixel, int zoom); // x = longitude, y = latitude

// ---- Mediaspeler ----
// Ten sliders; the values (-12 to 12 dB) are saved. onChange gets the mpv audio filter.
void showEqualizer(QWidget *parent, const std::function<void(const QString &)> &onChange);
QString savedEqualizerFilter(); // empty when every slider is at 0

// ---- Verkenner ----
// Program + arguments that write a small PNG for a video or HEIC photo; empty for other files
QStringList thumbnailCommand(const QString &path, const QString &outPng, int size);

} // namespace AppExtras

// OpenStreetMap map: drag to move, wheel to zoom. Pictures are kept on disk.
class SlippyMap : public QWidget
{
    Q_OBJECT
public:
    explicit SlippyMap(QWidget *parent = nullptr);
    void setCenter(double lat, double lon, int zoom);
    void setMarkers(const QList<QPointF> &lonLat);
    void setRoute(const QList<QPointF> &lonLat); // also shows the whole route
    int zoom() const { return m_zoom; }
    void zoomBy(int steps, const QPointF &around);

protected:
    void paintEvent(QPaintEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QPixmap tile(int x, int y);
    void fetchNext();

    double m_lat = 50.8503;
    double m_lon = 4.3517;
    int m_zoom = 12;
    QPointF m_drag;
    QList<QPointF> m_markers;
    QList<QPointF> m_route;
    QHash<QString, QPixmap> m_tiles;
    QStringList m_queue;   // "z/x/y"
    QSet<QString> m_busy;
    QSet<QString> m_failed;
};

// Tegels and Inhoud: the icon on the left with name, type and size next to it
class FileTileDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    explicit FileTileDelegate(QObject *parent = nullptr) : QStyledItemDelegate(parent) {}
    // The lines below the name; set by the view that knows its model
    std::function<QStringList(const QModelIndex &)> details;
    QSize tileSize{240, 64};
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return tileSize; }
};
