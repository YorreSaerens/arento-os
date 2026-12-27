#include "paintcanvas.h"
#include "hardwarepro.h"
#include <QBuffer>
#include <QDataStream>
#include <QFile>
#include <QFileInfo>
#include <QImageWriter>
#include <QInputDialog>
#include <QLineEdit>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QTabletEvent>
#include <QTransform>
#include <QtMath>
#include <algorithm>
#include <cmath>

using ProApps2::PaintLayer;

namespace {
constexpr quint32 kProjectMagic = 0x41505231; // "APR1"
constexpr int kMaxSide = 16384;

QImage emptyLayer(const QSize &size, const QColor &fill = Qt::transparent)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(fill);
    return img;
}

QPainterPath rectPath(const QRect &r)
{
    QPainterPath path;
    path.addRect(r);
    return path;
}
} // namespace

PaintCanvas::PaintCanvas(QWidget *parent)
    : QWidget(parent)
    , m_layers(blankLayers(emptyLayer(QSize(960, 560), Qt::white)))
{
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    updateCanvasSize();
}

PaintCanvas::Layers PaintCanvas::blankLayers(const QImage &background)
{
    PaintLayer base;
    base.name = QStringLiteral("Achtergrond");
    base.canvas = background;
    return {base};
}

void PaintCanvas::setTool(Tool t)
{
    commitSelection();
    m_tool = t;
    setCursor(Qt::CrossCursor);
}

bool PaintCanvas::isProject(const QString &path)
{
    return QFileInfo(path).suffix().compare(QLatin1String("paint"), Qt::CaseInsensitive) == 0;
}

bool PaintCanvas::canWriteFormat(const QString &path)
{
    const QByteArray suffix = QFileInfo(path).suffix().toLower().toLatin1();
    return isProject(path) || (!suffix.isEmpty() && QImageWriter::supportedImageFormats().contains(suffix));
}

void PaintCanvas::setZoom(double z)
{
    z = qBound(0.1, z, 8.0);
    if (qFuzzyCompare(z, m_zoom))
        return;
    m_zoom = z;
    updateCanvasSize();
    update();
}

// ---------------------------------------------------------------------------
// Layers
// ---------------------------------------------------------------------------
void PaintCanvas::layersChanged()
{
    update();
    if (onLayersChanged)
        onLayersChanged();
}

void PaintCanvas::setActiveLayer(int index)
{
    index = qBound(0, index, int(m_layers.size()) - 1);
    if (index == m_active)
        return;
    commitSelection();
    m_active = index;
    layersChanged();
}

bool PaintCanvas::addLayer()
{
    if (m_layers.size() >= kMaxLayers)
        return false;
    pushUndo();
    PaintLayer layer;
    int number = int(m_layers.size()) + 1;
    const auto taken = [this](const QString &name) {
        return std::any_of(m_layers.cbegin(), m_layers.cend(), [&name](const PaintLayer &l) { return l.name == name; });
    };
    while (taken(QStringLiteral("Laag %1").arg(number)))
        ++number;
    layer.name = QStringLiteral("Laag %1").arg(number);
    layer.canvas = emptyLayer(imageSize());
    m_layers.insert(++m_active, layer);
    layersChanged();
    return true;
}

bool PaintCanvas::duplicateLayer()
{
    if (m_layers.size() >= kMaxLayers)
        return false;
    pushUndo();
    PaintLayer copy = m_layers.at(m_active);
    copy.name += QStringLiteral(" (kopie)");
    m_layers.insert(++m_active, copy);
    layersChanged();
    return true;
}

bool PaintCanvas::removeLayer()
{
    if (m_layers.size() < 2)
        return false;
    pushUndo();
    m_layers.removeAt(m_active);
    m_active = qMax(0, m_active - 1);
    layersChanged();
    return true;
}

bool PaintCanvas::mergeDown()
{
    if (m_active < 1)
        return false;
    pushUndo();
    const PaintLayer top = m_layers.takeAt(m_active--);
    PaintLayer &below = m_layers[m_active];
    // A hidden layer stays out of the picture, unless both are hidden
    const bool shown = below.visible || top.visible;
    PaintLayer a = below, b = top;
    a.visible = below.visible || !shown;
    b.visible = top.visible || !shown;
    below.canvas = ProApps2::compositePaintLayers({a, b}, a.canvas.size());
    below.visible = shown;
    below.opacity = 1.0;
    layersChanged();
    return true;
}

