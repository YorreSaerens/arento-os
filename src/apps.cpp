#include "apps.h"
#include "icons.h"
#include "accessibility.h"
#include "security.h"
#include "printhelper.h"
#include "startmenu.h"
#include "useraccount.h"
#include <QShortcut>
#include <QKeySequence>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QStackedWidget>
#include <QListWidget>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QLineEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QFileDialog>
#include <QCompleter>
#include <QFileSystemModel>
#include <QCheckBox>
#include "acrylic.h"
#include <QColorDialog>
#include <QInputDialog>
#include <QPainter>
#include <QMouseEvent>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSettings>
#include <QProcess>
#include <QFile>
#include <QDateTime>
#include <QLocale>
#include <QWindow>
#include <pwd.h>
#include <unistd.h>
#include <QProcess>
#include <QDateTime>
#include <QTimeZone>
#include <QTransform>
#include <QApplication>
#include <QToolButton>
#include <QMenu>
#include <QAction>
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QResizeEvent>
#include <QImage>
#include <QPalette>
#include <QTime>
#include "fluentfont.h"
#include <memory>

// ============================================================================
// 1. PhotoViewer (Windows 11 Foto's-app)
// ============================================================================
PhotoViewer::PhotoViewer(const QString &initialPath, QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Foto's");
    resize(920, 620);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    auto *bar = new QWidget(this);
    bar->setObjectName("appBar");
    bar->setFixedHeight(44);
    auto *bl = new QHBoxLayout(bar);
    bl->setContentsMargins(12, 4, 12, 4);
    bl->setSpacing(6);

    auto makeBtn = [&](const QString &txt, const QString &tip) {
        auto *b = new QPushButton(txt, bar);
        b->setObjectName("toolBtn");
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };

    auto *btnOpen = makeBtn("Openen", "Afbeelding openen");
    auto *btnPrev = makeBtn("\u25C0", "Vorige afbeelding");
    auto *btnNext = makeBtn("\u25B6", "Volgende afbeelding");
    auto *btnZoomOut = makeBtn("\u2212", "Uitzoomen");
    auto *btnZoom100 = makeBtn("100%", "Ware grootte");
    auto *btnZoomIn = makeBtn("+", "Inzoomen");
    auto *btnRot = makeBtn("\u21BB Draaien", "90° rechtsom draaien");
    auto *btnFlip = makeBtn("\u21C4 Spiegelen", "Horizontaal spiegelen");
    auto *btnCrop169 = makeBtn("Snijden 16:9", "Midden bijsnijden naar 16:9");
    auto *btnCrop11 = makeBtn("1:1", "Midden bijsnijden naar vierkant 1:1");
    auto *filterCombo = new QComboBox(bar);
    filterCombo->addItems({"Origineel", "Zwart-wit", "Sepia", "Helderder", "Hoog contrast"});
    filterCombo->setFixedWidth(115);
    auto *btnSaveAs = makeBtn("Opslaan als...", "Bewerkte afbeelding opslaan");
    auto *btnPrint = makeBtn("Afdrukken…", "Afbeelding afdrukken, passend op de pagina (Ctrl+P; Ctrl+Shift+P: voorbeeld)");
    auto *btnWp = makeBtn("Als achtergrond", "Instellen als bureaubladachtergrond");
    btnWp->setObjectName("primaryBtn");

    connect(btnOpen, &QPushButton::clicked, this, [this] {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        const QString p = QFileDialog::getOpenFileName(this, "Afbeelding openen", dir,
            "Afbeeldingen (*.png *.jpg *.jpeg *.webp *.bmp *.gif)");
        if (!p.isEmpty()) openImage(p);
    });
    connect(btnPrev, &QPushButton::clicked, this, [this] { stepImage(-1); });
    connect(btnNext, &QPushButton::clicked, this, [this] { stepImage(1); });
    connect(btnZoomOut, &QPushButton::clicked, this, [this] { m_zoom = qMax(0.2, m_zoom / 1.25); renderImage(); });
    connect(btnZoom100, &QPushButton::clicked, this, [this] { m_zoom = 1.0; renderImage(); });
    connect(btnZoomIn, &QPushButton::clicked, this, [this] { m_zoom = qMin(5.0, m_zoom * 1.25); renderImage(); });
    connect(btnRot, &QPushButton::clicked, this, [this] { m_rotation = (m_rotation + 90) % 360; renderImage(); });
    connect(btnFlip, &QPushButton::clicked, this, [this] { m_flipH = !m_flipH; renderImage(); });
    connect(btnCrop169, &QPushButton::clicked, this, [this] {
        if (m_origPixmap.isNull()) return;
        m_origPixmap = QPixmap::fromImage(cropAspect(m_origPixmap.toImage(), 16.0 / 9.0));
        renderImage();
    });
    connect(btnCrop11, &QPushButton::clicked, this, [this] {
        if (m_origPixmap.isNull()) return;
        m_origPixmap = QPixmap::fromImage(cropAspect(m_origPixmap.toImage(), 1.0));
        renderImage();
    });
    connect(filterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        m_filterIdx = idx;
        renderImage();
    });
    connect(btnSaveAs, &QPushButton::clicked, this, [this] {
        if (m_origPixmap.isNull()) return;
        const QString out = QFileDialog::getSaveFileName(this, "Bewerkte foto opslaan",
            QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/bewerkt.png",
            "PNG (*.png);;JPEG (*.jpg)");
        if (!out.isEmpty() && buildProcessedPixmap().save(out))
            m_infoLabel->setText("Opgeslagen: " + out);
    });
    connect(btnPrint, &QPushButton::clicked, this, [this] { printImage(false); });
    {
        auto *scPrint = new QShortcut(QKeySequence::Print, this);
        scPrint->setContext(Qt::WidgetWithChildrenShortcut);
        connect(scPrint, &QShortcut::activated, this, [this] { printImage(false); });
        auto *scPreview = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), this);
        scPreview->setContext(Qt::WidgetWithChildrenShortcut);
        connect(scPreview, &QShortcut::activated, this, [this] { printImage(true); });
    }
    connect(btnWp, &QPushButton::clicked, this, [this] {
        if (!m_currentPath.isEmpty()) {
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("desktop/wallpaper", m_currentPath);
            emit wallpaperSelected(m_currentPath);
        }
    });

    bl->addWidget(btnOpen);
    bl->addWidget(btnPrev);
    bl->addWidget(btnNext);
    bl->addWidget(btnZoomOut);
    bl->addWidget(btnZoom100);
    bl->addWidget(btnZoomIn);
    bl->addWidget(btnRot);
    bl->addWidget(btnFlip);
    bl->addWidget(btnCrop169);
    bl->addWidget(btnCrop11);
    bl->addWidget(filterCombo);
    bl->addWidget(btnSaveAs);
    bl->addWidget(btnPrint);
    bl->addStretch();
    bl->addWidget(btnWp);

    m_scroll = new QScrollArea(this);
    m_scroll->setAlignment(Qt::AlignCenter);
    m_scroll->setWidgetResizable(false);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_imgLabel = new QLabel("Klik op 'Openen' om een afbeelding te bekijken.", m_scroll);
    m_imgLabel->setAlignment(Qt::AlignCenter);
    m_scroll->setWidget(m_imgLabel);

    m_infoLabel = new QLabel("Geen afbeelding geladen", this);
    m_infoLabel->setObjectName("statusBar");

    vl->addWidget(bar);
    vl->addWidget(m_scroll, 1);
    vl->addWidget(m_infoLabel);

    setFocusPolicy(Qt::StrongFocus);
    setDarkTheme(false);
    if (!initialPath.isEmpty())
        openImage(initialPath);
}

void PhotoViewer::printImage(bool preview)
{
    if (m_origPixmap.isNull()) {
        m_infoLabel->setText("Geen afbeelding om af te drukken.");
        return;
    }
    const QString name = QFileInfo(m_currentPath).fileName();
    if (ArentoPrint::printImage(this, buildProcessedPixmap().toImage(), name, preview) && !preview)
        m_infoLabel->setText("Afgedrukt: " + name);
}

void PhotoViewer::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "PhotoViewer, QScrollArea { background: #141416; color: #f3f3f3; }"
            "QWidget#appBar { background: #202024; border-bottom: 1px solid #303036; }"
            "QPushButton#toolBtn { background: transparent; color: #f3f3f3; border: none; border-radius: 6px; padding: 6px 10px; font-size: 12px; }"
            "QPushButton#toolBtn:hover { background: rgba(255,255,255,16); }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 12px; font-size: 12px; font-weight: bold; }"
            "QLabel#statusBar { background: #202024; color: #a1a1aa; padding: 5px 14px; font-size: 11px; border-top: 1px solid #303036; }");
    } else {
        setStyleSheet(
            "PhotoViewer, QScrollArea { background: #f3f3f6; color: #1a1a1a; }"
            "QWidget#appBar { background: #ffffff; border-bottom: 1px solid #e2e2e8; }"
            "QPushButton#toolBtn { background: transparent; color: #1a1a1a; border: none; border-radius: 6px; padding: 6px 10px; font-size: 12px; }"
            "QPushButton#toolBtn:hover { background: rgba(0,0,0,10); }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 12px; font-size: 12px; font-weight: bold; }"
            "QLabel#statusBar { background: #ffffff; color: #52525b; padding: 5px 14px; font-size: 11px; border-top: 1px solid #e2e2e8; }");
    }
}

void PhotoViewer::openImage(const QString &path)
{
    QPixmap pm(path);
    if (pm.isNull())
        return;
    m_currentPath = path;
    m_origPixmap = pm;
    m_rotation = 0;
    m_filterIdx = 0;
    m_flipH = false;
    m_zoom = 1.0;

    // Fit large images nicely into viewport
    if (pm.width() > 820 || pm.height() > 480)
        m_zoom = qMin(820.0 / pm.width(), 480.0 / pm.height());

    const QFileInfo fi(path);
    QDir dir(fi.absolutePath());
    m_siblings.clear();
    for (const QFileInfo &e : dir.entryInfoList({"*.png", "*.jpg", "*.jpeg", "*.webp", "*.bmp", "*.gif"}, QDir::Files, QDir::Name))
        m_siblings << e.absoluteFilePath();

    setWindowTitle(fi.fileName() + " \u2014 Foto's");
    renderImage();
}

QImage PhotoViewer::applyFilter(const QImage &src, int filterIdx)
{
    if (src.isNull() || filterIdx <= 0) return src;
    QImage img = src.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int r = qRed(row[x]), g = qGreen(row[x]), b = qBlue(row[x]), a = qAlpha(row[x]);
            if (filterIdx == 1) { // Zwart-wit
                const int gr = qGray(r, g, b);
                row[x] = qRgba(gr, gr, gr, a);
            } else if (filterIdx == 2) { // Sepia
                const int nr = qMin(255, int(0.393 * r + 0.769 * g + 0.189 * b));
                const int ng = qMin(255, int(0.349 * r + 0.686 * g + 0.168 * b));
                const int nb = qMin(255, int(0.272 * r + 0.534 * g + 0.131 * b));
                row[x] = qRgba(nr, ng, nb, a);
            } else if (filterIdx == 3) { // Helderder
                row[x] = qRgba(qMin(255, r + 28), qMin(255, g + 28), qMin(255, b + 28), a);
            } else if (filterIdx == 4) { // Hoog contrast
                auto c = [](int v) { return qBound(0, int((v - 128) * 1.35 + 128), 255); };
                row[x] = qRgba(c(r), c(g), c(b), a);
            }
        }
    }
    return img;
}

QImage PhotoViewer::cropAspect(const QImage &src, double aspectRatio)
{
    if (src.isNull() || aspectRatio <= 0.0) return src;
    int w = src.width();
    int h = src.height();
    if (double(w) / double(h) > aspectRatio)
        w = qMax(1, int(h * aspectRatio));
    else
        h = qMax(1, int(w / aspectRatio));
    const int x = (src.width() - w) / 2;
    const int y = (src.height() - h) / 2;
    return src.copy(x, y, w, h);
}

QPixmap PhotoViewer::buildProcessedPixmap() const
{
    if (m_origPixmap.isNull()) return QPixmap();
    QImage img = applyFilter(m_origPixmap.toImage(), m_filterIdx);
    if (m_flipH) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        img = img.flipped(Qt::Horizontal);
#else
        img = img.mirrored(true, false);
#endif
    }
    QPixmap pm = QPixmap::fromImage(img);
    if (m_rotation != 0)
        pm = pm.transformed(QTransform().rotate(m_rotation), Qt::SmoothTransformation);
    return pm;
}

