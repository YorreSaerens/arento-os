#pragma once
#include "proapps2.h"
#include <QColor>
#include <QHash>
#include <QImage>
#include <QList>
#include <QPainterPath>
#include <QPen>
#include <QPoint>
#include <QTransform>
#include <QWidget>
#include <functional>

// The drawing surface of Paint: layers, selection, brushes, shapes and undo.
class PaintCanvas : public QWidget
{
public:
    enum Tool { Brush, Eraser, Line, Rect, Ellipse, Text, Pencil, Fill, Picker, Magnifier,
                Select, FreeSelect, Curve, Polygon, RoundRect, Triangle, Arrow, Diamond, Star };
    enum BrushKind { Round, Calligraphy, Airbrush, Crayon, Marker };
    static constexpr int kMargin = 14; // workspace gap that holds the page shadow
    static constexpr int kMaxLayers = 50;
    using Layers = QList<ProApps2::PaintLayer>;

    std::function<void(const QPoint &)> onCursorMoved;
    std::function<void()> onGeometryChanged;
    std::function<void()> onColorPicked;
    std::function<void(double)> onZoomRequested;
    std::function<void()> onLayersChanged;
    // Undo/redo crossed into another document (opened file or new image).
    std::function<void()> onDocumentChanged;

    explicit PaintCanvas(QWidget *parent = nullptr);

    void setTool(Tool t);
    void setBrushKind(BrushKind kind) { m_brushKind = kind; }
    void setBrushOpacity(int percent) { m_brushOpacity = qBound(5, percent, 100) / 100.0; }
    void setColor(const QColor &c) { m_color = c; }
    void setSecondaryColor(const QColor &c) { m_color2 = c; }
    void setBrushSize(int s) { m_brushSize = s; }
    QColor color() const { return m_color; }
    QColor secondaryColor() const { return m_color2; }
    QSize imageSize() const { return m_layers.first().canvas.size(); }
    double zoom() const { return m_zoom; }
    void setZoom(double z);
    void setGridVisible(bool on) { m_grid = on; update(); }

    // ---- Layers: the first one is the background, later ones lie on top ----
    const Layers &layers() const { return m_layers; }
    int activeLayer() const { return m_active; }
    void setActiveLayer(int index);
    bool addLayer();
    bool duplicateLayer();
    bool removeLayer();
    bool mergeDown();
    bool moveLayer(int delta);
    void setLayerVisible(bool visible);
    void setLayerOpacity(int percent);

    // ---- Selection: an area, and the pixels once they are moved or pasted ----
    bool hasSelection() const { return !m_selection.isEmpty(); }
    // Puts moved pixels down on the layer and ends the selection
    void commitSelection();
    void selectAll();
    void invertSelection();
    void setTransparentSelection(bool on) { m_transparentSelection = on; }
    QImage selectedImage() const;
    void deleteSelection();
    void pasteImage(const QImage &img);
    bool cropToSelection();

    void pushUndo();
    void undo();
    void redo();
    void clearCanvas(const QColor &fill = Qt::white);
    void newImage();
    void rotateRight() { transformAll(QTransform().rotate(90)); }
    void flip(bool horizontal) { transformAll(horizontal ? QTransform(-1, 0, 0, 1, 0, 0) : QTransform(1, 0, 0, -1, 0, 0)); }
    bool rotateBy(double degrees);
    bool skew(double horizontalDegrees, double verticalDegrees);
    // False when a scaled layer cannot be allocated; the canvas and history stay untouched then.
    bool resizeImage(const QSize &sz);

    // Save path of the document the current pixels belong to (empty = not saved yet).
    QString documentPath() const { return m_docPaths.value(m_doc); }
    void setDocumentPath(const QString &path) { m_docPaths.insert(m_doc, path); }
    // Qt can encode this file type (GIF, for example, is read-only); .paint keeps the layers.
    static bool canWriteFormat(const QString &path);
    static bool isProject(const QString &path);
    bool loadImage(const QString &path);
    // Writes through QSaveFile, so a failed encode never truncates the existing file.
    bool saveImage(const QString &path) const;
    QImage flattened() const;

    // The project file: layers with their names, visibility and opacity
    static QByteArray encodeProject(const Layers &layers);
    static Layers decodeProject(const QByteArray &data); // empty when it is not a sound project

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void tabletEvent(QTabletEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    struct Snapshot {
        Layers layers;
        int active;
        int doc;
    };

    QImage &activeImage() { return m_layers[m_active].canvas; }
    bool isShapeTool() const { return m_tool == Line || m_tool == Rect || m_tool == Ellipse || m_tool >= RoundRect; }
    bool isFreehand() const { return m_tool == Brush || m_tool == Eraser || m_tool == Pencil; }
    QPainterPath selectionPath() const;
    void liftSelection();
    void clearArea(const QPainterPath &area);
    void removeBackgroundColor(QImage &img) const;
    bool transformAll(const QTransform &t, bool smooth = false);
    bool replaceLayers(const Layers &fresh);
    void layersChanged();
    QPoint toImage(const QPointF &pos) const;
    void updateCanvasSize();
    void preparePen(QPainter &p) const;
    void strokeTo(const QPoint &to);
    double strokeOpacity() const;
    void drawShape(QPainter &p, const QPoint &a, const QPoint &b) const;
    QPainterPath pendingPath() const;
    void finishPending();
    QPen shapePen() const { return QPen(m_strokeColor, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin); }
    static QImage floodFilled(const QImage &img, const QPoint &start, const QColor &fill);
    void restoreSnapshot(const Snapshot &snap);
    static Layers blankLayers(const QImage &background);

    Layers m_layers;
    int m_active = 0;
    QRect m_selection;
    QPainterPath m_selectionPath; // empty: the whole rectangle
    QImage m_floating;
    bool m_movingSelection = false;
    bool m_transparentSelection = false;
    QImage m_stroke;          // the brush stroke being drawn, put down with one opacity
    QList<QPoint> m_pending;  // points of a curve or polygon that is not finished
    QList<Snapshot> m_undo;
    QList<Snapshot> m_redo;
    int m_doc = 0;
    int m_nextDoc = 1;
    QHash<int, QString> m_docPaths;
    Qt::MouseButton m_strokeButton = Qt::NoButton;
    Tool m_tool = Brush;
    BrushKind m_brushKind = Round;
    double m_brushOpacity = 1.0;
    double m_pressure = 1.0; // of the pen; a mouse always presses fully
    QColor m_color = QColor("#000000");
    QColor m_color2 = QColor("#ffffff");
    QColor m_strokeColor = QColor("#000000");
    int m_brushSize = 4;
    double m_zoom = 1.0;
    bool m_grid = false;
    bool m_drawing = false;
    QPoint m_startPt;
    QPoint m_lastPt;
    QPoint m_curPt;
};

// A ruler along the top or left edge of the workspace, in pixels of the picture
class PaintRuler : public QWidget
{
public:
    PaintRuler(Qt::Orientation orientation, PaintCanvas *canvas, QWidget *parent);
    void setDark(bool dark) { m_dark = dark; update(); }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    Qt::Orientation m_orientation;
    PaintCanvas *m_canvas;
    bool m_dark = false;
};