bool PaintCanvas::moveLayer(int delta)
{
    const int to = m_active + delta;
    if (to < 0 || to >= m_layers.size() || delta == 0)
        return false;
    pushUndo();
    m_layers.move(m_active, to);
    m_active = to;
    layersChanged();
    return true;
}

void PaintCanvas::setLayerVisible(bool visible)
{
    if (m_layers.at(m_active).visible == visible)
        return;
    pushUndo();
    m_layers[m_active].visible = visible;
    layersChanged();
}

void PaintCanvas::setLayerOpacity(int percent)
{
    const double opacity = qBound(0, percent, 100) / 100.0;
    if (qAbs(m_layers.at(m_active).opacity - opacity) < 0.001)
        return;
    pushUndo();
    m_layers[m_active].opacity = opacity;
    layersChanged();
}

// ---------------------------------------------------------------------------
// Selection
// ---------------------------------------------------------------------------
QPainterPath PaintCanvas::selectionPath() const
{
    return m_selectionPath.isEmpty() ? rectPath(m_selection) : m_selectionPath;
}

void PaintCanvas::commitSelection()
{
    finishPending();
    if (!m_floating.isNull()) {
        QPainter p(&activeImage());
        p.drawImage(m_selection.topLeft(), m_floating);
    }
    m_floating = QImage();
    m_selection = QRect();
    m_selectionPath = QPainterPath();
    m_movingSelection = false;
    update();
}

void PaintCanvas::selectAll()
{
    commitSelection();
    m_selection = QRect(QPoint(0, 0), imageSize());
    update();
}

void PaintCanvas::invertSelection()
{
    const QPainterPath before = m_selection.isEmpty() ? QPainterPath() : selectionPath();
    commitSelection();
    const QPainterPath rest = rectPath(QRect(QPoint(0, 0), imageSize())).subtracted(before);
    m_selectionPath = rest;
    m_selection = rest.boundingRect().toAlignedRect().intersected(QRect(QPoint(0, 0), imageSize()));
    update();
}

QImage PaintCanvas::selectedImage() const
{
    if (!m_floating.isNull())
        return m_floating;
    QImage out = flattened().copy(m_selection);
    if (!m_selectionPath.isEmpty()) {
        QImage masked = emptyLayer(out.size());
        QPainter p(&masked);
        p.setClipPath(m_selectionPath.translated(-m_selection.topLeft()));
        p.drawImage(0, 0, out);
        p.end();
        out = masked;
    }
    return out;
}

void PaintCanvas::removeBackgroundColor(QImage &img) const
{
    // Transparent selection: colour 2 lets the picture below show through
    img = img.convertToFormat(QImage::Format_ARGB32);
    const QRgb hole = m_color2.rgb();
    for (int y = 0; y < img.height(); ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            if ((row[x] | 0xff000000) == hole)
                row[x] = 0;
        }
    }
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

// Takes the selected pixels off the layer, so that they can move
void PaintCanvas::liftSelection()
{
    const QRect area = m_selection;
    const QPainterPath path = m_selectionPath;
    pushUndo(); // ends the selection
    QImage lifted = emptyLayer(area.size());
    QPainter p(&lifted);
    if (!path.isEmpty())
        p.setClipPath(path.translated(-area.topLeft()));
    p.drawImage(QPoint(0, 0), activeImage(), area);
    p.end();
    clearArea(path.isEmpty() ? rectPath(area) : path);
    if (m_transparentSelection)
        removeBackgroundColor(lifted);
    m_floating = lifted;
    m_selection = area;
    m_selectionPath = path;
}

void PaintCanvas::deleteSelection()
{
    if (m_selection.isEmpty())
        return;
    if (m_floating.isNull()) {
        const QPainterPath area = selectionPath();
        pushUndo(); // ends the selection
        clearArea(area);
    }
    m_floating = QImage();
    m_selection = QRect();
    m_selectionPath = QPainterPath();
    update();
}

void PaintCanvas::pasteImage(const QImage &img)
{
    if (img.isNull())
        return;
    pushUndo();
    m_floating = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (m_transparentSelection)
        removeBackgroundColor(m_floating);
    m_selection = QRect(QPoint(0, 0), m_floating.size());
    update();
}

bool PaintCanvas::cropToSelection()
{
    const QRect area = m_selection.intersected(QRect(QPoint(0, 0), imageSize()));
    if (area.isEmpty())
        return false;
    pushUndo();
    for (PaintLayer &layer : m_layers)
        layer.canvas = layer.canvas.copy(area);
    updateCanvasSize();
    update();
    return true;
}