void PhotoViewer::renderImage()
{
    if (m_origPixmap.isNull())
        return;
    const QPixmap pm = buildProcessedPixmap();
    const QSize targetSize(qMax(16, int(pm.width() * m_zoom)), qMax(16, int(pm.height() * m_zoom)));
    const QPixmap scaled = pm.scaled(targetSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_imgLabel->setPixmap(scaled);
    m_imgLabel->resize(scaled.size());
    m_infoLabel->setText(QString("%1   |   %2 \u00D7 %3 px   |   Zoom: %4%")
        .arg(QFileInfo(m_currentPath).fileName())
        .arg(m_origPixmap.width()).arg(m_origPixmap.height())
        .arg(int(m_zoom * 100)));
}

void PhotoViewer::stepImage(int delta)
{
    if (m_siblings.size() < 2) return;
    const int idx = m_siblings.indexOf(m_currentPath);
    if (idx < 0) return;
    const int next = (idx + delta + m_siblings.size()) % m_siblings.size();
    openImage(m_siblings[next]);
}

// ============================================================================
// 2. PaintApp (Windows 11 Paint)
// ============================================================================
class PaintCanvas : public QWidget
{
public:
    enum Tool { Brush, Eraser, Line, Rect, Ellipse, Text };

    explicit PaintCanvas(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumSize(780, 480);
        m_bgLayer = QImage(960, 560, QImage::Format_ARGB32_Premultiplied);
        m_bgLayer.fill(Qt::white);
        m_fgLayer = QImage(960, 560, QImage::Format_ARGB32_Premultiplied);
        m_fgLayer.fill(Qt::transparent);
    }

    void setTool(Tool t) { m_tool = t; }
    void setColor(const QColor &c) { m_color = c; }
    void setBrushSize(int s) { m_brushSize = s; }
    void setActiveLayer(int idx) { m_activeLayer = qBound(0, idx, 1); }
    void setForegroundVisible(bool vis) { m_fgVisible = vis; update(); }
    QColor color() const { return m_color; }

    void mergeLayers()
    {
        pushUndo();
        QPainter p(&m_bgLayer);
        p.drawImage(0, 0, m_fgLayer);
        m_fgLayer.fill(Qt::transparent);
        update();
    }

    void pushUndo()
    {
        m_undo.append({m_bgLayer, m_fgLayer});
        if (m_undo.size() > 20)
            m_undo.removeFirst();
    }

    void undo()
    {
        if (!m_undo.isEmpty()) {
            const auto prev = m_undo.takeLast();
            m_bgLayer = prev.first;
            m_fgLayer = prev.second;
            update();
        }
    }

    void clearCanvas(const QColor &fill = Qt::white)
    {
        pushUndo();
        if (m_activeLayer == 1)
            m_fgLayer.fill(Qt::transparent);
        else
            m_bgLayer.fill(fill);
        update();
    }

    bool loadImage(const QString &path)
    {
        QImage loaded(path);
        if (loaded.isNull()) return false;
        pushUndo();
        m_bgLayer = loaded.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        m_fgLayer = QImage(m_bgLayer.size(), QImage::Format_ARGB32_Premultiplied);
        m_fgLayer.fill(Qt::transparent);
        setMinimumSize(m_bgLayer.size());
        update();
        return true;
    }

    QImage flattened() const
    {
        QImage flat = m_bgLayer.copy();
        if (m_fgVisible) {
            QPainter p(&flat);
            p.drawImage(0, 0, m_fgLayer);
        }
        return flat;
    }

    bool saveImage(const QString &path) const
    {
        return flattened().save(path);
    }

protected:
    QImage &activeImage() { return m_activeLayer == 1 ? m_fgLayer : m_bgLayer; }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.drawImage(0, 0, m_bgLayer);
        if (m_fgVisible)
            p.drawImage(0, 0, m_fgLayer);
        if (m_drawing && (m_tool == Line || m_tool == Rect || m_tool == Ellipse)) {
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(m_color, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            drawShape(p, m_startPt, m_curPt);
        }
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        if (m_tool == Text) {
            bool ok = false;
            const QString txt = QInputDialog::getText(this, "Tekst toevoegen", "Typ tekst voor op het canvas:", QLineEdit::Normal, "", &ok);
            if (ok && !txt.isEmpty()) {
                pushUndo();
                QPainter p(&activeImage());
                p.setRenderHint(QPainter::TextAntialiasing);
                p.setPen(m_color);
                QFont f("Sans Serif", qMax(12, m_brushSize * 3));
                p.setFont(f);
                p.drawText(e->pos(), txt);
                update();
            }
            return;
        }
        pushUndo();
        m_drawing = true;
        m_startPt = e->pos();
        m_lastPt = e->pos();
        m_curPt = e->pos();
        if (m_tool == Brush || m_tool == Eraser) {
            QPainter p(&activeImage());
            p.setRenderHint(QPainter::Antialiasing);
            if (m_tool == Eraser && m_activeLayer == 1)
                p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.setPen(QPen(m_tool == Eraser ? Qt::white : m_color, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPoint(m_lastPt);
            update();
        }
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!m_drawing) return;
        m_curPt = e->pos();
        if (m_tool == Brush || m_tool == Eraser) {
            QPainter p(&activeImage());
            p.setRenderHint(QPainter::Antialiasing);
            if (m_tool == Eraser && m_activeLayer == 1)
                p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.setPen(QPen(m_tool == Eraser ? Qt::white : m_color, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(m_lastPt, m_curPt);
            m_lastPt = m_curPt;
        }
        update();
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (!m_drawing || e->button() != Qt::LeftButton) return;
        m_curPt = e->pos();
        if (m_tool == Line || m_tool == Rect || m_tool == Ellipse) {
            QPainter p(&activeImage());
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(m_color, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            drawShape(p, m_startPt, m_curPt);
        }
        m_drawing = false;
        update();
    }

private:
    void drawShape(QPainter &p, const QPoint &a, const QPoint &b) const
    {
        if (m_tool == Line) p.drawLine(a, b);
        else if (m_tool == Rect) p.drawRect(QRect(a, b).normalized());
        else if (m_tool == Ellipse) p.drawEllipse(QRect(a, b).normalized());
    }

    QImage m_bgLayer;
    QImage m_fgLayer;
    QList<QPair<QImage, QImage>> m_undo;
    Tool m_tool = Brush;
    QColor m_color = QColor("#1a1a1a");
    int m_brushSize = 4;
    int m_activeLayer = 0;
    bool m_fgVisible = true;
    bool m_drawing = false;
    QPoint m_startPt;
    QPoint m_lastPt;
    QPoint m_curPt;
};

PaintApp::PaintApp(QWidget *parent)
    : QWidget(parent)
    , m_canvas(new PaintCanvas(this))
    , m_status(new QLabel("Penseel  |  960 \u00D7 560 px", this))
{
    setWindowTitle("Paint");
    resize(980, 640);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    auto *ribbon = new QWidget(this);
    ribbon->setObjectName("ribbon");
    auto *rl = new QHBoxLayout(ribbon);
    rl->setContentsMargins(10, 6, 10, 6);
    rl->setSpacing(6);

    auto makeBtn = [&](const QString &txt) {
        auto *b = new QPushButton(txt, ribbon);
        b->setObjectName("toolBtn");
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };

    auto *btnOpen = makeBtn("Openen");
    auto *btnSave = makeBtn("Opslaan");
    auto *btnPrint = makeBtn("Afdrukken…");
    btnPrint->setToolTip("Canvas afdrukken (Ctrl+P; Ctrl+Shift+P: afdrukvoorbeeld)");
    auto *btnUndo = makeBtn("\u21B6 Ongedaan");
    auto *btnClear = makeBtn("Wissen");
    auto *btnBrush = makeBtn("Penseel");
    auto *btnEraser = makeBtn("Gum");
    auto *btnLine = makeBtn("Lijn");
    auto *btnRect = makeBtn("Rechthoek");
    auto *btnCircle = makeBtn("Cirkel");
    auto *btnText = makeBtn("Tekst");
    auto *btnFill = makeBtn("Vullen");
    auto *layerCombo = new QComboBox(ribbon);
    layerCombo->addItems({"Laag 1 (Achtergrond)", "Laag 2 (Voorgrond)"});
    auto *fgVisChk = new QCheckBox("Laag 2", ribbon);
    fgVisChk->setChecked(true);
    auto *btnMerge = makeBtn("Samenvoegen");

    connect(btnOpen, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getOpenFileName(this, "Afbeelding openen", QDir::homePath(), "Afbeeldingen (*.png *.jpg *.bmp)");
        if (!p.isEmpty()) openImage(p);
    });
    connect(btnPrint, &QPushButton::clicked, this, [this] { printCanvas(false); });
    {
        auto *scPrint = new QShortcut(QKeySequence::Print, this);
        scPrint->setContext(Qt::WidgetWithChildrenShortcut);
        connect(scPrint, &QShortcut::activated, this, [this] { printCanvas(false); });
        auto *scPreview = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), this);
        scPreview->setContext(Qt::WidgetWithChildrenShortcut);
        connect(scPreview, &QShortcut::activated, this, [this] { printCanvas(true); });
    }
    connect(btnSave, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getSaveFileName(this, "Afbeelding opslaan",
            QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/tekening.png", "PNG (*.png);;JPEG (*.jpg)");
        if (!p.isEmpty() && m_canvas->saveImage(p))
            m_status->setText("Opgeslagen: " + p);
    });
    connect(btnUndo, &QPushButton::clicked, m_canvas, &PaintCanvas::undo);
    connect(btnClear, &QPushButton::clicked, this, [this] { m_canvas->clearCanvas(Qt::white); });
    connect(btnBrush, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Brush); m_status->setText("Gereedschap: Penseel"); });
    connect(btnEraser, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Eraser); m_status->setText("Gereedschap: Gum"); });
    connect(btnLine, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Line); m_status->setText("Gereedschap: Lijn"); });
    connect(btnRect, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Rect); m_status->setText("Gereedschap: Rechthoek"); });
    connect(btnCircle, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Ellipse); m_status->setText("Gereedschap: Cirkel"); });
    connect(btnText, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Text); m_status->setText("Gereedschap: Tekst (klik op canvas)"); });
    connect(btnFill, &QPushButton::clicked, this, [this] { m_canvas->clearCanvas(m_canvas->color()); });
    connect(layerCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        m_canvas->setActiveLayer(idx);
        m_status->setText(idx == 1 ? "Actieve laag: Voorgrond (transparant)" : "Actieve laag: Achtergrond");
    });
    connect(fgVisChk, &QCheckBox::toggled, m_canvas, &PaintCanvas::setForegroundVisible);
    connect(btnMerge, &QPushButton::clicked, this, [this] {
        m_canvas->mergeLayers();
        m_status->setText("Lagen samengevoegd naar Achtergrond.");
    });

    auto *sizeSlider = new QSlider(Qt::Horizontal, ribbon);
    sizeSlider->setRange(1, 32);
    sizeSlider->setValue(4);
    sizeSlider->setFixedWidth(72);
    connect(sizeSlider, &QSlider::valueChanged, m_canvas, &PaintCanvas::setBrushSize);

    rl->addWidget(btnOpen);
    rl->addWidget(btnSave);
    rl->addWidget(btnPrint);
    rl->addWidget(btnUndo);
    rl->addWidget(btnClear);
    rl->addSpacing(6);
    rl->addWidget(btnBrush);
    rl->addWidget(btnEraser);
    rl->addWidget(btnLine);
    rl->addWidget(btnRect);
    rl->addWidget(btnCircle);
    rl->addWidget(btnText);
    rl->addWidget(btnFill);
    rl->addSpacing(6);
    rl->addWidget(layerCombo);
    rl->addWidget(fgVisChk);
    rl->addWidget(btnMerge);
    rl->addSpacing(6);
    rl->addWidget(new QLabel("Dikte:", ribbon));
    rl->addWidget(sizeSlider);
    rl->addSpacing(6);

    const char *swatches[] = {"#1a1a1a", "#dc2626", "#f97316", "#eab308", "#16a34a", "#0067c0", "#7c3aed", "#ffffff"};
    for (const char *hex : swatches) {
        auto *sw = new QPushButton(ribbon);
        sw->setFixedSize(20, 20);
        sw->setFocusPolicy(Qt::NoFocus);
        sw->setStyleSheet(QString("QPushButton { background: %1; border: 1px solid #888; border-radius: 10px; }").arg(hex));
        const QColor col(hex);
        connect(sw, &QPushButton::clicked, this, [this, col] { m_canvas->setColor(col); });
        rl->addWidget(sw);
    }
    auto *btnColor = makeBtn("Kleur...");
    connect(btnColor, &QPushButton::clicked, this, [this] {
        const QColor c = QColorDialog::getColor(m_canvas->color(), this, "Kies een kleur");
        if (c.isValid()) m_canvas->setColor(c);
    });
    rl->addWidget(btnColor);
    rl->addStretch();

    auto *sc = new QScrollArea(this);
    sc->setWidget(m_canvas);
    sc->setAlignment(Qt::AlignCenter);
    sc->setFrameShape(QFrame::NoFrame);

    m_status->setObjectName("statusBar");

    vl->addWidget(ribbon);
    vl->addWidget(sc, 1);
    vl->addWidget(m_status);
    setFocusPolicy(Qt::StrongFocus);
    setDarkTheme(false);
}

bool PaintApp::openImage(const QString &path)
{
    if (!m_canvas->loadImage(path))
        return false;
    m_currentPath = path;
    setWindowTitle(QFileInfo(path).fileName() + " — Paint");
    m_status->setText("Geopend: " + path);
    return true;
}

void PaintApp::printCanvas(bool preview)
{
    const QString name = m_currentPath.isEmpty() ? QStringLiteral("Tekening") : QFileInfo(m_currentPath).fileName();
    if (ArentoPrint::printImage(this, m_canvas->flattened(), name, preview) && !preview)
        m_status->setText("Afgedrukt: " + name);
}

void PaintApp::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "PaintApp, QScrollArea { background: #1e1e22; color: #f3f3f3; }"
            "QWidget#ribbon { background: #26262b; border-bottom: 1px solid #383840; }"
            "QPushButton#toolBtn { background: transparent; color: #f3f3f3; border: 1px solid #3c3c44; border-radius: 5px; padding: 4px 8px; font-size: 11px; }"
            "QPushButton#toolBtn:hover { background: #383842; }"
            "QLabel#statusBar { background: #26262b; color: #a1a1aa; padding: 4px 12px; font-size: 11px; border-top: 1px solid #383840; }");
    } else {
        setStyleSheet(
            "PaintApp, QScrollArea { background: #e8eaef; color: #1a1a1a; }"
            "QWidget#ribbon { background: #f8f9fb; border-bottom: 1px solid #dcdfe6; }"
            "QPushButton#toolBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 5px; padding: 4px 8px; font-size: 11px; }"
            "QPushButton#toolBtn:hover { background: #eef4fa; }"
            "QLabel#statusBar { background: #f8f9fb; color: #52525b; padding: 4px 12px; font-size: 11px; border-top: 1px solid #dcdfe6; }");
    }
}

// ============================================================================
// 3. ClockApp (Windows 11 Klok: Focus, Timer, Stopwatch, Wereldklok)
// ============================================================================
ClockApp::ClockApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Klok");
    resize(780, 500);

    auto *hl = new QHBoxLayout(this);
    hl->setContentsMargins(0, 0, 0, 0);
    hl->setSpacing(0);

    auto *nav = new QListWidget(this);
    nav->setObjectName("clockNav");
    nav->setFixedWidth(185);
    nav->addItems({"Focussessies", "Timer", "Stopwatch", "Wereldklok"});

    auto *pages = new QStackedWidget(this);
    pages->addWidget(buildFocusPage());
    pages->addWidget(buildTimerPage());
    pages->addWidget(buildStopwatchPage());
    pages->addWidget(buildWorldClockPage());

    connect(nav, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
    nav->setCurrentRow(0);

    hl->addWidget(nav);
    hl->addWidget(pages, 1);

    auto *worldTimer = new QTimer(this);
    connect(worldTimer, &QTimer::timeout, this, [this] {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        for (const auto &pair : m_worldClocks) {
            const QDateTime local = now.toTimeZone(QTimeZone(pair.second));
            pair.first->setText(QString("<b style='font-size:22px;'>%1</b><br><span style='color:#71717a;font-size:11px;'>%2</span>")
                .arg(local.toString("HH:mm:ss"), QLocale().toString(local, "ddd d MMM")));
        }
    });
    worldTimer->start(1000);
    setDarkTheme(false);
}

void ClockApp::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "ClockApp { background: #191919; color: #f3f3f3; }"
            "QListWidget#clockNav { background: #202020; border: none; border-right: 1px solid #303030; padding: 10px 6px; outline: none; }"
            "QListWidget#clockNav::item { padding: 10px 12px; border-radius: 6px; color: #f3f3f3; font-size: 13px; }"
            "QListWidget#clockNav::item:selected { background: #333338; border-left: 3px solid #60cdff; font-weight: bold; }"
            "QWidget#clockCard { background: #252529; border: 1px solid #35353c; border-radius: 10px; }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 8px 18px; font-size: 13px; font-weight: bold; }"
            "QPushButton#secBtn { background: #2e2e34; color: #f3f3f3; border: 1px solid #42424a; border-radius: 6px; padding: 8px 14px; font-size: 13px; }");
    } else {
        setStyleSheet(
            "ClockApp { background: #f3f3f6; color: #1a1a1a; }"
            "QListWidget#clockNav { background: #f3f3f6; border: none; border-right: 1px solid #e2e2e8; padding: 10px 6px; outline: none; }"
            "QListWidget#clockNav::item { padding: 10px 12px; border-radius: 6px; color: #1a1a1a; font-size: 13px; }"
            "QListWidget#clockNav::item:selected { background: #e5e7ef; border-left: 3px solid #0067c0; font-weight: bold; }"
            "QWidget#clockCard { background: #ffffff; border: 1px solid #e2e2e8; border-radius: 10px; }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 8px 18px; font-size: 13px; font-weight: bold; }"
            "QPushButton#secBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 8px 14px; font-size: 13px; }");
    }
}

QWidget *ClockApp::buildFocusPage()
{
    auto *p = new QWidget(this);
    auto *vl = new QVBoxLayout(p);
    vl->setContentsMargins(32, 28, 32, 28);
    vl->setSpacing(16);
    vl->addWidget(new QLabel("<b style='font-size:20px;'>Focussessies</b>", p));

    m_focusDisp = new QLabel("25:00", p);
    m_focusDisp->setAlignment(Qt::AlignCenter);
    m_focusDisp->setStyleSheet("font-size: 56px; font-weight: bold;");
    vl->addWidget(m_focusDisp);

    auto *presets = new QHBoxLayout();
    presets->addStretch();
    for (int mins : {15, 25, 45}) {
        auto *b = new QPushButton(QString("%1 min").arg(mins), p);
        b->setObjectName("secBtn");
        connect(b, &QPushButton::clicked, this, [this, mins] {
            m_focusRunning = false;
            m_focusTimer->stop();
            m_focusBtn->setText("Focus starten");
            m_focusSecs = mins * 60;
            m_focusDisp->setText(QString("%1:00").arg(mins, 2, 10, QChar('0')));
        });
        presets->addWidget(b);
    }
    presets->addStretch();
    vl->addLayout(presets);

    m_focusBtn = new QPushButton("Focus starten", p);
    m_focusBtn->setObjectName("primaryBtn");
    m_focusTimer = new QTimer(this);
    m_focusTimer->setInterval(1000);
    connect(m_focusTimer, &QTimer::timeout, this, [this] {
        if (m_focusSecs > 0) {
            --m_focusSecs;
            m_focusDisp->setText(QString("%1:%2").arg(m_focusSecs / 60, 2, 10, QChar('0')).arg(m_focusSecs % 60, 2, 10, QChar('0')));
        } else {
            m_focusTimer->stop();
            m_focusRunning = false;
            m_focusBtn->setText("Focus starten");
            emit notificationRequested("Focussessie voltooid", "Goed gedaan! Tijd voor een korte pauze.");
        }
    });
    connect(m_focusBtn, &QPushButton::clicked, this, [this] {
        m_focusRunning = !m_focusRunning;
        if (m_focusRunning) { m_focusTimer->start(); m_focusBtn->setText("Pauzeren"); }
        else { m_focusTimer->stop(); m_focusBtn->setText("Hervatten"); }
    });
    vl->addWidget(m_focusBtn, 0, Qt::AlignHCenter);
    vl->addStretch();
    return p;
}

QStringList ClockApp::buildSystemdAlarmArgs(const QString &hhmm, const QString &label)
{
    const QString cal = QString("*-*-* %1:00").arg(hhmm.isEmpty() ? "08:00" : hhmm);
    return {"--user", "--on-calendar=" + cal, "notify-send", "Arento Wekker",
            label.isEmpty() ? "Je wekker gaat af!" : label};
}

QWidget *ClockApp::buildTimerPage()
{
    auto *p = new QWidget(this);
    auto *vl = new QVBoxLayout(p);
    vl->setContentsMargins(32, 28, 32, 28);
    vl->setSpacing(14);
    vl->addWidget(new QLabel("<b style='font-size:20px;'>Timer</b>", p));

    m_timerDisp = new QLabel("05:00", p);
    m_timerDisp->setAlignment(Qt::AlignCenter);
    m_timerDisp->setStyleSheet("font-size: 56px; font-weight: bold;");
    vl->addWidget(m_timerDisp);

    auto *setRow = new QHBoxLayout();
    setRow->addStretch();
    m_timerMin = new QSpinBox(p); m_timerMin->setRange(0, 180); m_timerMin->setValue(5); m_timerMin->setSuffix(" min");
    m_timerSec = new QSpinBox(p); m_timerSec->setRange(0, 59); m_timerSec->setValue(0); m_timerSec->setSuffix(" sec");
    setRow->addWidget(m_timerMin);
    setRow->addWidget(m_timerSec);
    setRow->addStretch();
    vl->addLayout(setRow);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    m_timerBtn = new QPushButton("Starten", p);
    m_timerBtn->setObjectName("primaryBtn");
    auto *resetBtn = new QPushButton("Reset", p);
    resetBtn->setObjectName("secBtn");
    btnRow->addWidget(m_timerBtn);
    btnRow->addWidget(resetBtn);
    btnRow->addStretch();
    vl->addLayout(btnRow);

    // Background systemd --user Alarm (fires even when ClockApp is closed)
    auto *alRow = new QHBoxLayout();
    auto *alTime = new QLineEdit("08:00", p); alTime->setFixedWidth(70);
    auto *alLbl  = new QLineEdit("Ochtendwekker", p);
    auto *alBtn  = new QPushButton("Achtergrondwekker plannen (systemd)", p);
    alBtn->setObjectName("secBtn");
    auto *alStatus = new QLabel("", p);
    alStatus->setStyleSheet("font-size: 11px; color: #71717a;");
    connect(alBtn, &QPushButton::clicked, this, [alTime, alLbl, alStatus] {
        const QString t = alTime->text().trimmed();
        const QString l = alLbl->text().trimmed();
        if (QProcess::startDetached("systemd-run", buildSystemdAlarmArgs(t, l)))
            alStatus->setText("Wekker gepland om " + t + " (blijft actief op de achtergrond).");
        else
            alStatus->setText("Kon systemd-run niet starten.");
    });
    alRow->addWidget(new QLabel("Wekker (HH:mm):", p));
    alRow->addWidget(alTime);
    alRow->addWidget(alLbl, 1);
    alRow->addWidget(alBtn);
    vl->addSpacing(12);
    vl->addLayout(alRow);
    vl->addWidget(alStatus);

    m_countdownTimer = new QTimer(this);
    m_countdownTimer->setInterval(1000);
    connect(m_countdownTimer, &QTimer::timeout, this, [this] {
        if (m_timerSecs > 0) {
            --m_timerSecs;
            m_timerDisp->setText(QString("%1:%2").arg(m_timerSecs / 60, 2, 10, QChar('0')).arg(m_timerSecs % 60, 2, 10, QChar('0')));
        } else {
            m_countdownTimer->stop();
            m_timerRunning = false;
            m_timerBtn->setText("Starten");
            emit notificationRequested("Timer afgelopen", "Je ingestelde timer is klaar!");
        }
    });
    connect(m_timerBtn, &QPushButton::clicked, this, [this] {
        if (!m_timerRunning) {
            if (m_timerSecs <= 0) m_timerSecs = m_timerMin->value() * 60 + m_timerSec->value();
            m_timerRunning = true;
            m_countdownTimer->start();
            m_timerBtn->setText("Pauzeren");
        } else {
            m_timerRunning = false;
            m_countdownTimer->stop();
            m_timerBtn->setText("Hervatten");
        }
    });
    connect(resetBtn, &QPushButton::clicked, this, [this] {
        m_timerRunning = false;
        m_countdownTimer->stop();
        m_timerSecs = m_timerMin->value() * 60 + m_timerSec->value();
        m_timerDisp->setText(QString("%1:%2").arg(m_timerSecs / 60, 2, 10, QChar('0')).arg(m_timerSecs % 60, 2, 10, QChar('0')));
        m_timerBtn->setText("Starten");
    });
    vl->addStretch();
    return p;
}

QWidget *ClockApp::buildStopwatchPage()
{
    auto *p = new QWidget(this);
    auto *vl = new QVBoxLayout(p);
    vl->setContentsMargins(32, 28, 32, 28);
    vl->setSpacing(14);
    vl->addWidget(new QLabel("<b style='font-size:20px;'>Stopwatch</b>", p));

    m_swDisp = new QLabel("00:00.00", p);
    m_swDisp->setAlignment(Qt::AlignCenter);
    m_swDisp->setStyleSheet("font-size: 52px; font-weight: bold;");
    vl->addWidget(m_swDisp);

    auto *row = new QHBoxLayout();
    row->addStretch();
    m_swBtn = new QPushButton("Starten", p); m_swBtn->setObjectName("primaryBtn");
    auto *lapBtn = new QPushButton("Ronde", p); lapBtn->setObjectName("secBtn");
    auto *rstBtn = new QPushButton("Reset", p); rstBtn->setObjectName("secBtn");
    row->addWidget(m_swBtn);
    row->addWidget(lapBtn);
    row->addWidget(rstBtn);
    row->addStretch();
    vl->addLayout(row);

    m_laps = new QListWidget(p);
    vl->addWidget(m_laps, 1);

    m_swTimer = new QTimer(this);
    m_swTimer->setInterval(30);
    auto fmtMs = [](qint64 ms) {
        const qint64 mins = ms / 60000;
        const qint64 secs = (ms / 1000) % 60;
        const qint64 cs = (ms / 10) % 100;
        return QString("%1:%2.%3").arg(mins, 2, 10, QChar('0')).arg(secs, 2, 10, QChar('0')).arg(cs, 2, 10, QChar('0'));
    };
    connect(m_swTimer, &QTimer::timeout, this, [this, fmtMs] {
        m_swDisp->setText(fmtMs(m_swAccumMs + m_swElapsed.elapsed()));
    });
    connect(m_swBtn, &QPushButton::clicked, this, [this] {
        if (!m_swRunning) {
            m_swElapsed.start();
            m_swTimer->start();
            m_swRunning = true;
            m_swBtn->setText("Pauzeren");
        } else {
            m_swAccumMs += m_swElapsed.elapsed();
            m_swTimer->stop();
            m_swRunning = false;
            m_swBtn->setText("Hervatten");
        }
    });
    connect(lapBtn, &QPushButton::clicked, this, [this, fmtMs] {
        const qint64 cur = m_swRunning ? (m_swAccumMs + m_swElapsed.elapsed()) : m_swAccumMs;
        m_laps->insertItem(0, QString("Ronde %1   —   %2").arg(m_laps->count() + 1).arg(fmtMs(cur)));
    });
    connect(rstBtn, &QPushButton::clicked, this, [this] {
        m_swTimer->stop();
        m_swRunning = false;
        m_swAccumMs = 0;
        m_swDisp->setText("00:00.00");
        m_swBtn->setText("Starten");
        m_laps->clear();
    });
    return p;
}

QWidget *ClockApp::buildWorldClockPage()
{
    auto *p = new QWidget(this);
    auto *vl = new QVBoxLayout(p);
    vl->setContentsMargins(32, 28, 32, 28);
    vl->setSpacing(12);
    vl->addWidget(new QLabel("<b style='font-size:20px;'>Wereldklok</b>", p));

    struct City { const char *name; const char *tz; };
    const City cities[] = {
        {"Brussel / Amsterdam", "Europe/Brussels"},
        {"Londen",              "Europe/London"},
        {"New York",            "America/New_York"},
        {"Tokio",               "Asia/Tokyo"},
    };
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (const auto &c : cities) {
        auto *card = new QWidget(p);
        card->setObjectName("clockCard");
        auto *hl = new QHBoxLayout(card);
        hl->setContentsMargins(18, 14, 18, 14);
        hl->addWidget(new QLabel(QString("<b style='font-size:15px;'>%1</b>").arg(c.name), card));
        hl->addStretch();
        const QDateTime local = now.toTimeZone(QTimeZone(c.tz));
        auto *tl = new QLabel(QString("<b style='font-size:22px;'>%1</b><br><span style='color:#71717a;font-size:11px;'>%2</span>")
            .arg(local.toString("HH:mm:ss"), QLocale().toString(local, "ddd d MMM")), card);
        tl->setAlignment(Qt::AlignRight);
        hl->addWidget(tl);
        m_worldClocks << qMakePair(tl, QByteArray(c.tz));
        vl->addWidget(card);
    }
    vl->addStretch();
    return p;
}