// The background becomes colour 2, the layers above it transparent
void PaintCanvas::clearArea(const QPainterPath &area)
{
    QPainter p(&activeImage());
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.setClipPath(area);
    p.fillRect(area.boundingRect(), m_active > 0 ? QColor(Qt::transparent) : m_color2);
}

// ---------------------------------------------------------------------------
// History and whole-picture changes
// ---------------------------------------------------------------------------
void PaintCanvas::pushUndo()
{
    commitSelection();
    m_undo.append({m_layers, m_active, m_doc});
    if (m_undo.size() > 20)
        m_undo.removeFirst();
    m_redo.clear();
}

void PaintCanvas::undo()
{
    if (!m_pending.isEmpty()) { // a curve or polygon that was not finished
        m_pending.clear();
        m_drawing = false;
        update();
        return;
    }
    commitSelection();
    if (m_undo.isEmpty())
        return;
    m_drawing = false; // an interrupted drag must not finish on the restored layers
    m_stroke = QImage();
    m_redo.append({m_layers, m_active, m_doc});
    restoreSnapshot(m_undo.takeLast());
}

void PaintCanvas::redo()
{
    commitSelection();
    if (m_redo.isEmpty())
        return;
    m_drawing = false;
    m_stroke = QImage();
    m_undo.append({m_layers, m_active, m_doc});
    restoreSnapshot(m_redo.takeLast());
}

void PaintCanvas::restoreSnapshot(const Snapshot &snap)
{
    m_layers = snap.layers;
    m_active = snap.active;
    const bool docChanged = snap.doc != m_doc;
    m_doc = snap.doc;
    updateCanvasSize();
    layersChanged();
    if (docChanged && onDocumentChanged)
        onDocumentChanged();
}

// "Alles wissen": every layer in one undo step.
void PaintCanvas::clearCanvas(const QColor &fill)
{
    pushUndo();
    for (int i = 0; i < m_layers.size(); ++i)
        m_layers[i].canvas.fill(i == 0 ? fill : QColor(Qt::transparent));
    update();
}

void PaintCanvas::newImage()
{
    m_drawing = false; // a drag in progress must not finish on the new document
    m_stroke = QImage();
    pushUndo();
    m_doc = m_nextDoc++;
    m_layers = blankLayers(emptyLayer(QSize(960, 560), Qt::white));
    m_active = 0;
    updateCanvasSize();
    layersChanged();
}

bool PaintCanvas::replaceLayers(const Layers &fresh)
{
    for (const PaintLayer &layer : fresh) {
        if (layer.canvas.isNull())
            return false;
    }
    pushUndo();
    m_layers = fresh;
    updateCanvasSize();
    update();
    return true;
}

bool PaintCanvas::transformAll(const QTransform &t, bool smooth)
{
    const QRect bounds = t.mapRect(QRect(QPoint(0, 0), imageSize()));
    if (bounds.width() > kMaxSide || bounds.height() > kMaxSide)
        return false;
    commitSelection();
    Layers fresh = m_layers;
    for (int i = 0; i < fresh.size(); ++i) {
        QImage &img = fresh[i].canvas;
        img = img.transformed(t, smooth ? Qt::SmoothTransformation : Qt::FastTransformation).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (smooth && i == 0 && !img.isNull()) {
            // The empty corners of the background get colour 2
            QPainter p(&img);
            p.setCompositionMode(QPainter::CompositionMode_DestinationOver);
            p.fillRect(img.rect(), m_color2);
        }
    }
    return replaceLayers(fresh);
}

bool PaintCanvas::rotateBy(double degrees)
{
    return qFuzzyIsNull(std::fmod(degrees, 360.0)) || transformAll(QTransform().rotate(degrees), true);
}

bool PaintCanvas::skew(double horizontalDegrees, double verticalDegrees)
{
    if (qAbs(horizontalDegrees) > 80 || qAbs(verticalDegrees) > 80)
        return false;
    const double h = std::tan(qDegreesToRadians(horizontalDegrees)), v = std::tan(qDegreesToRadians(verticalDegrees));
    if (qFuzzyIsNull(h) && qFuzzyIsNull(v))
        return true;
    if (qAbs(1 - h * v) < 0.05) // the picture would fold into a line
        return false;
    return transformAll(QTransform().shear(h, v), true);
}