// ============================================================================
// 4. StoreApp (Arento Store met zoekbalk, categorieën, APT + Flatpak)
// ============================================================================
StoreApp::StoreApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Arento Store");
    resize(860, 580);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(22, 18, 22, 18);
    vl->setSpacing(12);

    auto *hdrRow = new QHBoxLayout();
    hdrRow->addWidget(new QLabel("<b style='font-size:20px;'>Arento Store</b>", this));
    hdrRow->addStretch();
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText("Zoek apps (VLC, Discord, Steam, GIMP...)");
    m_search->setFixedWidth(280);
    connect(m_search, &QLineEdit::textChanged, this, &StoreApp::rebuildCards);
    hdrRow->addWidget(m_search);
    vl->addLayout(hdrRow);

    auto *catRow = new QHBoxLayout();
    for (const char *cat : {"Alles", "Internet", "Hulpmiddelen", "Media", "Creatief", "Kantoor", "Ontwikkeling", "Gaming"}) {
        auto *b = new QPushButton(cat, this);
        b->setObjectName("catBtn");
        b->setFocusPolicy(Qt::NoFocus);
        const QString c = cat;
        connect(b, &QPushButton::clicked, this, [this, c] { m_category = c; rebuildCards(); });
        catRow->addWidget(b);
    }
    catRow->addStretch();
    vl->addLayout(catRow);

    auto *sc = new QScrollArea(this);
    sc->setWidgetResizable(true);
    sc->setFrameShape(QFrame::NoFrame);
    m_cardsHost = new QWidget(sc);
    sc->setWidget(m_cardsHost);
    vl->addWidget(sc, 1);

    setDarkTheme(false);
    rebuildCards();
}

void StoreApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(
            "StoreApp, QScrollArea { background: #191919; color: #f3f3f3; }"
            "QLineEdit { background: #26262b; color: #ffffff; border: 1px solid #3f3f46; border-radius: 14px; padding: 6px 12px; font-size: 12px; }"
            "QPushButton#catBtn { background: #28282e; color: #f3f3f3; border: 1px solid #3c3c44; border-radius: 14px; padding: 5px 12px; font-size: 12px; }"
            "QPushButton#catBtn:hover { background: #383842; }"
            "QWidget#storeCard { background: #252529; border: 1px solid #35353c; border-radius: 10px; }"
            "QPushButton#instBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 14px; font-size: 12px; font-weight: bold; }");
    } else {
        setStyleSheet(
            "StoreApp, QScrollArea { background: #f3f3f6; color: #1a1a1a; }"
            "QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 14px; padding: 6px 12px; font-size: 12px; }"
            "QPushButton#catBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 14px; padding: 5px 12px; font-size: 12px; }"
            "QPushButton#catBtn:hover { background: #e5f1fb; border-color: #0067c0; }"
            "QWidget#storeCard { background: #ffffff; border: 1px solid #e2e2e8; border-radius: 10px; }"
            "QPushButton#instBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 14px; font-size: 12px; font-weight: bold; }");
    }
}

void StoreApp::rebuildCards()
{
    if (m_cardsHost->layout()) {
        while (QLayoutItem *it = m_cardsHost->layout()->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        delete m_cardsHost->layout();
    }

    auto *grid = new QGridLayout(m_cardsHost);
    grid->setContentsMargins(0, 4, 4, 8);
    grid->setSpacing(12);

    struct Entry { const char *name; const char *cat; const char *desc; const char *cmd; const char *bin; const char *flatpakId; };
    const Entry catalog[] = {
        {"Zen Browser",     "Internet",     "Moderne, snelle open-source browser op Firefox-basis (MPL 2.0)", "flatpak remote-add --if-not-exists --user flathub https://dl.flathub.org/repo/flathub.flatpakrepo && flatpak install -y --user flathub app.zen_browser.zen", "zen-browser", "app.zen_browser.zen"},
        {"LocalSend",       "Hulpmiddelen", "Open-source AirDrop: deel bestanden via Wi-Fi met pc/Android/iPhone (Apache 2.0)", "flatpak install -y --user flathub org.localsend.localsend_app", "localsend_app", "org.localsend.localsend_app"},
        {"KDE Connect",     "Hulpmiddelen", "Koppel je telefoon aan je pc: meldingen, klembord & bestanden (GPLv2+)", "sudo apt update && sudo apt install -y kdeconnect", "kdeconnect-app", ""},
        {"qBittorrent",     "Internet",     "Snelle, reclamevrije open-source torrent-client (GPLv2+)", "sudo apt update && sudo apt install -y qbittorrent", "qbittorrent", ""},
        {"FileZilla",       "Internet",     "Betrouwbare FTP / SFTP-client voor servers en websites (GPLv2+)", "sudo apt update && sudo apt install -y filezilla", "filezilla", ""},
        {"ONLYOFFICE",      "Kantoor",      "Modern Microsoft Office-alternatief voor .docx, .xlsx, .pptx (AGPLv3)", "flatpak install -y --user flathub org.onlyoffice.desktopeditors", "onlyoffice-desktopeditors", "org.onlyoffice.desktopeditors"},
        {"LibreOffice",     "Kantoor",      "Tekstverwerker, spreadsheets en presentaties (MPL 2.0)", "sudo apt update && sudo apt install -y libreoffice", "libreoffice", ""},
        {"Krita",           "Creatief",     "Professioneel digitaal tekenen en schilderen (GPLv3)", "sudo apt update && sudo apt install -y krita", "krita", ""},
        {"Inkscape",        "Creatief",     "Vectorillustraties, SVG en logo-ontwerp (GPLv2+)", "sudo apt update && sudo apt install -y inkscape", "inkscape", ""},
        {"Kdenlive",        "Creatief",     "Krachtige open-source video-editor met meerdere sporen (GPLv3)", "sudo apt update && sudo apt install -y kdenlive", "kdenlive", ""},
        {"Blender",         "Creatief",     "Professioneel 3D-modelleren, animatie en rendering (GPLv2+)", "sudo apt update && sudo apt install -y blender", "blender", ""},
        {"GIMP",            "Creatief",     "Krachtige fotobewerker (GPLv3)", "sudo apt update && sudo apt install -y gimp", "gimp", ""},
        {"OBS Studio",      "Media",        "Scherm opnemen en livestreamen — wereldstandaard (GPLv2+)", "sudo apt update && sudo apt install -y obs-studio", "obs", ""},
        {"VLC Mediaspeler", "Media",        "Video's en muziek afspelen in elk formaat (GPLv2+)", "sudo apt update && sudo apt install -y vlc", "vlc", ""},
        {"VSCodium",        "Ontwikkeling", "100% open-source VS Code zonder telemetrie (MIT)", "flatpak install -y --user flathub com.vscodium.codium", "codium", "com.vscodium.codium"},
        {"Zed",             "Ontwikkeling", "Razendsnelle moderne code-editor geschreven in Rust (GPLv3)", "flatpak install -y --user flathub dev.zed.Zed", "zed", "dev.zed.Zed"},
        {"DBeaver",         "Ontwikkeling", "Universele database-tool voor SQL, PostgreSQL, MySQL & SQLite (Apache 2.0)", "flatpak install -y --user flathub io.dbeaver.DBeaverCommunity", "dbeaver", "io.dbeaver.DBeaverCommunity"},
        {"Discord",         "Gaming",       "Spraak-, video- en tekstchat (via Flathub)", "flatpak install -y --user flathub com.discordapp.Discord", "discord", "com.discordapp.Discord"},
        {"Steam",           "Gaming",       "PC-games en Proton voor Windows-games (via Flathub)", "flatpak install -y --user flathub com.valvesoftware.Steam", "steam", "com.valvesoftware.Steam"},
    };

    const QString q = m_search->text().trimmed().toLower();
    int idx = 0;
    for (const auto &e : catalog) {
        if (m_category != "Alles" && m_category != e.cat) continue;
        if (!q.isEmpty() && !QString(e.name).toLower().contains(q) && !QString(e.desc).toLower().contains(q)) continue;

        auto *card = new QWidget(m_cardsHost);
        card->setObjectName("storeCard");
        auto *cl = new QVBoxLayout(card);
        cl->setContentsMargins(14, 12, 14, 12);
        cl->setSpacing(6);
        cl->addWidget(new QLabel(QString("<b>%1</b>  <span style='color:#71717a;font-size:11px;'>• %2</span>").arg(e.name, e.cat), card));
        auto *d = new QLabel(e.desc, card);
        d->setWordWrap(true);
        d->setStyleSheet("color: #71717a; font-size: 11px;");
        cl->addWidget(d, 1);

        const bool hasBin = !QStandardPaths::findExecutable(e.bin).isEmpty();
        bool hasFlatpak = false;
        if (!hasBin && e.flatpakId[0] != '\0') {
            QProcess fpCheck;
            fpCheck.start("flatpak", {"info", e.flatpakId});
            if (fpCheck.waitForFinished(800) && fpCheck.exitCode() == 0)
                hasFlatpak = true;
        }
        const bool installed = hasBin || hasFlatpak;
        auto *btn = new QPushButton(installed ? "Openen \u2713" : "Installeren", card);
        btn->setObjectName("instBtn");
        const QString cmd = e.cmd;
        const QString name = e.name;
        const QString binName = e.bin;
        const QString fpId = e.flatpakId;
        connect(btn, &QPushButton::clicked, this, [this, installed, hasFlatpak, cmd, name, binName, fpId] {
            if (installed) {
                if (hasFlatpak) QProcess::startDetached("flatpak", {"run", fpId});
                else QProcess::startDetached(binName, {});
            } else {
                emit installStarted(name);
                QProcess::startDetached("x-terminal-emulator", {"-e", cmd + "; read -p 'Klaar. Druk op Enter...'"});
            }
        });
        cl->addWidget(btn, 0, Qt::AlignRight);
        grid->addWidget(card, idx / 2, idx % 2);
        ++idx;
    }
    grid->setRowStretch((idx + 1) / 2, 1);
}

// ============================================================================
// 5. LockScreen (Windows 11 Vergrendel- & Aanmeldscherm, Win+L)
// ============================================================================
namespace {

// Stylesheet for lock-screen text in Selawik (Segoe UI metrics) at a pixel size.
QString lockTextStyle(int px, int weight, const QString &color = QStringLiteral("white"))
{
    QString css = QString("color: %1; background: transparent; font-size: %2px; font-weight: %3;")
                      .arg(color)
                      .arg(px)
                      .arg(weight);
    const QString family = FluentFont::uiFamily();
    if (!family.isEmpty())
        css += QString(" font-family: '%1';").arg(family);
    return css;
}

// "wifi", "ethernet" or an empty string when no non-loopback interface is up.
QString lockNetworkKind()
{
    const QDir net(QStringLiteral("/sys/class/net"));
    QString kind;
    for (const QString &ifc : net.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (ifc == QLatin1String("lo"))
            continue;
        QFile state(net.filePath(ifc + "/operstate"));
        if (!state.open(QIODevice::ReadOnly) || state.readAll().trimmed() != "up")
            continue;
        if (QFileInfo::exists(net.filePath(ifc + "/wireless")))
            return QStringLiteral("wifi");
        kind = QStringLiteral("ethernet");
    }
    return kind;
}

// Battery charge in percent, or -1 when the machine has no battery.
int lockBatteryPercent()
{
    const QDir ps(QStringLiteral("/sys/class/power_supply"));
    for (const QString &e : ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!e.startsWith(QLatin1String("BAT")))
            continue;
        QFile cf(ps.filePath(e + "/capacity"));
        if (cf.open(QIODevice::ReadOnly)) {
            bool ok = false;
            const int pct = QString::fromUtf8(cf.readAll()).trimmed().toInt(&ok);
            if (ok)
                return pct;
        }
    }
    return -1;
}

// A PIN (salted hash, or a legacy plain-text value awaiting migration) exists.
bool lockPinConfigured()
{
    return Security::hasPinConfigured()
           || !QSettings("Arento", "ArentoOS").value("security/pin").toString().isEmpty();
}

// Cheap, strong blur for the sign-in backdrop: shrink hard, then enlarge in
// two smooth steps so the bilinear filter leaves no visible blocks.
QPixmap lockBlurred(const QPixmap &src)
{
    if (src.isNull())
        return src;
    const QSize full = src.size();
    const QSize tiny(qMax(1, full.width() / 40), qMax(1, full.height() / 40));
    const QSize mid(qMax(1, full.width() / 8), qMax(1, full.height() / 8));
    QImage img = src.toImage().scaled(tiny, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    img = img.scaled(mid, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    img = img.scaled(full, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return QPixmap::fromImage(img);
}

const char *const kLockMenuStyle =
    "QMenu { background: #2c2c2c; color: white; border: 1px solid rgba(255,255,255,30); border-radius: 8px; padding: 4px; }"
    "QMenu::item { padding: 7px 32px 7px 14px; border-radius: 4px; font-size: 14px; }"
    "QMenu::item:selected { background: rgba(255,255,255,24); }"
    "QMenu::item:disabled { color: rgba(255,255,255,120); }";

const char *const kLockIconButtonStyle =
    "QToolButton { background: transparent; border: 1px solid transparent; border-radius: 4px; }"
    "QToolButton:hover { background: rgba(255,255,255,26); }"
    "QToolButton:pressed { background: rgba(255,255,255,16); }"
    "QToolButton:checked { background: rgba(255,255,255,18); border: 1px solid rgba(255,255,255,140); }"
    "QToolButton::menu-indicator { image: none; width: 0px; }";

} // namespace

LockScreen::LockScreen(QWidget *parent)
    : QWidget(parent)
{
    // A top-level window (even when it has a parent) so it can cover external
    // X11 apps too, not just the shell's own child widgets. The bypass hint
    // makes it override-redirect on X11, so Openbox cannot restack it.
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                   | Qt::X11BypassWindowManagerHint);
    setFocusPolicy(Qt::StrongFocus);

    // ---- Stage 1 (underneath): sign-in on the blurred wallpaper ----------
    // Both stages are positioned by resizeEvent(); the lock stage lies on top
    // and slides up to reveal the sign-in stage, as in Windows 11.
    m_loginLayer = new QWidget(this);
    m_loginLayer->setObjectName("lockSignInStage");
    auto *ll = new QVBoxLayout(m_loginLayer);
    ll->setContentsMargins(24, 24, 24, 20);
    ll->setSpacing(0);
    ll->addStretch(5);

    // Same account name and picture as Start and Settings
    auto *avatar = new QLabel(m_loginLayer);
    m_accountPicture = avatar;
    avatar->setFixedSize(192, 192);
    avatar->setAlignment(Qt::AlignCenter);
    // Picture or Windows' grey default silhouette (never the distribution logo)
    avatar->setPixmap(UserAccount::avatar(192, true));
    avatar->setStyleSheet("background: transparent;");

    auto *userLbl = new QLabel(UserAccount::displayName(), m_loginLayer);
    userLbl->setObjectName("lockUserName");
    userLbl->setAlignment(Qt::AlignCenter);
    userLbl->setStyleSheet(lockTextStyle(28, 600));

    // Password box: 300 px, 4 px corners, dark translucent fill; the reveal
    // (eye) and submit (arrow) buttons sit inside the field on the right.
    m_passEdit = new QLineEdit(m_loginLayer);
    m_passEdit->setObjectName("lockPassword");
    m_passEdit->setEchoMode(QLineEdit::Password);
    m_passEdit->setFixedSize(300, 36);
    m_passEdit->setTextMargins(0, 0, 66, 0);
    m_passEdit->setStyleSheet(
        "QLineEdit#lockPassword { background: rgba(0,0,0,110); color: white; "
        "border: 1px solid rgba(255,255,255,46); border-bottom: 1px solid rgba(255,255,255,150); "
        "border-radius: 4px; padding-left: 10px; font-size: 15px; selection-background-color: #0067c0; }"
        "QLineEdit#lockPassword:focus { border-bottom: 2px solid #60cdff; }"
        "QLineEdit#lockPassword:disabled { color: rgba(255,255,255,120); }");
    {
        QPalette pal = m_passEdit->palette();
        pal.setColor(QPalette::PlaceholderText, QColor(255, 255, 255, 175));
        m_passEdit->setPalette(pal);
    }
    const QString innerBtnStyle =
        "QToolButton { background: transparent; border: none; border-radius: 3px; }"
        "QToolButton:hover { background: rgba(255,255,255,30); }"
        "QToolButton:pressed { background: rgba(255,255,255,18); }";
    m_revealBtn = new QToolButton(m_passEdit);
    m_revealBtn->setObjectName("lockRevealButton");
    m_revealBtn->setToolTip("Wachtwoord weergeven");
    m_revealBtn->setIcon(WinIcons::fluentGlyph("eye", 16, Qt::white));
    m_revealBtn->setIconSize(QSize(16, 16));
    m_revealBtn->setGeometry(300 - 66, 3, 30, 30);
    m_revealBtn->setFocusPolicy(Qt::NoFocus);
    m_revealBtn->setCursor(Qt::ArrowCursor);
    m_revealBtn->setStyleSheet(innerBtnStyle);
    m_revealBtn->hide();
    m_submitBtn = new QToolButton(m_passEdit);
    m_submitBtn->setObjectName("lockSubmitButton");
    m_submitBtn->setToolTip("Verzenden");
    m_submitBtn->setIcon(WinIcons::fluentGlyph("forward", 16, Qt::white));
    m_submitBtn->setIconSize(QSize(16, 16));
    m_submitBtn->setGeometry(300 - 34, 3, 30, 30);
    m_submitBtn->setFocusPolicy(Qt::NoFocus);
    m_submitBtn->setCursor(Qt::ArrowCursor);
    m_submitBtn->setStyleSheet(innerBtnStyle);

    // Windows: "Het wachtwoord is onjuist. Probeer het opnieuw." + OK, in place of the box
    m_errorPanel = new QWidget(m_loginLayer);
    m_errorPanel->setObjectName("lockErrorPanel");
    auto *epl = new QVBoxLayout(m_errorPanel);
    epl->setContentsMargins(0, 0, 0, 0);
    epl->setSpacing(18);
    m_errLbl = new QLabel(m_errorPanel);
    m_errLbl->setObjectName("lockErrorText");
    m_errLbl->setAlignment(Qt::AlignCenter);
    m_errLbl->setWordWrap(true);
    m_errLbl->setFixedWidth(320);
    m_errLbl->setStyleSheet(lockTextStyle(15, 400));
    m_errOk = new QPushButton("OK", m_errorPanel);
    m_errOk->setObjectName("lockErrorOk");
    m_errOk->setFixedSize(120, 32);
    m_errOk->setStyleSheet(
        "QPushButton#lockErrorOk { background: rgba(255,255,255,40); color: white; border: 1px solid rgba(255,255,255,60); "
        "border-radius: 4px; font-size: 14px; }"
        "QPushButton#lockErrorOk:hover { background: rgba(255,255,255,58); }"
        "QPushButton#lockErrorOk:focus { border: 2px solid white; }"
        "QPushButton#lockErrorOk:disabled { color: rgba(255,255,255,110); background: rgba(255,255,255,20); }");
    epl->addWidget(m_errLbl, 0, Qt::AlignHCenter);
    epl->addWidget(m_errOk, 0, Qt::AlignHCenter);
    m_errorPanel->hide();

    m_busyLbl = new QLabel(m_loginLayer);
    m_busyLbl->setObjectName("lockBusyText");
    m_busyLbl->setAlignment(Qt::AlignCenter);
    m_busyLbl->setStyleSheet(lockTextStyle(15, 400));

    // "Aanmeldingsopties": expands to one icon per sign-in method
    m_optionsLink = new QPushButton("Aanmeldingsopties", m_loginLayer);
    m_optionsLink->setObjectName("lockSignInOptions");
    m_optionsLink->setFocusPolicy(Qt::TabFocus);
    m_optionsLink->setCursor(Qt::PointingHandCursor);
    m_optionsLink->setStyleSheet(
        QString("QPushButton#lockSignInOptions { border: none; padding: 4px 6px; %1 }"
                "QPushButton#lockSignInOptions:hover { text-decoration: underline; }")
            .arg(lockTextStyle(14, 400)));

    m_optionsRow = new QWidget(m_loginLayer);
    m_optionsRow->setObjectName("lockSignInOptionsRow");
    auto *orl = new QHBoxLayout(m_optionsRow);
    orl->setContentsMargins(0, 0, 0, 0);
    orl->setSpacing(8);
    auto makeOption = [this](const QString &name, const QString &glyph, const QString &tip) {
        auto *b = new QToolButton(m_optionsRow);
        b->setObjectName(name);
        b->setCheckable(true);
        b->setAutoExclusive(true);
        b->setToolTip(tip);
        b->setIcon(WinIcons::fluentGlyph(glyph, 20, Qt::white));
        b->setIconSize(QSize(20, 20));
        b->setFixedSize(40, 40);
        b->setFocusPolicy(Qt::TabFocus);
        b->setStyleSheet(kLockIconButtonStyle);
        return b;
    };
    m_optPin = makeOption("lockOptionPin", "apps", "Pincode");
    m_optPassword = makeOption("lockOptionPassword", "key", "Wachtwoord");
    orl->addWidget(m_optPin);
    orl->addWidget(m_optPassword);
    m_optionsRow->hide();

    ll->addWidget(avatar, 0, Qt::AlignHCenter);
    ll->addSpacing(16);
    ll->addWidget(userLbl);
    ll->addSpacing(22);
    ll->addWidget(m_passEdit, 0, Qt::AlignHCenter);
    ll->addWidget(m_errorPanel, 0, Qt::AlignHCenter);
    ll->addSpacing(8);
    ll->addWidget(m_busyLbl);
    ll->addSpacing(8);
    ll->addWidget(m_optionsLink, 0, Qt::AlignHCenter);
    ll->addSpacing(6);
    ll->addWidget(m_optionsRow, 0, Qt::AlignHCenter);
    ll->addStretch(6);

    // Bottom-right, exactly like Windows: network, accessibility, power
    auto *cornerRow = new QHBoxLayout();
    cornerRow->setSpacing(4);
    cornerRow->addStretch();
    auto makeCornerButton = [this](const QString &name, const QString &glyph, const QString &tip) {
        auto *b = new QToolButton(m_loginLayer);
        b->setObjectName(name);
        b->setToolTip(tip);
        b->setIcon(WinIcons::fluentGlyph(glyph, 20, Qt::white));
        b->setIconSize(QSize(20, 20));
        b->setFixedSize(40, 40);
        b->setFocusPolicy(Qt::TabFocus);
        b->setPopupMode(QToolButton::InstantPopup);
        b->setStyleSheet(kLockIconButtonStyle);
        return b;
    };
    m_netBtn = makeCornerButton("lockNetworkButton", "wifi", "Netwerk");
    auto *netMenu = new QMenu(m_netBtn);
    netMenu->setStyleSheet(kLockMenuStyle);
    connect(netMenu, &QMenu::aboutToShow, this, [netMenu] {
        netMenu->clear();
        const QString kind = lockNetworkKind();
        QAction *st = netMenu->addAction(kind.isEmpty() ? "Niet verbonden"
                                         : kind == QLatin1String("wifi") ? "Verbonden via wifi"
                                                                         : "Verbonden via ethernet");
        st->setEnabled(false);
    });
    m_netBtn->setMenu(netMenu);

    auto *a11yBtn = makeCornerButton("lockAccessibilityButton", "accessibility", "Toegankelijkheid");
    auto *a11yMenu = new QMenu(a11yBtn);
    a11yMenu->setStyleSheet(kLockMenuStyle);
    QAction *magAct = a11yMenu->addAction("Vergrootglas");
    connect(magAct, &QAction::triggered, this, [this] {
        if (!m_magnifier)
            m_magnifier = new MagnifierOverlay(this);
        m_magnifier->toggleOpen();
        keepOnTop();
    });
    QAction *oskAct = a11yMenu->addAction("Schermtoetsenbord");
    connect(oskAct, &QAction::triggered, this, [this] {
        if (!m_osk) {
            m_osk = new OnScreenKeyboard(this);
            // Type straight into the sign-in box: xdotool cannot reach it in the Wayland
            // session. tryUnlock() and the key path both respect isEnabled() while checking.
            m_osk->setDirectTarget(m_passEdit);
        }
        m_osk->toggleOpen(size());
        keepOnTop();
        if (m_passEdit->isVisible() && m_passEdit->isEnabled())
            m_passEdit->setFocus();
    });
    QAction *narratorAct = a11yMenu->addAction("Verteller");
    narratorAct->setCheckable(true);
    narratorAct->setChecked(QSettings("Arento", "ArentoOS").value("accessibility/screenReader", false).toBool());
    connect(narratorAct, &QAction::toggled, this, [](bool on) { Accessibility::setScreenReader(on); });
    a11yBtn->setMenu(a11yMenu);

    // Same power actions as the old text buttons, plus sleep (Windows order)
    auto *powerBtn = makeCornerButton("lockPowerButton", "power", "Energie");
    auto *powerMenu = new QMenu(powerBtn);
    powerMenu->setStyleSheet(kLockMenuStyle);
    connect(powerMenu->addAction("Slaapstand"), &QAction::triggered, this,
            [] { QProcess::startDetached("systemctl", {"suspend"}); });
    connect(powerMenu->addAction("Afsluiten"), &QAction::triggered, this,
            [] { QProcess::startDetached("systemctl", {"poweroff"}); });
    connect(powerMenu->addAction("Opnieuw opstarten"), &QAction::triggered, this,
            [] { QProcess::startDetached("systemctl", {"reboot"}); });
    powerBtn->setMenu(powerMenu);

    cornerRow->addWidget(m_netBtn);
    cornerRow->addWidget(a11yBtn);
    cornerRow->addWidget(powerBtn);
    ll->addLayout(cornerRow);

    // ---- Stage 0 (on top): lock screen, clock + date on the wallpaper ----
    m_clockLayer = new QWidget(this);
    m_clockLayer->setObjectName("lockClockStage");
    m_clockLayer->installEventFilter(this); // paints the (sharp) wallpaper
    auto *cl = new QVBoxLayout(m_clockLayer);
    cl->setContentsMargins(24, 24, 28, 22);
    cl->setSpacing(0);
    cl->addStretch(2);

    m_bigTime = new QLabel(m_clockLayer);
    m_bigTime->setObjectName("lockClock");
    m_bigTime->setAlignment(Qt::AlignCenter);
    m_bigTime->setStyleSheet(lockTextStyle(104, 600));

    m_bigDate = new QLabel(m_clockLayer);
    m_bigDate->setObjectName("lockDate");
    m_bigDate->setAlignment(Qt::AlignCenter);
    m_bigDate->setStyleSheet(lockTextStyle(22, 400));

    cl->addWidget(m_bigTime);
    cl->addWidget(m_bigDate);
    cl->addStretch(5);

    // Small status icons bottom-right (network; battery only when present)
    auto *statusRow = new QHBoxLayout();
    statusRow->setSpacing(18);
    statusRow->addStretch();
    m_lockNetIcon = new QLabel(m_clockLayer);
    m_lockNetIcon->setObjectName("lockStatusNetwork");
    m_lockNetIcon->setStyleSheet("background: transparent;");
    m_lockBatIcon = new QLabel(m_clockLayer);
    m_lockBatIcon->setObjectName("lockStatusBattery");
    m_lockBatIcon->setStyleSheet("background: transparent;");
    statusRow->addWidget(m_lockNetIcon);
    statusRow->addWidget(m_lockBatIcon);
    cl->addLayout(statusRow);

    m_slideAnim = new QPropertyAnimation(m_clockLayer, "pos", this);
    m_slideAnim->setDuration(250);
    m_slideAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_slideAnim, &QPropertyAnimation::finished, this, [this] {
        if (m_inLogin)
            m_clockLayer->hide();
    });

    connect(m_passEdit, &QLineEdit::returnPressed, this, &LockScreen::tryUnlock);
    connect(m_submitBtn, &QToolButton::clicked, this, &LockScreen::tryUnlock);
    connect(m_passEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
        m_revealBtn->setVisible(!t.isEmpty());
    });
    // Windows' eye button reveals the password only while it is held down
    connect(m_revealBtn, &QToolButton::pressed, this, [this] { m_passEdit->setEchoMode(QLineEdit::Normal); });
    connect(m_revealBtn, &QToolButton::released, this, [this] { m_passEdit->setEchoMode(QLineEdit::Password); });
    connect(m_errOk, &QPushButton::clicked, this, &LockScreen::clearError);
    connect(m_optionsLink, &QPushButton::clicked, this, [this] {
        m_optPin->setVisible(lockPinConfigured());
        m_optionsRow->setVisible(m_optionsRow->isHidden());
    });
    connect(m_optPin, &QToolButton::clicked, this, [this] { setPinMode(true); });
    connect(m_optPassword, &QToolButton::clicked, this, [this] { setPinMode(false); });

    auto *t = new QTimer(this);
    auto updClock = [this] {
        const QDateTime now = QDateTime::currentDateTime();
        m_bigTime->setText(now.toString("HH:mm"));
        m_bigDate->setText(QLocale().toString(now, "dddd d MMMM"));
    };
    connect(t, &QTimer::timeout, this, updClock);
    connect(t, &QTimer::timeout, this, [this] {
        // Status icons change rarely: refresh every 30 s
        if (QTime::currentTime().second() % 30 == 0)
            refreshStatusIcons();
    });
    t->start(1000);
    updClock();
    setPinMode(lockPinConfigured());
    refreshStatusIcons();
}