bool PaintCanvas::resizeImage(const QSize &sz)
{
    if (!sz.isValid() || sz == imageSize())
        return true;
    commitSelection();
    Layers fresh = m_layers;
    for (PaintLayer &layer : fresh)
        layer.canvas = layer.canvas.scaled(sz, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return replaceLayers(fresh);
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
QByteArray PaintCanvas::encodeProject(const Layers &layers)
{
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << kProjectMagic << qint32(layers.size());
    for (const PaintLayer &layer : layers) {
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        if (!layer.canvas.save(&buffer, "PNG"))
            return {};
        out << layer.name << layer.visible << layer.opacity << png;
    }
    return data;
}

PaintCanvas::Layers PaintCanvas::decodeProject(const QByteArray &data)
{
    QDataStream in(data);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 magic = 0;
    qint32 count = 0;
    in >> magic >> count;
    if (magic != kProjectMagic || count < 1 || count > kMaxLayers)
        return {};
    Layers layers;
    for (int i = 0; i < count; ++i) {
        PaintLayer layer;
        QByteArray png;
        in >> layer.name >> layer.visible >> layer.opacity >> png;
        layer.canvas = QImage::fromData(png, "PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (in.status() != QDataStream::Ok || layer.canvas.isNull() || !std::isfinite(layer.opacity)
            || (!layers.isEmpty() && layer.canvas.size() != layers.first().canvas.size()))
            return {};
        layer.opacity = qBound(0.0, layer.opacity, 1.0);
        layers << layer;
    }
    return layers;
}

bool PaintCanvas::loadImage(const QString &path)
{
    Layers loaded;
    if (isProject(path)) {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly))
            loaded = decodeProject(file.readAll());
    } else if (const QImage img(path); !img.isNull()) {
        loaded = blankLayers(img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    }
    if (loaded.isEmpty())
        return false;
    m_drawing = false;
    m_stroke = QImage();
    pushUndo();
    m_doc = m_nextDoc++;
    m_docPaths.insert(m_doc, path);
    m_layers = loaded;
    m_active = 0;
    updateCanvasSize();
    layersChanged();
    return true;
}

QImage PaintCanvas::flattened() const
{
    Layers shown = m_layers;
    if (!m_floating.isNull() || !m_pending.isEmpty()) {
        QPainter p(&shown[m_active].canvas);
        if (!m_floating.isNull())
            p.drawImage(m_selection.topLeft(), m_floating);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(shapePen());
        p.drawPath(pendingPath());
    }
    return ProApps2::compositePaintLayers(shown, imageSize());
}

bool PaintCanvas::saveImage(const QString &path) const
{
    if (!canWriteFormat(path))
        return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    bool ok = false;
    if (isProject(path)) {
        Layers shown = m_layers;
        if (!m_floating.isNull()) {
            QPainter p(&shown[m_active].canvas);
            p.drawImage(m_selection.topLeft(), m_floating);
        }
        const QByteArray data = encodeProject(shown);
        ok = !data.isEmpty() && file.write(data) == data.size();
    } else {
        const QByteArray format = QFileInfo(path).suffix().toLower().toLatin1();
        QImage out = flattened();
        if (format == "jpg" || format == "jpeg" || format == "bmp") { // no transparency: white, not black
            QPainter p(&out);
            p.setCompositionMode(QPainter::CompositionMode_DestinationOver);
            p.fillRect(out.rect(), Qt::white);
        }
        ok = out.save(&file, format.constData());
    }
    if (!ok) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

// ---------------------------------------------------------------------------
// Painting on the screen
// ---------------------------------------------------------------------------
void PaintCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRect page(kMargin, kMargin, width() - 2 * kMargin, height() - 2 * kMargin);
    // Soft drop shadow lifting the white page off the workspace (Windows 11 Paint).
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    for (int i = 8; i >= 1; --i) {
        p.setBrush(QColor(0, 0, 0, 7));
        p.drawRoundedRect(QRectF(page.adjusted(-i, -i + 2, i, i + 2)), i, i);
    }
    p.setRenderHint(QPainter::Antialiasing, false);
    // A checkerboard where the background is hidden or see-through
    p.fillRect(page, Qt::white);
    p.fillRect(page, QBrush(QColor(0, 0, 0, 28), Qt::Dense4Pattern));
    p.save();
    p.translate(kMargin, kMargin);
    p.scale(m_zoom, m_zoom);
    p.setRenderHint(QPainter::SmoothPixmapTransform, m_zoom < 1.0);
    for (int i = 0; i < m_layers.size(); ++i) {
        const PaintLayer &layer = m_layers.at(i);
        if (!layer.visible)
            continue;
        p.setOpacity(layer.opacity);
        p.drawImage(0, 0, layer.canvas);
        if (i != m_active)
            continue;
        if (!m_stroke.isNull()) {
            p.setOpacity(layer.opacity * strokeOpacity());
            p.drawImage(0, 0, m_stroke);
            p.setOpacity(layer.opacity);
        }
        if (!m_floating.isNull())
            p.drawImage(m_selection.topLeft(), m_floating);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(shapePen());
        p.setBrush(Qt::NoBrush);
        if (m_drawing && isShapeTool())
            drawShape(p, m_startPt, m_curPt);
        if (!m_pending.isEmpty())
            p.drawPath(pendingPath());
        p.setRenderHint(QPainter::Antialiasing, false);
    }
    p.setOpacity(1.0);
    if (m_grid && m_zoom * 10 >= 5) {
        QPen line(QColor(0, 0, 0, 60), 1);
        line.setCosmetic(true);
        p.setPen(line);
        const QSize size = imageSize();
        for (int x = 10; x < size.width(); x += 10)
            p.drawLine(x, 0, x, size.height());
        for (int y = 10; y < size.height(); y += 10)
            p.drawLine(0, y, size.width(), y);
    }
    if (!m_selection.isEmpty() || (m_drawing && m_tool == FreeSelect)) {
        for (const auto &line : {qMakePair(QColor(Qt::white), Qt::SolidLine), qMakePair(QColor(Qt::black), Qt::DashLine)}) {
            QPen pen(line.first, 1, line.second);
            pen.setCosmetic(true);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawPath(selectionPath());
        }
    }
    p.restore();
}

// ---------------------------------------------------------------------------
// Mouse and pen
// ---------------------------------------------------------------------------
void PaintCanvas::mousePressEvent(QMouseEvent *e)
{
    const bool left = e->button() == Qt::LeftButton;
    if (!left && e->button() != Qt::RightButton) return;
    if (m_drawing) return; // the other button is ignored until the active stroke ends
    const QPoint pt = toImage(e->position());
    if (m_tool == Magnifier) {
        if (onZoomRequested)
            onZoomRequested(left ? m_zoom * 2.0 : m_zoom / 2.0);
        return;
    }
    if (m_tool == Picker) {
        const QImage flat = flattened();
        if (flat.rect().contains(pt)) {
            if (left) m_color = flat.pixelColor(pt);
            else m_color2 = flat.pixelColor(pt);
            if (onColorPicked) onColorPicked();
        }
        return;
    }
    if (m_tool == Select || m_tool == FreeSelect) {
        if (!left) return;
        const bool inside = hasSelection() && selectionPath().contains(QPointF(pt));
        if (!inside)
            commitSelection();
        m_drawing = true;
        m_movingSelection = inside;
        m_strokeButton = e->button();
        m_startPt = m_lastPt = m_curPt = pt;
        if (!inside && m_tool == FreeSelect)
            m_selectionPath.moveTo(pt);
        return;
    }
    // Nothing starts in the shadow margin around the page.
    if (!QRect(QPoint(0, 0), imageSize()).contains(pt)) return;
    if (m_tool == Curve || m_tool == Polygon) {
        if (m_pending.isEmpty()) {
            m_strokeColor = left ? m_color : m_color2;
            m_pending = {pt, pt};
        } else {
            m_pending << pt; // the next corner, or a bend in the line (twice at most)
        }
        m_strokeButton = e->button();
        m_drawing = true;
        update();
        return;
    }
    // Windows 11 Paint: the right mouse button paints with colour 2.
    m_strokeColor = left ? m_color : m_color2;
    if (m_tool == Text) {
        bool ok = false;
        const QString txt = QInputDialog::getText(this, "Tekst toevoegen", "Typ tekst voor op het canvas:", QLineEdit::Normal, "", &ok);
        if (ok && !txt.isEmpty()) {
            pushUndo();
            QPainter p(&activeImage());
            p.setRenderHint(QPainter::TextAntialiasing);
            p.setPen(m_strokeColor);
            p.setFont(QFont("Sans Serif", qMax(12, m_brushSize * 3)));
            p.drawText(pt, txt);
            p.end();
            update();
        }
        return;
    }
    if (m_tool == Fill) {
        const QImage filled = floodFilled(activeImage(), pt, m_strokeColor);
        if (filled.isNull()) return; // same colour (nothing changes) or out of memory
        pushUndo();
        activeImage() = filled;
        layersChanged();
        return;
    }
    pushUndo();
    m_drawing = true;
    m_strokeButton = e->button();
    m_startPt = m_lastPt = m_curPt = pt;
    if (m_tool == Brush)
        m_stroke = emptyLayer(imageSize());
    if (isFreehand())
        strokeTo(pt);
}

void PaintCanvas::mouseMoveEvent(QMouseEvent *e)
{
    const QPoint pt = toImage(e->position());
    const QRect picture(QPoint(0, 0), imageSize());
    if (onCursorMoved)
        onCursorMoved(picture.contains(pt) ? pt : QPoint(-1, -1));
    if (!m_drawing) return;
    m_curPt = pt;
    if (m_tool == Select || m_tool == FreeSelect) {
        if (m_movingSelection) {
            if (m_curPt != m_lastPt) {
                if (m_floating.isNull()) {
                    liftSelection(); // the first movement lifts the pixels off the layer
                    m_movingSelection = true;
                }
                m_selection.translate(m_curPt - m_lastPt);
                m_selectionPath.translate(m_curPt - m_lastPt);
                m_lastPt = m_curPt;
            }
        } else if (m_tool == Select) {
            m_selection = QRect(m_startPt, m_curPt).normalized().intersected(picture);
        } else {
            m_selectionPath.lineTo(QPoint(qBound(0, pt.x(), picture.width()), qBound(0, pt.y(), picture.height())));
        }
        update();
        return;
    }
    if (!m_pending.isEmpty())
        m_pending.last() = pt;
    else if (isFreehand())
        strokeTo(m_curPt);
    update();
}

void PaintCanvas::mouseReleaseEvent(QMouseEvent *e)
{
    if (!m_drawing || e->button() != m_strokeButton) return;
    m_curPt = toImage(e->position());
    m_drawing = false;
    if (m_tool == FreeSelect && !m_movingSelection) {
        m_selectionPath.closeSubpath();
        m_selection = m_selectionPath.boundingRect().toAlignedRect().intersected(QRect(QPoint(0, 0), imageSize()));
        if (m_selection.width() < 3 || m_selection.height() < 3) { // a click, not an area
            m_selection = QRect();
            m_selectionPath = QPainterPath();
        }
    } else if (!m_pending.isEmpty()) {
        m_pending.last() = m_curPt;
        const bool closed = m_tool == Polygon && m_pending.size() > 3
                            && QLineF(m_pending.first(), m_curPt).length() * m_zoom < 10;
        if (closed)
            m_pending.removeLast();
        if (closed || (m_tool == Curve && m_pending.size() == 4))
            finishPending();
    } else if (isShapeTool()) {
        QPainter p(&activeImage());
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(shapePen());
        drawShape(p, m_startPt, m_curPt);
    } else if (!m_stroke.isNull()) {
        QPainter p(&activeImage());
        p.setOpacity(strokeOpacity());
        p.drawImage(0, 0, m_stroke);
        p.end();
        m_stroke = QImage();
    }
    m_movingSelection = false;
    layersChanged(); // the small pictures in the list of layers
}

void PaintCanvas::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (m_tool == Polygon && m_pending.size() > 2)
        finishPending();
    else
        mousePressEvent(e);
}