QString LockScreen::incorrectMessage(bool pin)
{
    return pin ? QStringLiteral("De pincode is onjuist. Probeer het opnieuw.")
               : QStringLiteral("Het wachtwoord is onjuist. Probeer het opnieuw.");
}

QString LockScreen::lockStatePath()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath();
    return dir + "/arento-locked";
}

bool LockScreen::lockStatePending()
{
    return QFileInfo::exists(lockStatePath());
}

void LockScreen::engage(const QRect &geometry)
{
    // Current account picture each time the screen locks (it may have changed in Settings)
    if (m_accountPicture)
        m_accountPicture->setPixmap(UserAccount::avatar(192, true));
    // Persist the locked state first: if the shell crashes or is killed while
    // locked, the session watchdog restarts it and Desktop re-locks at startup.
    QFile marker(lockStatePath());
    if (marker.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        marker.write(QByteArray::number(QDateTime::currentSecsSinceEpoch()));
        marker.close();
    }

    m_engaged = true;
    setGeometry(geometry);
    resetToClock();
    show();
    keepOnTop();

    if (!m_guardTimer) {
        m_guardTimer = new QTimer(this);
        m_guardTimer->setInterval(500);
        connect(m_guardTimer, &QTimer::timeout, this, &LockScreen::keepOnTop);
    }
    m_guardTimer->start();
}

bool LockScreen::accessibilityToolOpen() const
{
    return (m_magnifier && m_magnifier->isVisible()) || (m_osk && m_osk->isVisible());
}

void LockScreen::keepOnTop()
{
    if (!m_engaged)
        return;
    // A menu of the sign-in screen (power, accessibility, network) holds its
    // own grab; re-grabbing or raising now would close it under the pointer.
    if (QApplication::activePopupWidget())
        return;
    if (!isVisible())
        show();
    raise();
    activateWindow();
    // Retry the grabs every tick: they fail while another client (a menu, a
    // drag) still holds a grab, and Openbox/global hotkeys must not see keys.
    // The pointer is released while the magnifier or the on-screen keyboard
    // is open, so they can be used; the keyboard stays grabbed.
    const bool toolOpen = accessibilityToolOpen();
    if (QWindow *w = windowHandle()) {
        w->setKeyboardGrabEnabled(true);
        w->setMouseGrabEnabled(!toolOpen);
    }
    if (m_magnifier && m_magnifier->isVisible())
        m_magnifier->raise();
    if (m_osk && m_osk->isVisible())
        m_osk->raise();
    if (m_inLogin) {
        QWidget *fw = QApplication::focusWidget();
        if (!fw || !isAncestorOf(fw)) {
            if (!m_errorPanel->isHidden())
                m_errOk->setFocus();
            else
                m_passEdit->setFocus();
        }
    }
}

void LockScreen::setWallpaper(const QPixmap &wp, const QString &bgHex)
{
    m_wallpaper = wp;
    m_bgHex = bgHex;
    m_sharpBackdrop = QPixmap();
    m_blurBackdrop = QPixmap();
    m_backdropSize = QSize();
    update();
    m_clockLayer->update();
}

void LockScreen::ensureBackdrops()
{
    const QSize sz(qMax(1, width()), qMax(1, height()));
    if (m_backdropSize == sz && !m_sharpBackdrop.isNull())
        return;
    m_backdropSize = sz;
    QPixmap sharp(sz);
    {
        QPainter p(&sharp);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if (!m_wallpaper.isNull()) {
            const QPixmap scaled = m_wallpaper.scaled(sz, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            p.drawPixmap((sz.width() - scaled.width()) / 2, (sz.height() - scaled.height()) / 2, scaled);
        } else {
            const QColor base(m_bgHex);
            QRadialGradient bg(sz.width() * 0.5, sz.height() * 0.45, qMax(sz.width(), sz.height()) * 0.85);
            bg.setColorAt(0.0, base.lighter(130));
            bg.setColorAt(1.0, base.darker(260));
            p.fillRect(QRect(QPoint(0, 0), sz), bg);
        }
    }
    m_sharpBackdrop = sharp;
    m_blurBackdrop = lockBlurred(sharp);
}

void LockScreen::resetToClock()
{
    m_inLogin = false;
    m_slideAnim->stop();
    clearError();
    m_passEdit->clear();
    m_passEdit->setEchoMode(QLineEdit::Password);
    m_busyLbl->clear();
    m_optionsRow->hide();
    // Keep the covered sign-in stage out of the focus chain (Tab would otherwise
    // focus the password box under the clock); showSignIn() shows it again.
    m_loginLayer->hide();
    m_clockLayer->setGeometry(0, 0, width(), height());
    m_clockLayer->show();
    m_clockLayer->raise();
    refreshStatusIcons();
    update();
    setFocus();
}

void LockScreen::refreshStatusIcons()
{
    const QString kind = lockNetworkKind();
    const QString netGlyph = kind.isEmpty() ? QStringLiteral("globe") : kind;
    const QString netTip = kind.isEmpty() ? QStringLiteral("Niet verbonden")
                                          : QStringLiteral("Verbonden met internet");
    m_lockNetIcon->setPixmap(WinIcons::fluentGlyph(netGlyph, 20, Qt::white).pixmap(20, 20));
    m_lockNetIcon->setToolTip(netTip);
    m_netBtn->setIcon(WinIcons::fluentGlyph(netGlyph, 20, Qt::white));
    m_netBtn->setToolTip(netTip);

    const int pct = lockBatteryPercent();
    m_lockBatIcon->setVisible(pct >= 0);
    if (pct >= 0) {
        m_lockBatIcon->setPixmap(WinIcons::fluentGlyph("battery", 20, Qt::white).pixmap(20, 20));
        m_lockBatIcon->setToolTip(QString("%1% resterend").arg(pct));
    }
}

// ============================================================================
// 8b. Modern Fluent Acrylic Win+R Run Dialog (25H2)
// ============================================================================
FluentRunDialog::FluentRunDialog(bool dark, QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint)
    , m_dark(dark)
{
    setWindowTitle("Uitvoeren (Win + R)");
    // Roomy enough for 13px text at 100% scale: the old 460x196 box squeezed the
    // combo box and the OK/Annuleren buttons so their text was clipped in half.
    setFixedSize(500, 252);
    setAttribute(Qt::WA_TranslucentBackground, true);
    Acrylic::enableCompositorBlur(this, 12);

    const QString fg = dark ? "#f3f3f3" : "#1a1a1a";
    const QString sub = dark ? "#a1a1aa" : "#52525b";
    const QString inputBg = dark ? "#24242a" : "#ffffff";
    const QString border = dark ? "#3f3f48" : "#d4d4dc";

    setStyleSheet(QString(
        "QLabel { color: %1; background: transparent; }"
        "QComboBox { background: %2; color: %1; border: 1px solid %3; border-bottom: 2px solid #0067c0; border-radius: 6px; padding: 0px 10px; min-height: 34px; font-size: 13px; }"
        "QComboBox QLineEdit { background: transparent; color: %1; border: none; padding: 0px; margin: 0px; min-height: 0px; font-size: 13px; }"
        "QComboBox::drop-down { border: none; width: 26px; }"
        "QCheckBox { color: %1; background: transparent; font-size: 12px; min-height: 20px; }"
        "QPushButton#runPrimary { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 0px 18px; min-height: 32px; min-width: 96px; font-size: 13px; font-weight: bold; }"
        "QPushButton#runPrimary:hover { background: #1975c5; }"
        "QPushButton#runSec { background: %2; color: %1; border: 1px solid %3; border-radius: 6px; padding: 0px 14px; min-height: 32px; min-width: 96px; font-size: 13px; }")
        .arg(fg, inputBg, border));

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(22, 18, 22, 18);
    vl->setSpacing(10);

    auto *hdr = new QLabel("<b>Uitvoeren</b>", this);
    hdr->setStyleSheet("font-size: 15px;");
    auto *desc = new QLabel("Typ de naam van een programma, map, document of opdracht:", this);
    desc->setStyleSheet(QString("font-size: 12px; color: %1;").arg(sub));
    desc->setWordWrap(true);
    vl->addWidget(hdr);
    vl->addWidget(desc);

    m_cmdBox = new QComboBox(this);
    m_cmdBox->setEditable(true);
    m_cmdBox->addItems(history());
    m_cmdBox->clearEditText();
    auto *fsModel = new QFileSystemModel(m_cmdBox);
    fsModel->setRootPath(QDir::homePath());
    auto *comp = new QCompleter(fsModel, m_cmdBox);
    comp->setCaseSensitivity(Qt::CaseInsensitive);
    m_cmdBox->setCompleter(comp);
    m_cmdBox->setFixedHeight(38);
    m_cmdBox->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    vl->addWidget(m_cmdBox);

    m_adminCheck = new QCheckBox("Als beheerder uitvoeren (pkexec)", this);
    vl->addWidget(m_adminCheck);

    vl->addStretch(1);
    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    row->addStretch();
    auto *okBtn = new QPushButton("OK", this);
    okBtn->setObjectName("runPrimary");
    okBtn->setDefault(true);
    auto *cancelBtn = new QPushButton("Annuleren", this);
    cancelBtn->setObjectName("runSec");
    for (auto *b : {okBtn, cancelBtn}) {
        b->setFixedHeight(34);
        b->setMinimumWidth(qMax(100, b->fontMetrics().horizontalAdvance(b->text()) + 40));
    }
    connect(okBtn, &QPushButton::clicked, this, [this] {
        recordHistory(command());
        accept();
    });
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    row->addWidget(okBtn);
    row->addWidget(cancelBtn);
    vl->addLayout(row);
}

QString FluentRunDialog::command() const
{
    return m_cmdBox ? m_cmdBox->currentText().trimmed() : QString();
}

bool FluentRunDialog::runAsAdmin() const
{
    return m_adminCheck && m_adminCheck->isChecked();
}

void FluentRunDialog::setCommandText(const QString &cmd)
{
    if (m_cmdBox) m_cmdBox->setEditText(cmd);
}

void FluentRunDialog::recordHistory(const QString &cmd)
{
    const QString c = cmd.trimmed();
    if (c.isEmpty()) return;
    QSettings s("Arento", "ArentoOS");
    QStringList h = s.value("run/history").toStringList();
    h.removeAll(c);
    h.prepend(c);
    while (h.size() > 20) h.removeLast();
    s.setValue("run/history", h);
}

QStringList FluentRunDialog::history()
{
    return QSettings("Arento", "ArentoOS").value("run/history").toStringList();
}

void FluentRunDialog::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Acrylic::paintMaterial(p, this, rect(), {Acrylic::Material::Acrylic, 12, m_dark, true, 1.0});
}

void LockScreen::showSignIn()
{
    if (m_inLogin)
        return;
    m_inLogin = true;
    clearError();
    m_passEdit->clear();
    m_optionsRow->hide();
    setPinMode(lockPinConfigured());
    m_loginLayer->show();
    // Windows 11: the lock stage slides up and uncovers the sign-in stage
    m_slideAnim->stop();
    m_clockLayer->show();
    m_clockLayer->raise();
    m_slideAnim->setStartValue(m_clockLayer->pos());
    m_slideAnim->setEndValue(QPoint(0, -qMax(1, height())));
    m_slideAnim->start();
    update();
    if (m_passEdit->isEnabled())
        m_passEdit->setFocus();
}

void LockScreen::setPinMode(bool pin)
{
    m_pinMode = pin;
    m_passEdit->setPlaceholderText(pin ? "Pincode" : "Wachtwoord");
    m_optPin->setVisible(lockPinConfigured());
    m_optPin->setChecked(pin);
    m_optPassword->setChecked(!pin);
    m_passEdit->clear();
    if (m_inLogin && m_passEdit->isVisible() && m_passEdit->isEnabled())
        m_passEdit->setFocus();
}

void LockScreen::clearError()
{
    m_errorPanel->hide();
    m_errLbl->clear();
    m_passEdit->show();
    m_optionsLink->show();
    if (m_inLogin && m_passEdit->isEnabled())
        m_passEdit->setFocus();
}