void PaintCanvas::tabletEvent(QTabletEvent *e)
{
    // Only the pressure is kept: Qt turns an ignored pen event into the mouse event that draws
    m_pressure = e->type() == QEvent::TabletRelease || !e->buttons() ? 1.0 : qBound(0.05, double(e->pressure()), 1.0);
    e->ignore();
}

void PaintCanvas::leaveEvent(QEvent *e)
{
    if (onCursorMoved)
        onCursorMoved(QPoint(-1, -1));
    QWidget::leaveEvent(e);
}

QPoint PaintCanvas::toImage(const QPointF &pos) const
{
    const QPointF local = (pos - QPointF(kMargin, kMargin)) / m_zoom;
    return QPoint(qFloor(local.x()), qFloor(local.y()));
}

void PaintCanvas::updateCanvasSize()
{
    setFixedSize(int(imageSize().width() * m_zoom) + 2 * kMargin, int(imageSize().height() * m_zoom) + 2 * kMargin);
    if (onGeometryChanged)
        onGeometryChanged();
}

// ---------------------------------------------------------------------------
// Brushes and shapes
// ---------------------------------------------------------------------------
void PaintCanvas::preparePen(QPainter &p) const
{
    p.setRenderHint(QPainter::Antialiasing, m_tool != Pencil);
    if (m_tool == Eraser && m_active > 0)
        p.setCompositionMode(QPainter::CompositionMode_Clear);
    const QColor ink = m_tool == Eraser ? m_color2 : m_strokeColor;
    const Qt::PenCapStyle cap = m_tool == Pencil ? Qt::SquareCap : Qt::RoundCap;
    // A pen that is pressed harder draws a thicker line
    const double width = m_tool == Eraser ? m_brushSize : qMax(1.0, m_brushSize * HardwarePro::evaluateStylusPressureCurve(m_pressure, 1.0));
    p.setPen(QPen(ink, width, Qt::SolidLine, cap, Qt::RoundJoin));
}