static QString findUnixChkpwd()
{
    for (const char *p : {"/usr/sbin/unix_chkpwd", "/sbin/unix_chkpwd", "/usr/bin/unix_chkpwd"}) {
        if (QFileInfo(QString::fromLatin1(p)).isExecutable())
            return QString::fromLatin1(p);
    }
    return QString();
}

void LockScreen::tryUnlock()
{
    if (m_checking || !m_passEdit->isEnabled())
        return;

    // PIN is stored as a salted hash (security/pinHash); a legacy plain-text PIN is verified once and migrated
    const QString entered = m_passEdit->text();
    QSettings pinCfg("Arento", "ArentoOS");
    const QString legacyPin = pinCfg.value("security/pin").toString();
    if (Security::hasPinConfigured() || !legacyPin.isEmpty()) {
        bool pinOk = false;
        if (Security::hasPinConfigured()) {
            pinOk = Security::verifyPin(entered);
        } else {
            pinOk = (entered == legacyPin);
            if (pinOk) Security::setPin(legacyPin);
        }
        if (pinOk && !legacyPin.isEmpty()) pinCfg.remove("security/pin");
        if (pinOk) {
            finishUnlock();
            return;
        }
        // Like Windows ("Aanmeldingsopties"): the account password always works too,
        // so a forgotten PIN never locks the user out of their own session.
    }
    const bool pinMessage = m_pinMode && lockPinConfigured();

    // No PIN: check the account password. unix_chkpwd is the setuid helper
    // from Linux-PAM that verifies the calling user's own password, so the
    // shell never needs to read /etc/shadow. An empty entry is rejected with
    // the same wording as a wrong one, as Windows does.
    if (entered.isEmpty()) {
        rejectAttempt(incorrectMessage(pinMessage));
        return;
    }
    const QString helper = findUnixChkpwd();
    if (helper.isEmpty()) {
        rejectAttempt("Wachtwoordcontrole niet beschikbaar (unix_chkpwd ontbreekt).");
        return;
    }
    const struct passwd *pw = getpwuid(getuid());
    if (!pw) {
        rejectAttempt("Gebruiker niet gevonden.");
        return;
    }

    m_checking = true;
    m_passEdit->setEnabled(false);
    m_busyLbl->setText("Welkom");

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc, pinMessage](int code, QProcess::ExitStatus st) {
        proc->deleteLater();
        m_checking = false;
        m_busyLbl->clear();
        m_passEdit->setEnabled(true);
        if (st == QProcess::NormalExit && code == 0)
            finishUnlock();
        else
            rejectAttempt(incorrectMessage(pinMessage));
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart)
            return;
        proc->deleteLater();
        m_checking = false;
        m_busyLbl->clear();
        m_passEdit->setEnabled(true);
        rejectAttempt("Wachtwoordcontrole kon niet starten.");
    });
    proc->start(helper, {QString::fromLocal8Bit(pw->pw_name), "nonull"});
    QByteArray secret = entered.toUtf8();
    secret.append('\0');
    proc->write(secret);
    secret.fill('\0');
    proc->closeWriteChannel();
}

void LockScreen::rejectAttempt(const QString &message)
{
    m_busyLbl->clear();
    m_passEdit->clear();
    m_passEdit->setEchoMode(QLineEdit::Password);
    ++m_failedAttempts;
    // Windows replaces the box by the message and an OK button
    m_passEdit->hide();
    m_optionsLink->hide();
    m_optionsRow->hide();
    m_errLbl->setText(message);
    m_errorPanel->show();
    // Slow down guessing: after 3 failures wait 2 s, 4 s, ... up to 30 s.
    if (m_failedAttempts >= 3) {
        const int waitMs = qMin(30000, 2000 * (m_failedAttempts - 2));
        m_passEdit->setEnabled(false);
        m_errOk->setEnabled(false);
        m_errLbl->setText(message + QString(" Wacht %1 seconden.").arg(waitMs / 1000));
        QTimer::singleShot(waitMs, this, [this] {
            m_passEdit->setEnabled(true);
            m_errOk->setEnabled(true);
            if (!m_errorPanel->isHidden())
                m_errOk->setFocus();
            else
                m_passEdit->setFocus();
        });
    } else {
        m_errOk->setEnabled(true);
        m_errOk->setFocus();
    }
}

void LockScreen::unlockFromSession()
{
    if (m_engaged)
        finishUnlock();
}

void LockScreen::finishUnlock()
{
    m_failedAttempts = 0;
    m_engaged = false;
    if (m_guardTimer)
        m_guardTimer->stop();
    if (QWindow *w = windowHandle()) {
        w->setKeyboardGrabEnabled(false);
        w->setMouseGrabEnabled(false);
    }
    QFile::remove(lockStatePath());
    m_passEdit->clear();
    m_passEdit->setEchoMode(QLineEdit::Password);
    if (m_magnifier && m_magnifier->isVisible())
        m_magnifier->toggleOpen();
    if (m_osk && m_osk->isVisible())
        m_osk->hide();
    hide();
    emit unlocked();
}

void LockScreen::paintEvent(QPaintEvent *)
{
    // Sign-in stage: blurred, darkened wallpaper (acrylic-like)
    ensureBackdrops();
    QPainter p(this);
    p.drawPixmap(0, 0, m_blurBackdrop);
    p.fillRect(rect(), QColor(0, 0, 0, 100));
}

bool LockScreen::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_clockLayer && event->type() == QEvent::Paint) {
        // Lock stage: the sharp wallpaper, slightly dimmed; it moves with the
        // layer while it slides up.
        ensureBackdrops();
        QPainter p(m_clockLayer);
        p.drawPixmap(0, 0, m_sharpBackdrop);
        p.fillRect(m_clockLayer->rect(), QColor(0, 0, 0, 46));
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void LockScreen::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    m_loginLayer->setGeometry(rect());
    m_slideAnim->stop();
    m_clockLayer->setGeometry(0, m_inLogin ? -height() : 0, width(), height());
    if (m_inLogin)
        m_clockLayer->hide();
}

void LockScreen::mousePressEvent(QMouseEvent *e)
{
    if (!m_inLogin) {
        showSignIn();
        e->accept();
        return;
    }
    QWidget::mousePressEvent(e);
}

void LockScreen::wheelEvent(QWheelEvent *e)
{
    if (!m_inLogin && e->angleDelta().y() != 0) {
        showSignIn();
        e->accept();
        return;
    }
    QWidget::wheelEvent(e);
}

void LockScreen::keyPressEvent(QKeyEvent *e)
{
    if (!m_inLogin) {
        // Like Windows, a typed character already goes into the box
        const QString typed = e->text();
        showSignIn();
        if (typed.size() == 1 && typed.at(0).isPrint() && !typed.at(0).isSpace() && m_passEdit->isEnabled())
            m_passEdit->setText(typed);
        e->accept();
        return;
    }
    const bool confirmKey = e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Escape;
    if (!m_errorPanel->isHidden() && confirmKey && m_errOk->isEnabled()) {
        clearError();
        return;
    }
    if (e->key() == Qt::Key_Escape) {
        resetToClock();
        return;
    }
    // Swallow everything else (Alt+F4 included): only the password field and
    // the buttons may react while the screen is locked.
    e->accept();
}