double PaintCanvas::strokeOpacity() const
{
    return m_brushOpacity * (m_brushKind == Marker ? 0.5 : 1.0);
}

// Draws from the last point to this one
void PaintCanvas::strokeTo(const QPoint &to)
{
    QPainter p(m_tool == Brush ? &m_stroke : &activeImage());
    preparePen(p);
    const QPointF from = m_lastPt, end = to;
    m_lastPt = to;
    const double width = p.pen().widthF();
    if (m_tool != Brush || m_brushKind == Round) {
        if (from == end)
            p.drawPoint(end);
        else
            p.drawLine(from, end);
    } else if (m_brushKind == Calligraphy || m_brushKind == Marker) {
        // A flat nib: slanted for calligraphy, upright for the marker
        const double size = qMax(4.0, width * (m_brushKind == Marker ? 2.5 : 1.5));
        const QPointF nib = m_brushKind == Marker ? QPointF(0, size / 2) : QPointF(size / 2.83, -size / 2.83);
        p.setPen(QPen(m_strokeColor, m_brushKind == Marker ? qMax(2.0, size / 4) : 1.5, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setBrush(m_strokeColor);
        p.drawPolygon(QPolygonF(QList<QPointF>{from - nib, from + nib, end + nib, end - nib}), Qt::WindingFill);
    } else {
        // Airbrush: a wide mist of dots. Crayon: dense dots with grain in between.
        const bool mist = m_brushKind == Airbrush;
        const double radius = mist ? qMax(6.0, width * 2.5) : qMax(2.0, width);
        const int dots = qMax(6, int(mist ? radius * 1.5 : radius * radius * 0.9));
        const double length = QLineF(from, end).length();
        const int steps = qMax(1, int(length / qMax(1.0, radius / 2)));
        auto *random = QRandomGenerator::global();
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(QPen(m_strokeColor, 1));
        for (int s = 1; s <= steps; ++s) {
            const QPointF at = from + (end - from) * (double(s) / steps);
            for (int i = 0; i < dots; ++i) {
                const double angle = random->bounded(2 * M_PI);
                const double distance = radius * (mist ? random->bounded(1.0) : std::sqrt(random->bounded(1.0)));
                p.drawPoint((at + QPointF(std::cos(angle), std::sin(angle)) * distance).toPoint());
            }
        }
    }
    p.end();
    update();
}

QPainterPath PaintCanvas::pendingPath() const
{
    QPainterPath path;
    if (m_pending.size() < 2)
        return path;
    path.moveTo(m_pending.first());
    if (m_tool != Curve) {
        for (int i = 1; i < m_pending.size(); ++i)
            path.lineTo(m_pending.at(i));
    } else if (m_pending.size() == 2) {
        path.lineTo(m_pending.at(1));
    } else {
        path.cubicTo(m_pending.at(2), m_pending.size() > 3 ? m_pending.at(3) : m_pending.at(2), m_pending.at(1));
    }
    return path;
}

void PaintCanvas::finishPending()
{
    if (m_pending.isEmpty())
        return;
    QPainterPath path = pendingPath();
    if (m_tool == Polygon && m_pending.size() > 2)
        path.closeSubpath();
    m_pending.clear(); // before pushUndo(), which ends pending shapes itself
    m_drawing = false;
    pushUndo();
    QPainter p(&activeImage());
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(shapePen());
    p.drawPath(path);
    p.end();
    update();
}

void PaintCanvas::drawShape(QPainter &p, const QPoint &a, const QPoint &b) const
{
    if (m_tool == Line) p.drawLine(a, b);
    else if (m_tool == Rect) p.drawRect(QRect(a, b).normalized());
    else if (m_tool == Ellipse) p.drawEllipse(QRect(a, b).normalized());
    else if (m_tool >= RoundRect) {
        const QRectF r = QRectF(QRect(a, b).normalized());
        if (m_tool == RoundRect) {
            const double radius = qMin(r.width(), r.height()) / 5;
            p.drawRoundedRect(r, radius, radius);
            return;
        }
        QPolygonF shape;
        if (m_tool == Triangle) {
            shape << QPointF(r.center().x(), r.top()) << r.bottomRight() << r.bottomLeft();
        } else if (m_tool == Diamond) {
            shape << QPointF(r.center().x(), r.top()) << QPointF(r.right(), r.center().y())
                  << QPointF(r.center().x(), r.bottom()) << QPointF(r.left(), r.center().y());
        } else if (m_tool == Arrow) {
            const QLineF line(a, b);
            p.drawLine(line);
            const double head = qMax(10.0, m_brushSize * 3.0);
            QLineF side(b, a);
            side.setLength(qMin(head, line.length()));
            side.setAngle(QLineF(b, a).angle() + 28);
            p.drawLine(side);
            side.setAngle(QLineF(b, a).angle() - 28);
            p.drawLine(side);
            return;
        } else {
            for (int i = 0; i < 10; ++i) {
                const double angle = -M_PI / 2 + i * M_PI / 5, size = i % 2 ? 0.4 : 1.0;
                shape << r.center() + QPointF(std::cos(angle) * size * r.width() / 2, std::sin(angle) * size * r.height() / 2);
            }
        }
        p.drawPolygon(shape);
    }
}

// Scanline flood fill (Opvulling). Returns a null image when no pixel changes or memory runs out.
QImage PaintCanvas::floodFilled(const QImage &img, const QPoint &start, const QColor &fill)
{
    QImage work = img.convertToFormat(QImage::Format_ARGB32);
    if (work.isNull() || !work.rect().contains(start))
        return QImage();
    const QRgb target = work.pixel(start);
    const QRgb repl = fill.rgba();
    if (target == repl)
        return QImage();
    const int imgW = work.width();
    const int imgH = work.height();
    QList<QPoint> stack{start};
    while (!stack.isEmpty()) {
        const QPoint seed = stack.takeLast();
        int sx = seed.x();
        const int sy = seed.y();
        QRgb *row = reinterpret_cast<QRgb *>(work.scanLine(sy));
        if (row[sx] != target)
            continue;
        while (sx > 0 && row[sx - 1] == target)
            --sx;
        bool upOpen = false;
        bool downOpen = false;
        for (; sx < imgW && row[sx] == target; ++sx) {
            row[sx] = repl;
            if (sy > 0) {
                const bool hit = reinterpret_cast<const QRgb *>(work.constScanLine(sy - 1))[sx] == target;
                if (hit && !upOpen)
                    stack.append(QPoint(sx, sy - 1));
                upOpen = hit;
            }
            if (sy + 1 < imgH) {
                const bool hit = reinterpret_cast<const QRgb *>(work.constScanLine(sy + 1))[sx] == target;
                if (hit && !downOpen)
                    stack.append(QPoint(sx, sy + 1));
                downOpen = hit;
            }
        }
    }
    return work.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

// ---------------------------------------------------------------------------
// Rulers
// ---------------------------------------------------------------------------
PaintRuler::PaintRuler(Qt::Orientation orientation, PaintCanvas *canvas, QWidget *parent)
    : QWidget(parent)
    , m_orientation(orientation)
    , m_canvas(canvas)
{
    if (orientation == Qt::Horizontal)
        setFixedHeight(20);
    else
        setFixedWidth(20);
}

void PaintRuler::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), m_dark ? QColor("#2b2b2b") : QColor("#fbfbfb"));
    p.setPen(m_dark ? QColor("#c5c5c5") : QColor("#5f5f5f"));
    QFont small = font();
    small.setPixelSize(9);
    p.setFont(small);
    const bool across = m_orientation == Qt::Horizontal;
    const QPoint origin = mapFromGlobal(m_canvas->mapToGlobal(QPoint(PaintCanvas::kMargin, PaintCanvas::kMargin)));
    const int zero = across ? origin.x() : origin.y();
    const int pixels = across ? m_canvas->imageSize().width() : m_canvas->imageSize().height();
    // Numbers about 60 screen pixels apart
    int step = 10;
    for (int next : {20, 50, 100, 200, 500, 1000}) {
        if (step * m_canvas->zoom() < 60)
            step = next;
    }
    for (int v = 0; v <= pixels; v += step / 5) {
        const int at = zero + int(v * m_canvas->zoom());
        if (at < 0 || at > (across ? width() : height()))
            continue;
        const bool big = v % step == 0;
        const int length = big ? 12 : 5;
        if (across)
            p.drawLine(at, height() - length, at, height());
        else
            p.drawLine(width() - length, at, width(), at);
        if (!big)
            continue;
        if (across) {
            p.drawText(at + 3, 10, QString::number(v));
        } else {
            p.save();
            p.translate(10, at + 3);
            p.rotate(90);
            p.drawText(0, 3, QString::number(v));
            p.restore();
        }
    }
}