// ============================================================================
// 6. OobeWizard (Windows 11 Eerste-keer-instelwizard / OOBE v2 — 6 stappen)
// ============================================================================
OobeWizard::OobeWizard(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Welkom bij Arento OS");
    resize(780, 560);
    setStyleSheet(
        "OobeWizard { background: #f3f6fb; color: #1a1a1a; }"
        "QWidget#oobeCard { background: #ffffff; border: 1px solid #dcdfe6; border-radius: 14px; }"
        "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 9px 24px; font-size: 13px; font-weight: bold; }"
        "QPushButton#primaryBtn:hover { background: #1975c5; }"
        "QPushButton#optBtn { background: #f8f9fb; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 8px; padding: 11px 16px; font-size: 13px; text-align: left; }"
        "QPushButton#optBtn:hover { background: #e5f1fb; border-color: #0067c0; }"
        "QPushButton#optBtn:checked { background: #e5f1fb; border: 2px solid #0067c0; font-weight: bold; }"
        "QLineEdit, QComboBox { background: #ffffff; color: #1a1a1a; border: 1px solid #cbd5e1; border-radius: 6px; padding: 7px 10px; font-size: 13px; }"
        "QListWidget { background: #f8fafc; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 8px; padding: 4px; font-size: 13px; }"
        "QCheckBox { font-size: 13px; color: #1a1a1a; spacing: 8px; }");

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 18, 24, 18);
    outer->setSpacing(12);

    // Branded header + step pills
    auto *topBar = new QHBoxLayout();
    auto *logoLbl = new QLabel(this);
    logoLbl->setPixmap(WinIcons::startLogo(26).pixmap(26, 26));
    auto *brandLbl = new QLabel("<b>Arento OS</b> <span style='color:#64748b;'>— Eerste configuratie</span>", this);
    brandLbl->setStyleSheet("font-size: 14px;");
    topBar->addWidget(logoLbl);
    topBar->addSpacing(8);
    topBar->addWidget(brandLbl);
    topBar->addStretch();

    QList<QLabel *> pills;
    for (int i = 0; i < 6; ++i) {
        auto *pill = new QLabel(this);
        pill->setFixedSize(22, 6);
        pill->setStyleSheet(i == 0 ? "background:#0067c0; border-radius:3px;" : "background:#cbd5e1; border-radius:3px;");
        pills.append(pill);
        topBar->addWidget(pill);
        if (i < 5) topBar->addSpacing(4);
    }
    outer->addLayout(topBar);

    auto *card = new QWidget(this);
    card->setObjectName("oobeCard");
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(28, 22, 28, 22);
    cl->setSpacing(12);

    auto *stepLbl = new QLabel("Stap 1 van 6  •  Taal & Toetsenbord", card);
    stepLbl->setStyleSheet("color: #0067c0; font-size: 12px; font-weight: bold;");
    cl->addWidget(stepLbl);

    auto *stack = new QStackedWidget(card);

    // State tracked across steps for the final summary
    auto selLang = std::make_shared<QString>("Nederlands (België)");
    auto selKb = std::make_shared<QString>("België (AZERTY — punt)");
    auto selTheme = std::make_shared<QString>("Licht thema");
    auto selAlign = std::make_shared<QString>("Gecentreerd");

    // ── Stap 0: Taal & Toetsenbord ──
    auto *p0 = new QWidget(stack);
    auto *l0 = new QVBoxLayout(p0);
    l0->setSpacing(8);
    l0->addWidget(new QLabel("<b style='font-size:21px;'>Welkom bij Arento OS</b><br>"
                             "<span style='color:#52525b;'>Kies je systeemtaal en toetsenbordindeling om te beginnen.</span>", p0));
    auto *langCombo = new QComboBox(p0);
    langCombo->addItems({"Nederlands (België)", "Nederlands (Nederland)", "English (United States)", "Français (Belgique)"});
    connect(langCombo, &QComboBox::currentTextChanged, this, [selLang](const QString &t) {
        *selLang = t;
        Accessibility::setSystemLanguage(t);
    });
    l0->addWidget(langCombo);

    QList<QPushButton *> kbBtns;
    const QList<QPair<QString, QString>> kbOpts = {
        {"België (AZERTY — punt)", "be"},
        {"Nederland (QWERTY)", "nl"},
        {"VS Internationaal (QWERTY)", "us"}
    };
    for (int i = 0; i < kbOpts.size(); ++i) {
        auto *b = new QPushButton(kbOpts[i].first, p0);
        b->setObjectName("optBtn");
        b->setCheckable(true);
        b->setChecked(i == 0);
        kbBtns.append(b);
        l0->addWidget(b);
    }
    for (int i = 0; i < kbBtns.size(); ++i) {
        const QString code = kbOpts[i].second;
        const QString name = kbOpts[i].first;
        connect(kbBtns[i], &QPushButton::clicked, this, [kbBtns, i, code, name, selKb] {
            for (int j = 0; j < kbBtns.size(); ++j) kbBtns[j]->setChecked(j == i);
            *selKb = name;
            QSettings("Arento", "ArentoOS").setValue("input/keyboard", code);
            QProcess::startDetached("setxkbmap", {code});
        });
    }
    auto *kbTest = new QLineEdit(p0);
    kbTest->setPlaceholderText("Typ hier om je toetsenbordindeling te testen (bv. azerty / qwerty)...");
    l0->addWidget(kbTest);
    l0->addStretch();
    stack->addWidget(p0);

    // ── Stap 1: Verbinden met Wi-Fi / Netwerk ──
    auto *p1 = new QWidget(stack);
    auto *l1 = new QVBoxLayout(p1);
    l1->setSpacing(8);
    l1->addWidget(new QLabel("<b style='font-size:21px;'>Verbinden met een netwerk</b><br>"
                             "<span style='color:#52525b;'>Verbind met Wi-Fi voor apps en updates, of ga offline verder.</span>", p1));
    auto *netStatus = new QLabel("Netwerkstatus wordt gecontroleerd...", p1);
    netStatus->setStyleSheet("color: #0369a1; font-size: 12px; font-weight: bold;");
    l1->addWidget(netStatus);

    auto *wifiList = new QListWidget(p1);
    wifiList->setMinimumHeight(130);
    l1->addWidget(wifiList);

    auto *wifiRow = new QHBoxLayout();
    auto *wifiPass = new QLineEdit(p1);
    wifiPass->setEchoMode(QLineEdit::Password);
    wifiPass->setPlaceholderText("Wi-Fi wachtwoord...");
    auto *wifiConnBtn = new QPushButton("Verbinden", p1);
    wifiConnBtn->setObjectName("primaryBtn");
    auto *wifiScanBtn = new QPushButton("Vernieuwen", p1);
    wifiScanBtn->setObjectName("optBtn");
    wifiRow->addWidget(wifiPass, 1);
    wifiRow->addWidget(wifiConnBtn);
    wifiRow->addWidget(wifiScanBtn);
    l1->addLayout(wifiRow);

    auto scanWifi = [wifiList, netStatus]() {
        wifiList->clear();
        QProcess st;
        st.start("nmcli", {"-t", "-f", "TYPE,STATE,CONNECTION", "dev"});
        bool wiredConnected = false;
        QString activeName;
        if (st.waitForFinished(2000)) {
            const QStringList lines = QString::fromUtf8(st.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
            for (const QString &ln : lines) {
                const QStringList parts = ln.split(':');
                if (parts.size() >= 3 && parts[1] == "connected") {
                    wiredConnected = true;
                    activeName = parts[2] + " (" + parts[0] + ")";
                }
            }
        }
        netStatus->setText(wiredConnected
            ? QString("✓ Verbonden met: %1").arg(activeName)
            : "Geen actieve verbinding gevonden — kies een Wi-Fi-netwerk of klik Volgende.");

        QProcess wp;
        wp.start("nmcli", {"-t", "-f", "SSID,SIGNAL,SECURITY", "dev", "wifi", "list"});
        if (wp.waitForFinished(3000)) {
            const QStringList lines = QString::fromUtf8(wp.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
            for (const QString &ln : lines) {
                const QStringList parts = ln.split(':');
                if (parts.size() >= 2 && !parts[0].trimmed().isEmpty()) {
                    const QString sec = parts.size() >= 3 && !parts[2].isEmpty() ? parts[2] : "Open";
                    auto *it = new QListWidgetItem(QString("📶  %1   (%2%  •  %3)").arg(parts[0], parts[1], sec));
                    it->setData(Qt::UserRole, parts[0]);
                    wifiList->addItem(it);
                }
            }
        }
        if (wifiList->count() == 0) {
            wifiList->addItem(wiredConnected
                ? "Bekabelde Ethernet-verbinding actief (geen Wi-Fi-adapter vereist)"
                : "Geen Wi-Fi-netwerken in bereik — je kunt deze stap veilig overslaan.");
        }
    };
    connect(wifiScanBtn, &QPushButton::clicked, this, scanWifi);
    connect(wifiConnBtn, &QPushButton::clicked, this, [wifiList, wifiPass, netStatus] {
        auto *cur = wifiList->currentItem();
        if (!cur) return;
        const QString ssid = cur->data(Qt::UserRole).toString();
        if (ssid.isEmpty()) return;
        netStatus->setText("Verbinden met " + ssid + "...");
        QStringList args = {"dev", "wifi", "connect", ssid};
        if (!wifiPass->text().isEmpty()) args << "password" << wifiPass->text();
        QProcess::startDetached("nmcli", args);
    });
    scanWifi();
    l1->addStretch();
    stack->addWidget(p1);

    // ── Stap 2: Personaliseer je bureaublad ──
    auto *p2 = new QWidget(stack);
    auto *l2 = new QVBoxLayout(p2);
    l2->setSpacing(10);
    l2->addWidget(new QLabel("<b style='font-size:21px;'>Personaliseer je bureaublad</b><br>"
                             "<span style='color:#52525b;'>Kies je kleurmodus, taakbalk-uitlijning en accentkleur (direct live zichtbaar).</span>", p2));
    auto *themeRow = new QHBoxLayout();
    auto *bLight = new QPushButton("☀️  Licht thema\nHeldere Arento-stijl", p2);
    bLight->setObjectName("optBtn"); bLight->setCheckable(true); bLight->setChecked(true);
    auto *bDark = new QPushButton("🌙  Donker thema\nRustig voor de ogen", p2);
    bDark->setObjectName("optBtn"); bDark->setCheckable(true);
    themeRow->addWidget(bLight, 1);
    themeRow->addWidget(bDark, 1);
    l2->addLayout(themeRow);

    auto *alignRow = new QHBoxLayout();
    auto *bCenter = new QPushButton("⬜  Taakbalk gecentreerd\nModerne Arento-indeling", p2);
    bCenter->setObjectName("optBtn"); bCenter->setCheckable(true); bCenter->setChecked(true);
    auto *bLeft = new QPushButton("◧  Taakbalk links uitgelijnd\nKlassieke Windows 10-indeling", p2);
    bLeft->setObjectName("optBtn"); bLeft->setCheckable(true);
    alignRow->addWidget(bCenter, 1);
    alignRow->addWidget(bLeft, 1);
    l2->addLayout(alignRow);

    connect(bLight, &QPushButton::clicked, this, [this, bLight, bDark, selTheme] {
        bLight->setChecked(true); bDark->setChecked(false); *selTheme = "Licht thema";
        QSettings("Arento", "ArentoOS").setValue("theme/dark", false); emit themeSelected(false);
    });
    connect(bDark, &QPushButton::clicked, this, [this, bLight, bDark, selTheme] {
        bDark->setChecked(true); bLight->setChecked(false); *selTheme = "Donker thema";
        QSettings("Arento", "ArentoOS").setValue("theme/dark", true); emit themeSelected(true);
    });
    connect(bCenter, &QPushButton::clicked, this, [this, bCenter, bLeft, selAlign] {
        bCenter->setChecked(true); bLeft->setChecked(false); *selAlign = "Gecentreerd";
        QSettings("Arento", "ArentoOS").setValue("taskbar/centered", true); emit alignmentSelected(true);
    });
    connect(bLeft, &QPushButton::clicked, this, [this, bCenter, bLeft, selAlign] {
        bLeft->setChecked(true); bCenter->setChecked(false); *selAlign = "Links uitgelijnd";
        QSettings("Arento", "ArentoOS").setValue("taskbar/centered", false); emit alignmentSelected(false);
    });

    auto *accRow = new QHBoxLayout();
    accRow->addWidget(new QLabel("<b>Accentkleur:</b>", p2));
    const QList<QPair<QString, QString>> accents = {
        {"Arento Blauw", "#0067c0"}, {"Smaragd", "#059669"}, {"Paars", "#7c3aed"}, {"Koraal", "#e11d48"}
    };
    for (const auto &ac : accents) {
        auto *sw = new QPushButton(ac.first, p2);
        sw->setStyleSheet(QString("background:%1; color:white; border:none; border-radius:6px; padding:6px 12px; font-size:12px; font-weight:bold;").arg(ac.second));
        const QString hex = ac.second;
        connect(sw, &QPushButton::clicked, this, [hex] {
            QSettings("Arento", "ArentoOS").setValue("theme/accent", hex);
        });
        accRow->addWidget(sw);
    }
    accRow->addStretch();
    l2->addLayout(accRow);
    l2->addStretch();
    stack->addWidget(p2);

    // ── Stap 3: Aanbevolen Open-Source App-pakketten ──
    auto *p3 = new QWidget(stack);
    auto *l3 = new QVBoxLayout(p3);
    l3->setSpacing(10);
    l3->addWidget(new QLabel("<b style='font-size:21px;'>Aanbevolen App-pakketten</b><br>"
                             "<span style='color:#52525b;'>Vink aan wat je direct via Arento Store (Flathub) wilt laten installeren.</span>", p3));
    auto *cbBrowser  = new QCheckBox("🌐  Internet && Communicatie — Firefox, Discord && Thunderbird", p3);
    auto *cbOffice   = new QCheckBox("📄  Kantoor && Documenten — LibreOffice (Word, Excel, PowerPoint)", p3);
    auto *cbGaming   = new QCheckBox("🎮  Gaming && Windows-apps — Steam, Bottles && Wine-compatibiliteit", p3);
    auto *cbCreative = new QCheckBox("🎨  Creatief && Media — VLC Media Player, GIMP && OBS Studio", p3);
    cbBrowser->setChecked(true);
    cbOffice->setChecked(true);
    for (auto *cb : {cbBrowser, cbOffice, cbGaming, cbCreative}) {
        cb->setStyleSheet("QCheckBox { background:#f8fafc; border:1px solid #d4d4d8; border-radius:8px; padding:11px 14px; font-size:13px; color:#1a1a1a; }");
        l3->addWidget(cb);
    }
    l3->addStretch();
    stack->addWidget(p3);

    // ── Stap 4: Privacy, Beveiliging & Systeemherstel ──
    auto *p4 = new QWidget(stack);
    auto *l4 = new QVBoxLayout(p4);
    l4->setSpacing(10);
    l4->addWidget(new QLabel("<b style='font-size:21px;'>100% Gratis, Privé &amp; Veilig</b><br>"
                             "<span style='color:#52525b;'>Geen reclame, geen verplichte cloud-account en 0% telemetrie.</span>", p4));
    auto *cbSnap = new QCheckBox("🛡️  Automatisch een Timeshift-herstelpunt maken vóór grote updates", p4);
    cbSnap->setChecked(true);
    auto *cbBat80 = new QCheckBox("🔋  Accubescherming (80% laadlimiet voor laptops inschakelen)", p4);
    auto *cbHotkeys = new QCheckBox("⌨️  Windows-sneltoetsen actief (Win+E, Win+I, Win+L, Win+G, Win+Shift+S)", p4);
    cbHotkeys->setChecked(true);
    cbHotkeys->setEnabled(false);
    for (auto *cb : {cbSnap, cbBat80, cbHotkeys}) {
        cb->setStyleSheet("QCheckBox { background:#f8fafc; border:1px solid #d4d4d8; border-radius:8px; padding:10px 14px; font-size:13px; color:#1a1a1a; }");
        l4->addWidget(cb);
    }
    l4->addStretch();
    stack->addWidget(p4);

    // ── Stap 5: Alles is klaar! ──
    auto *p5 = new QWidget(stack);
    auto *l5 = new QVBoxLayout(p5);
    l5->setSpacing(10);
    l5->addWidget(new QLabel("<b style='font-size:23px;'>Alles staat klaar!</b><br>"
                             "<span style='color:#52525b;'>Je persoonlijke Arento OS-bureaublad is helemaal ingesteld.</span>", p5));
    auto *summaryLbl = new QLabel(p5);
    summaryLbl->setWordWrap(true);
    summaryLbl->setStyleSheet("background:#f8fafc; border:1px solid #d4d4d8; border-radius:10px; padding:16px; font-size:13px; color:#1e293b; line-height:150%;");
    l5->addWidget(summaryLbl);
    l5->addStretch();
    stack->addWidget(p5);

    cl->addWidget(stack, 1);

    auto *navRow = new QHBoxLayout();
    auto *prevBtn = new QPushButton("Vorige", card);
    prevBtn->setObjectName("optBtn");
    prevBtn->setEnabled(false);
    auto *nextBtn = new QPushButton("Volgende", card);
    nextBtn->setObjectName("primaryBtn");
    navRow->addWidget(prevBtn);
    navRow->addStretch();
    navRow->addWidget(nextBtn);
    cl->addLayout(navRow);

    const QStringList stepTitles = {
        "Taal & Toetsenbord",
        "Netwerk & Wi-Fi",
        "Personaliseren",
        "Aanbevolen Apps",
        "Privacy & Beveiliging",
        "Voltooid"
    };

    auto updateStep = [=]() {
        stack->setCurrentIndex(m_step);
        stepLbl->setText(QString("Stap %1 van 6  •  %2").arg(m_step + 1).arg(stepTitles[m_step]));
        for (int i = 0; i < pills.size(); ++i) {
            pills[i]->setStyleSheet(i <= m_step
                ? "background:#0067c0; border-radius:3px;"
                : "background:#cbd5e1; border-radius:3px;");
        }
        prevBtn->setEnabled(m_step > 0);
        nextBtn->setText(m_step == 5 ? "Aan de slag" : "Volgende");
        if (m_step == 5) {
            QStringList packs;
            if (cbBrowser->isChecked())  packs << "Internet & Communicatie";
            if (cbOffice->isChecked())   packs << "Kantoor (LibreOffice)";
            if (cbGaming->isChecked())   packs << "Gaming & Wine";
            if (cbCreative->isChecked()) packs << "Creatief & Media";
            summaryLbl->setText(QString(
                "<b>Taal:</b> %1<br>"
                "<b>Toetsenbord:</b> %2<br>"
                "<b>Weergave:</b> %3 • Taakbalk %4<br>"
                "<b>App-pakketten:</b> %5<br>"
                "<b>Automatisch herstelpunt vóór updates:</b> %6")
                .arg(*selLang, *selKb, *selTheme, *selAlign,
                     packs.isEmpty() ? "Geen extra pakketten geselecteerd" : packs.join(", "),
                     cbSnap->isChecked() ? "Ingeschakeld" : "Uitgeschakeld"));
        }
    };
    connect(prevBtn, &QPushButton::clicked, this, [this, updateStep] {
        if (m_step > 0) { --m_step; updateStep(); }
    });
    connect(nextBtn, &QPushButton::clicked, this, [this, updateStep, cbBrowser, cbOffice, cbGaming, cbCreative, cbSnap, cbBat80] {
        if (m_step < 5) {
            ++m_step;
            updateStep();
        } else {
            QSettings st("Arento", "ArentoOS");
            st.setValue("oobe/completed", true);
            st.setValue("update/autoSnapshot", cbSnap->isChecked());
            st.setValue("power/battery80", cbBat80->isChecked());

            QStringList flatpaks;
            if (cbBrowser->isChecked())  flatpaks << "org.mozilla.firefox" << "com.discordapp.Discord" << "org.mozilla.Thunderbird";
            if (cbOffice->isChecked())   flatpaks << "org.libreoffice.LibreOffice";
            if (cbGaming->isChecked())   flatpaks << "com.valvesoftware.Steam" << "com.usebottles.bottles";
            if (cbCreative->isChecked()) flatpaks << "org.videolan.VLC" << "org.gimp.GIMP" << "com.obsproject.Studio";
            if (!flatpaks.isEmpty()) {
                QProcess::startDetached("sh", {"-c",
                    "flatpak remote-add --user --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo && "
                    "flatpak install -y --user --noninteractive flathub " + flatpaks.join(' ')});
            }
            emit finishedWizard();
        }
    });

    outer->addWidget(card, 1);
}
