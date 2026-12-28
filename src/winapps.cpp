#include "winapps.h"
#include "uitranslate.h"
#include "terminalview.h"
#include "appconnect.h"
#include "appextras.h"
#include "apptools.h"
#include "proapps2.h"
#include "proapps3.h"
#include <QStringConverter>
#include <QCheckBox>
#include <QDesktopServices>
#include <QTemporaryDir>
#include <algorithm>
#include <csignal>
#include "icons.h"
#include "printhelper.h"
#include <QShortcut>
#include <QLineF>
#include <QTransform>
#include <QSignalBlocker>
#include <QDialog>
#include <QActionGroup>
#include <QKeySequence>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QTabWidget>
#include <QTabBar>
#include <QPlainTextEdit>
#include <QTextBrowser>
#include <QSplitter>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QStackedWidget>
#include <QScrollArea>
#include <QListWidget>
#include <QDateEdit>
#include <QDoubleSpinBox>
#include <QProgressBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QInputDialog>
#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QApplication>
#include <QClipboard>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QEvent>
#include <QPointer>
#include "asyncproc.h"
#include <QDateTime>
#include <QTimer>
#include <QProcess>
#include <QSettings>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QToolButton>
#include <QFontDialog>
#include <QFontDatabase>
#include <QTextDocument>
#include <QTextCursor>
#include <QTextBlock>
#include <QEnterEvent>
#include <QShowEvent>
#include <QAbstractButton>
#include <QButtonGroup>
#include <QTextEdit>
#include <QTextCharFormat>
#include <QTextListFormat>
#include <QTextList>
#include <QPainterPath>
#include <QFrame>
#include <memory>
#include <iterator>
#include <utility>
#include <QUrl>
#include <QTextFormat>
#include "fluentfont.h"
#include "winwindow.h"
#include "appprocess.h"
#include "winparity.h"
#include <QLocale>
#include <cmath>

// ============================================================================
// Shared Windows 11 helpers for the apps in this file
// ============================================================================
namespace {

// Recorders that were told to stop and are still finishing their file in the background
QList<QPointer<QProcess>> &stoppingRecorders()
{
    static QList<QPointer<QProcess>> list;
    return list;
}

// The stopped (but still running) recorder that is writing this file, if any
QProcess *recorderStillWriting(const QString &path)
{
    for (const QPointer<QProcess> &p : std::as_const(stoppingRecorders())) {
        if (p && p->state() != QProcess::NotRunning && p->arguments().contains(path))
            return p;
    }
    return nullptr;
}

// Runs when the application object goes away: without an event loop no timer would fire and the
// recorder's pipes would close under it, so wait here (no window is left) until the file is done
void finishStoppingRecorders()
{
    for (const QPointer<QProcess> &p : std::as_const(stoppingRecorders())) {
        if (!p || p->state() == QProcess::NotRunning || p->waitForFinished(5000))
            continue;
        p->terminate();
        if (!p->waitForFinished(2000)) {
            p->kill();
            p->waitForFinished(500);
        }
    }
}

enum class StopSignal { QuitKey, Interrupt, Terminate };

StopSignal stopSignalFor(const QProcess *p)
{
    // ffmpeg closes its file after "q", wf-recorder after SIGINT
    return p->program().contains("ffmpeg") ? StopSignal::QuitKey : StopSignal::Interrupt;
}

// Stops a recorder without waiting for it. The process no longer belongs to the window (closing it
// must not kill the recorder half-way): it deletes itself when it ends, gets terminate() after
// graceMs and kill() two seconds later.
void stopRecorderDetached(QProcess *p, StopSignal how, int graceMs)
{
    p->setParent(nullptr);
    if (p->state() == QProcess::NotRunning) {
        p->deleteLater();
        return;
    }
    QObject::connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), p, &QObject::deleteLater);
    QObject::connect(p, &QProcess::errorOccurred, p, [p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            p->deleteLater(); // no finished() in that case
    });
    static const bool waitsAtExit = (qAddPostRoutine(finishStoppingRecorders), true);
    Q_UNUSED(waitsAtExit)
    stoppingRecorders().removeIf([](const QPointer<QProcess> &q) { return q.isNull(); });
    stoppingRecorders() << p;

    if (how == StopSignal::QuitKey) {
        p->write("q\n");
        p->waitForBytesWritten(100); // on its way even if the application ends right now
        p->closeWriteChannel();
    } else if (how == StopSignal::Interrupt && p->processId() > 0) {
        ::kill(static_cast<pid_t>(p->processId()), SIGINT);
    } else {
        p->terminate();
    }
    QTimer::singleShot(graceMs, p, [p] {
        if (p->state() == QProcess::NotRunning)
            return;
        p->terminate();
        QTimer::singleShot(2000, p, [p] {
            if (p->state() != QProcess::NotRunning)
                p->kill();
        });
    });
}

QColor themeInk(bool dark)
{
    return dark ? QColor("#f3f3f3") : QColor("#1a1a1a");
}

// Line icons the Fluent glyph table has no entry for, drawn with QPainter:
// "menu" (hamburger), "list" (bullets), "save", "snip_rect", "snip_window",
// "snip_full" and "snip_free".
QIcon drawnIcon(const QString &kind, int size, const QColor &ink)
{
    const qreal dpr = qMax<qreal>(1.0, qApp ? qApp->devicePixelRatio() : 1.0);
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = size;
    QPen pen(ink, qMax<qreal>(1.0, s / 14.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    if (kind == QLatin1String("list")) {
        for (int i = 0; i < 3; ++i) {
            const qreal y = s * (0.28 + 0.22 * i);
            p.setBrush(ink);
            p.drawEllipse(QPointF(s * 0.2, y), s * 0.06, s * 0.06);
            p.setBrush(Qt::NoBrush);
            p.drawLine(QPointF(s * 0.38, y), QPointF(s * 0.86, y));
        }
    } else if (kind == QLatin1String("save")) {
        const QRectF r(s * 0.16, s * 0.16, s * 0.68, s * 0.68);
        p.drawRoundedRect(r, s * 0.08, s * 0.08);
        p.drawRect(QRectF(s * 0.32, s * 0.16, s * 0.34, s * 0.2));
        p.drawRect(QRectF(s * 0.28, s * 0.56, s * 0.44, s * 0.28));
    } else if (kind == QLatin1String("shapes")) {
        p.drawRect(QRectF(s * 0.14, s * 0.14, s * 0.46, s * 0.46));
        p.drawEllipse(QRectF(s * 0.4, s * 0.4, s * 0.46, s * 0.46));
    } else if (kind == QLatin1String("snip_rect")) {
        pen.setStyle(Qt::DashLine);
        p.setPen(pen);
        p.drawRect(QRectF(s * 0.16, s * 0.24, s * 0.68, s * 0.52));
    } else if (kind == QLatin1String("snip_window")) {
        const QRectF r(s * 0.14, s * 0.2, s * 0.72, s * 0.6);
        p.drawRoundedRect(r, s * 0.06, s * 0.06);
        p.drawLine(QPointF(r.left(), s * 0.36), QPointF(r.right(), s * 0.36));
    } else if (kind == QLatin1String("snip_full")) {
        p.drawRoundedRect(QRectF(s * 0.12, s * 0.18, s * 0.76, s * 0.5), s * 0.05, s * 0.05);
        p.drawLine(QPointF(s * 0.5, s * 0.68), QPointF(s * 0.5, s * 0.8));
        p.drawLine(QPointF(s * 0.34, s * 0.82), QPointF(s * 0.66, s * 0.82));
    } else if (kind == QLatin1String("snip_free")) {
        pen.setStyle(Qt::DashLine);
        p.setPen(pen);
        QPainterPath path(QPointF(s * 0.2, s * 0.5));
        path.cubicTo(QPointF(s * 0.1, s * 0.15), QPointF(s * 0.7, s * 0.1), QPointF(s * 0.82, s * 0.4));
        path.cubicTo(QPointF(s * 0.92, s * 0.7), QPointF(s * 0.4, s * 0.95), QPointF(s * 0.2, s * 0.5));
        p.drawPath(path);
    } else { // "menu"
        for (int i = 0; i < 3; ++i) {
            const qreal y = s * (0.3 + 0.2 * i);
            p.drawLine(QPointF(s * 0.18, y), QPointF(s * 0.82, y));
        }
    }
    p.end();
    return QIcon(pm);
}

// Marks a button for a drawn icon; retintDrawn() (re)creates it in the theme's ink.
void tagDrawn(QAbstractButton *b, const QString &kind, int size)
{
    b->setProperty("drawnIcon", kind);
    b->setProperty("drawnIconSize", size);
    b->setIconSize(QSize(size, size));
}

void retintDrawn(QWidget *root, bool dark)
{
    if (!root)
        return;
    QList<QAbstractButton *> buttons = root->findChildren<QAbstractButton *>();
    if (auto *self = qobject_cast<QAbstractButton *>(root))
        buttons.prepend(self);
    for (QAbstractButton *b : buttons) {
        const QString kind = b->property("drawnIcon").toString();
        if (!kind.isEmpty())
            b->setIcon(drawnIcon(kind, qMax(1, b->property("drawnIconSize").toInt()), themeInk(dark)));
    }
}

// Flat icon button (Windows 11 subtle button); text fallback without the icon font.
QToolButton *makeIconButton(QWidget *parent, const QString &objectName, const QString &glyphName,
                            const QString &fallback, const QString &toolTip, int iconSize = 16)
{
    auto *b = new QToolButton(parent);
    b->setObjectName(objectName);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setToolTip(toolTip);
    b->setAccessibleName(toolTip);
    if (!FluentFont::tag(b, glyphName, iconSize))
        b->setText(fallback);
    return b;
}

// Round capture button (Sound Recorder record button, Camera shutter), painted like
// Windows 11. Reads the dynamic properties "captureKind" ("record", "photo", "video"),
// "active" (recording in progress) and "dark".
class RoundCaptureButton : public QAbstractButton
{
public:
    RoundCaptureButton(const QString &kind, int diameter, QWidget *parent = nullptr)
        : QAbstractButton(parent)
    {
        setProperty("captureKind", kind);
        setFixedSize(diameter, diameter);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QString kind = property("captureKind").toString();
        const bool active = property("active").toBool();
        const bool dark = property("dark").toBool();
        const QRectF r = QRectF(rect()).adjusted(2, 2, -2, -2);
        const QPointF c = r.center();
        const qreal d = r.width();
        if (kind == QLatin1String("record") || active) {
            QColor red = dark ? QColor("#ff99a4") : QColor("#c42b1c");
            if (isDown())
                red = red.darker(115);
            else if (underMouse())
                red = red.lighter(108);
            p.setPen(Qt::NoPen);
            p.setBrush(red);
            p.drawEllipse(r);
            const QColor inner = dark ? QColor("#1a1a1a") : QColor("#ffffff");
            p.setBrush(inner);
            if (active) {
                const qreal sq = d * 0.3;
                p.drawRoundedRect(QRectF(c.x() - sq / 2, c.y() - sq / 2, sq, sq), sq * 0.18, sq * 0.18);
            } else {
                p.drawEllipse(c, d * 0.14, d * 0.14);
            }
            return;
        }
        // Photo / video shutter: light disc with a thin ring and the mode glyph
        QColor face = dark ? QColor("#f3f3f3") : QColor("#ffffff");
        if (isDown())
            face = face.darker(110);
        else if (underMouse())
            face = face.darker(104);
        p.setPen(QPen(dark ? QColor(255, 255, 255, 90) : QColor(0, 0, 0, 40), 2));
        p.setBrush(face);
        p.drawEllipse(r);
        if (kind == QLatin1String("video")) {
            p.setPen(Qt::NoPen);
            p.setBrush(dark ? QColor("#ff99a4") : QColor("#c42b1c"));
            p.drawEllipse(c, d * 0.16, d * 0.16);
        } else {
            const int gs = qRound(d * 0.42);
            const QIcon ic = FluentFont::icon(QStringLiteral("camera"), gs, QColor("#1a1a1a"));
            if (!ic.isNull())
                ic.paint(&p, QRect(qRound(c.x()) - gs / 2, qRound(c.y()) - gs / 2, gs, gs));
            else {
                p.setPen(QPen(QColor("#1a1a1a"), 2));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(c, d * 0.16, d * 0.16);
            }
        }
    }
    void enterEvent(QEnterEvent *e) override
    {
        update();
        QAbstractButton::enterEvent(e);
    }
    void leaveEvent(QEvent *e) override
    {
        update();
        QAbstractButton::leaveEvent(e);
    }
};

// Common Windows 11 flyout menu look (light/dark)
QString fluentMenuStyle(bool dark)
{
    return QStringLiteral(
               "QMenu { background: %1; color: %2; border: 1px solid %3; border-radius: 8px; padding: 4px; }"
               "QMenu::item { background: transparent; padding: 6px 28px 6px 12px; border-radius: 4px; }"
               "QMenu::item:selected { background: %4; }"
               "QMenu::item:disabled { color: %5; }"
               "QMenu::separator { height: 1px; background: %3; margin: 4px 8px; }"
               "QMenu::icon { padding-left: 8px; }")
        .arg(dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#f9f9f9"),
             dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a"),
             dark ? QStringLiteral("#3a3a3a") : QStringLiteral("#e5e5e5"),
             dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)"),
             dark ? QStringLiteral("#7a7a7a") : QStringLiteral("#a0a0a0"));
}

} // namespace

// ============================================================================
// 1. SnipOverlay (Fullscreen Win+Shift+S Region Capture)
// ============================================================================
SnipOverlay::SnipOverlay(const QPixmap &screenCapture, QWidget *parent)
    : QWidget(parent)
    , m_full(screenCapture)
{
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    // The bar at the top of the screen, like Windows: the shape, the whole screen or stop
    m_modes = new QWidget(this);
    m_modes->setObjectName("snipModes");
    m_modes->setAttribute(Qt::WA_StyledBackground, true);
    m_modes->setAttribute(Qt::WA_NoMousePropagation, true); // next to a button is not a selection
    m_modes->setCursor(Qt::ArrowCursor);
    m_modes->setStyleSheet("QWidget#snipModes { background: #2c2c2c; border: 1px solid #454545; border-radius: 8px; }"
                           "QToolButton { background: transparent; border: none; border-radius: 4px; }"
                           "QToolButton:hover { background: rgba(255,255,255,24); }"
                           "QToolButton:checked { background: rgba(255,255,255,40); }");
    auto *row = new QHBoxLayout(m_modes);
    row->setContentsMargins(6, 6, 6, 6);
    row->setSpacing(4);
    const auto button = [this, row](const char *name, const QIcon &icon, const QString &text) {
        auto *b = new QToolButton(m_modes);
        b->setObjectName(name);
        b->setIcon(icon);
        b->setIconSize(QSize(20, 20));
        b->setFixedSize(40, 36);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(text);
        b->setAccessibleName(text);
        row->addWidget(b);
        return b;
    };
    auto *shape = button("snipShapeRect", drawnIcon("snip_rect", 20, Qt::white), "Rechthoek");
    auto *free = button("snipShapeFree", drawnIcon("snip_free", 20, Qt::white), "Vrije vorm");
    auto *full = button("snipShapeFull", drawnIcon("snip_full", 20, Qt::white), "Volledig scherm");
    auto *stop = button("snipShapeStop", WinIcons::fluentGlyph("close", 18, Qt::white), "Annuleren");
    auto *group = new QButtonGroup(this);
    for (QToolButton *b : {shape, free}) {
        b->setCheckable(true);
        group->addButton(b);
    }
    shape->setChecked(true);
    connect(free, &QToolButton::toggled, this, [this](bool on) { m_freeForm = on; });
    connect(full, &QToolButton::clicked, this, [this] { emit regionCaptured(m_full); });
    connect(stop, &QToolButton::clicked, this, &SnipOverlay::cancelled);
    m_modes->adjustSize();
}

void SnipOverlay::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    m_modes->move((width() - m_modes->width()) / 2, 16);
}

QRect SnipOverlay::selectionToCapture(const QRect &sel, const QSize &overlaySize, const QSize &captureSize)
{
    const QRect bounds(QPoint(0, 0), captureSize);
    if (overlaySize.isEmpty() || captureSize.isEmpty())
        return sel & bounds;
    const qreal sx = qreal(captureSize.width()) / overlaySize.width();
    const qreal sy = qreal(captureSize.height()) / overlaySize.height();
    const QRectF scaled(sel.x() * sx, sel.y() * sy, sel.width() * sx, sel.height() * sy);
    return scaled.toAlignedRect() & bounds;
}

void SnipOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.drawPixmap(rect(), m_full);
    p.fillRect(rect(), QColor(0, 0, 0, 125));

    if (m_freeForm && m_dragging) {
        p.setRenderHint(QPainter::Antialiasing);
        p.save();
        p.setClipPath(m_outline);
        p.drawPixmap(rect(), m_full);
        p.restore();
        p.setPen(QPen(QColor("#60cdff"), 2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(m_outline);
    } else if (m_sel.width() > 4 && m_sel.height() > 4) {
        const QRect r = m_sel.normalized();
        p.drawPixmap(r, m_full, selectionToCapture(r, size(), m_full.size()));
        p.setPen(QPen(QColor("#60cdff"), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r);

        // Dimension pill
        const QString dim = QString("%1 \u00D7 %2").arg(r.width()).arg(r.height());
        const QRect pill(r.left(), qMax(8, r.top() - 28), 96, 22);
        p.setBrush(QColor(20, 20, 24, 220));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(pill, 5, 5);
        p.setPen(Qt::white);
        p.drawText(pill, Qt::AlignCenter, dim);
    } else {
        // Top instruction pill
        const QString hint = QStringLiteral("Sleep een gebied om te knippen  •  Enter = Volledig scherm  •  Esc = Annuleren");
        const int pillWidth = qMin(width() - 16, p.fontMetrics().horizontalAdvance(hint) + 40);
        const QRect topPill((width() - pillWidth) / 2, m_modes->geometry().bottom() + 12, pillWidth, 38);
        p.setBrush(QColor(28, 28, 32, 232));
        p.setPen(QPen(QColor(255, 255, 255, 45), 1));
        p.drawRoundedRect(topPill, 10, 10);
        p.setPen(Qt::white);
        p.drawText(topPill, Qt::AlignCenter, hint);
    }
}

void SnipOverlay::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_dragging = true;
        m_origin = e->pos();
        m_sel = QRect(m_origin, QSize());
        m_outline = QPainterPath(m_origin);
        m_modes->hide(); // not in the way of the selection
        update();
    } else if (e->button() == Qt::RightButton) {
        emit cancelled();
    }
}

void SnipOverlay::mouseMoveEvent(QMouseEvent *e)
{
    if (m_dragging) {
        m_sel = QRect(m_origin, e->pos()).normalized();
        if (m_freeForm)
            m_outline.lineTo(e->pos());
        update();
    }
}

void SnipOverlay::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_dragging && e->button() == Qt::LeftButton) {
        m_dragging = false;
        if (m_freeForm) {
            m_outline.closeSubpath();
            const QTransform toPixels = QTransform::fromScale(qreal(m_full.width()) / width(), qreal(m_full.height()) / height());
            const QImage cut = m_outline.boundingRect().width() > 8 && m_outline.boundingRect().height() > 8
                                   ? AppTools::cutOut(m_full.toImage(), toPixels.map(m_outline)) : QImage();
            if (!cut.isNull()) {
                emit regionCaptured(QPixmap::fromImage(cut));
            } else { // a click: try again
                m_modes->show();
                update();
            }
            return;
        }
        const QRect r = m_sel.normalized();
        if (r.width() > 8 && r.height() > 8)
            emit regionCaptured(m_full.copy(selectionToCapture(r, size(), m_full.size())));
        else
            emit regionCaptured(m_full);
    }
}

void SnipOverlay::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) emit cancelled();
    else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) emit regionCaptured(m_full);
}

// ============================================================================
// 2. SnippingToolApp (Knipprogramma v2: Annoteren + Schermopname + OCR)
// ============================================================================
class SnippingToolApp::AnnotateCanvas : public QWidget
{
public:
    explicit AnnotateCanvas(QWidget *parent = nullptr) : QWidget(parent)
    {
        setObjectName("snipCanvas");
        setMinimumSize(480, 300);
        setCursor(Qt::CrossCursor);
    }
    enum Tool { Pen, Line, Arrow, Rect, Ellipse, Crop };
    std::function<void()> onChanged; // an undo step was added or used

    void setImage(const QPixmap &pm)
    {
        m_img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        m_undo.clear();
        m_redo.clear();
        m_drawing = false;
        changed();
    }
    // The same knipsel, edited: can be undone
    void editImage(const QImage &img)
    {
        m_undo << m_img;
        if (m_undo.size() > 20)
            m_undo.removeFirst();
        m_redo.clear();
        m_img = img.convertToFormat(QImage::Format_ARGB32);
        changed();
    }
    void step(bool back)
    {
        QList<QImage> &from = back ? m_undo : m_redo, &to = back ? m_redo : m_undo;
        if (from.isEmpty())
            return;
        m_drawing = false;
        to << m_img;
        m_img = from.takeLast();
        changed();
    }
    bool canStep(bool back) const { return !(back ? m_undo : m_redo).isEmpty(); }
    QImage image() const { return m_img; }
    void setPenStyle(const QColor &c, int width) { m_color = c; m_penW = width; m_tool = Pen; }
    void setTool(Tool tool) { m_tool = tool; }
    void setDark(bool dark) { m_dark = dark; update(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), m_dark ? QColor("#202020") : QColor("#f3f3f3"));
        if (m_img.isNull()) {
            // Windows 11 Snipping Tool empty state: a centred hint
            QFont f = font();
            f.setPixelSize(14);
            p.setFont(f);
            p.setPen(m_dark ? QColor("#c5c5c5") : QColor("#5f5f5f"));
            p.drawText(rect().adjusted(24, 0, -24, 0), int(Qt::AlignCenter) | int(Qt::TextWordWrap),
                       UiTranslate::text("Druk op Win + Shift + S om een knipsel te maken."));
            return;
        }
        m_drawRect = targetRect();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(m_drawRect, m_img);
        if (!m_drawing)
            return;
        p.setClipRect(m_drawRect);
        p.translate(m_drawRect.topLeft());
        p.scale(qreal(m_drawRect.width()) / m_img.width(), qreal(m_drawRect.height()) / m_img.height());
        if (m_tool == Crop) {
            QPainterPath dim;
            dim.addRect(m_img.rect());
            dim.addRect(cropRect());
            p.fillPath(dim, QColor(0, 0, 0, 120));
            QPen edge(Qt::white, 2);
            edge.setCosmetic(true);
            p.setPen(edge);
            p.drawRect(cropRect());
        } else {
            drawInk(p);
        }
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && !m_img.isNull() && m_drawRect.contains(e->pos())) {
            m_drawing = true;
            m_from = m_to = toImagePt(e->pos());
            m_stroke = QPainterPath(m_from);
            update();
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (m_drawing && !m_img.isNull()) {
            m_to = toImagePt(e->pos());
            m_stroke.lineTo(m_to);
            update();
        }
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (!m_drawing || e->button() != Qt::LeftButton)
            return;
        m_drawing = false;
        update();
        if (m_from == m_to)
            return; // only a click
        if (m_tool == Crop) {
            if (const QRect r = cropRect(); r.width() > 4 && r.height() > 4)
                editImage(m_img.copy(r));
            return;
        }
        QImage drawn = m_img;
        QPainter ip(&drawn);
        drawInk(ip);
        ip.end();
        editImage(drawn);
    }

private:
    void changed()
    {
        update();
        if (onChanged)
            onChanged();
    }
    QRect cropRect() const { return QRect(m_from, m_to).normalized().intersected(m_img.rect()); }
    void drawInk(QPainter &p) const
    {
        p.setRenderHint(QPainter::Antialiasing);
        // The shapes are never see-through, also not with the marker
        const bool pen = m_tool == Pen;
        const QColor ink = pen ? m_color : QColor(m_color.red(), m_color.green(), m_color.blue());
        p.setPen(QPen(ink, pen ? m_penW : 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        switch (m_tool) {
        case Pen: p.drawPath(m_stroke); break;
        case Line: p.drawLine(m_from, m_to); break;
        case Rect: p.drawRect(QRect(m_from, m_to).normalized()); break;
        case Ellipse: p.drawEllipse(QRect(m_from, m_to).normalized()); break;
        case Arrow: {
            const QLineF line(m_from, m_to);
            p.drawLine(line);
            for (double angle : {-28.0, 28.0}) {
                QLineF side(m_to, m_from);
                side.setLength(qMin(22.0, line.length()));
                side.setAngle(QLineF(m_to, m_from).angle() + angle);
                p.drawLine(side);
            }
            break;
        }
        case Crop: break;
        }
    }
    QRect targetRect() const
    {
        const QSize s = m_img.size().scaled(width() - 24, height() - 24, Qt::KeepAspectRatio);
        return QRect((width() - s.width()) / 2, (height() - s.height()) / 2, s.width(), s.height());
    }
    QPoint toImagePt(const QPoint &wPt) const
    {
        if (m_drawRect.width() <= 0 || m_drawRect.height() <= 0) return QPoint();
        const int ix = (wPt.x() - m_drawRect.left()) * m_img.width() / m_drawRect.width();
        const int iy = (wPt.y() - m_drawRect.top()) * m_img.height() / m_drawRect.height();
        return QPoint(ix, iy);
    }
    QImage m_img;
    QRect m_drawRect;
    bool m_drawing = false;
    bool m_dark = false;
    Tool m_tool = Pen;
    QPoint m_from, m_to;
    QPainterPath m_stroke;
    QList<QImage> m_undo, m_redo;
    QColor m_color = QColor("#ef4444");
    int m_penW = 4;
};

namespace {
struct SnipModeInfo
{
    const char *icon;
    const char *label;
};
// Windows 11 Snipping Tool snip modes (nl-NL). Only the modes the capture paths
// support are offered: a rectangle selection and an instant full-screen capture.
const SnipModeInfo kSnipModes[] = {
    {"snip_rect", "Rechthoek"},
    {"snip_full", "Volledig scherm"},
};
constexpr int kSnipModeCount = int(std::size(kSnipModes));
constexpr int kSnipModeFull = 1;
} // namespace

SnippingToolApp::SnippingToolApp(const QPixmap &initialSnip, QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Knipprogramma");
    resize(860, 580);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    // Compact command bar: [+ Nieuw] [mode v] [Geen vertraging v] [camera|video]
    auto *bar = new QWidget(this);
    bar->setObjectName("snipBar");
    bar->setFixedHeight(48);
    auto *hl = new QHBoxLayout(bar);
    hl->setContentsMargins(12, 6, 12, 6);
    hl->setSpacing(4);

    m_newBtn = new QPushButton(bar);
    m_newBtn->setObjectName("primaryBtn");
    m_newBtn->setFocusPolicy(Qt::NoFocus);
    m_newBtn->setFixedHeight(32);
    m_newBtn->setToolTip("Nieuw knipsel (Win+Shift+S)");
    connect(m_newBtn, &QPushButton::clicked, this, &SnippingToolApp::startNew);

    m_modeBtn = new QToolButton(bar);
    m_modeBtn->setObjectName("snipModeBtn");
    m_modeBtn->setAutoRaise(true);
    m_modeBtn->setFocusPolicy(Qt::NoFocus);
    m_modeBtn->setPopupMode(QToolButton::InstantPopup);
    m_modeBtn->setFixedHeight(32);
    auto *modeMenu = new QMenu(m_modeBtn);
    modeMenu->setObjectName("snipModeMenu");
    for (int i = 0; i < kSnipModeCount; ++i) {
        QAction *a = modeMenu->addAction(QString::fromUtf8(kSnipModes[i].label));
        a->setData(i);
        connect(a, &QAction::triggered, this, [this, i] { setSnipMode(i); });
    }
    m_modeBtn->setMenu(modeMenu);

    m_delayCombo = new QComboBox(bar);
    m_delayCombo->setObjectName("snipDelay");
    m_delayCombo->setFocusPolicy(Qt::NoFocus);
    m_delayCombo->addItem("Geen vertraging", 0);
    m_delayCombo->addItem("Vertraging van 3 seconden", 3);
    m_delayCombo->addItem("Vertraging van 5 seconden", 5);
    m_delayCombo->addItem("Vertraging van 10 seconden", 10);

    // Cancellable delay timer: restarted for each new delayed snip, stopped when a
    // screen recording starts.
    m_delayTimer = new QTimer(this);
    m_delayTimer->setSingleShot(true);
    connect(m_delayTimer, &QTimer::timeout, this, [this] { requestSnip(m_pendingFullScreen); });
    // Region selection can take a while; without any answer the window still comes back
    m_snipWatchdog = new QTimer(this);
    m_snipWatchdog->setObjectName(QStringLiteral("snipWatchdog"));
    m_snipWatchdog->setSingleShot(true);
    m_snipWatchdog->setInterval(120000);
    connect(m_snipWatchdog, &QTimer::timeout, this, [this] {
        snipRequestFinished(false, QStringLiteral("Er is geen knipsel gemaakt."));
        // The shell closes its selection as well, so a late result cannot end a next request
        emit snipRequestCancelled();
    });

    // Photo / video segmented toggle
    auto *seg = new QWidget(bar);
    seg->setObjectName("snipSegment");
    auto *segL = new QHBoxLayout(seg);
    segL->setContentsMargins(2, 2, 2, 2);
    segL->setSpacing(2);
    auto *photoBtn = makeIconButton(seg, "snipPhotoMode", "camera", "Foto", "Knipselmodus", 16);
    m_videoBtn = makeIconButton(seg, "snipVideoMode", "video", "Video", "Opnamemodus", 16);
    auto *segGroup = new QButtonGroup(seg);
    segGroup->setExclusive(true);
    for (QToolButton *b : {photoBtn, m_videoBtn}) {
        b->setCheckable(true);
        b->setFixedSize(36, 28);
        segGroup->addButton(b);
        segL->addWidget(b);
    }
    photoBtn->setChecked(true);
    connect(m_videoBtn, &QToolButton::toggled, this, [this](bool) { updateNewButton(); });

    hl->addWidget(m_newBtn);
    hl->addSpacing(6);
    hl->addWidget(m_modeBtn);
    hl->addWidget(m_delayCombo);
    hl->addSpacing(6);
    hl->addWidget(seg);
    hl->addStretch();
    hl->addWidget(makeIconButton(bar, "snipMoreBtn", "more", "…", "Meer weergeven", 16));
    if (auto *more = bar->findChild<QToolButton *>("snipMoreBtn")) {
        more->setPopupMode(QToolButton::InstantPopup);
        more->setFixedSize(36, 32);
        auto *moreMenu = new QMenu(more);
        QAction *aSave = moreMenu->addAction("Opslaan als");
        QAction *aCopy = moreMenu->addAction("Kopiëren");
        moreMenu->addSeparator();
        QAction *aOcr = moreMenu->addAction("Tekstacties (OCR)");
        connect(moreMenu->addAction("Gevoelige tekst afdekken"), &QAction::triggered, this, &SnippingToolApp::coverSensitiveText);
        connect(moreMenu->addAction("QR-code of streepjescode lezen"), &QAction::triggered, this, &SnippingToolApp::readCode);
        connect(moreMenu->addAction("Delen via e-mail"), &QAction::triggered, this, &SnippingToolApp::shareSnip);
        moreMenu->addSeparator();
        const auto choice = [this, moreMenu](const QString &text, const QString &key, bool standard) {
            QAction *a = moreMenu->addAction(text);
            a->setCheckable(true);
            a->setChecked(QSettings("Arento", "ArentoOS").value(key, standard).toBool());
            connect(a, &QAction::toggled, this, [key](bool on) { QSettings("Arento", "ArentoOS").setValue(key, on); });
        };
        choice("Rand om het knipsel", "snip/border", false);
        choice("Knipsels automatisch opslaan", "snip/autoSave", true);
        moreMenu->addSeparator();
        connect(moreMenu->addAction("Schermopname inkorten…"), &QAction::triggered, this, [this] {
            const QString start = m_recPath.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) : m_recPath;
            const QString path = QFileDialog::getOpenFileName(this, "Schermopname inkorten", start, "Video's (*.mp4 *.mkv *.webm *.mov)");
            if (!path.isEmpty())
                AppConnect::trimVideo(path, this, [status = QPointer<QLabel>(m_status)](const QString &text) {
                    if (status)
                        status->setText(text);
                });
        });
        connect(aSave, &QAction::triggered, this, [this] {
            if (QToolButton *b = m_editBar->findChild<QToolButton *>("snipSave")) b->click();
        });
        connect(aCopy, &QAction::triggered, this, [this] {
            if (QToolButton *b = m_editBar->findChild<QToolButton *>("snipCopy")) b->click();
        });
        connect(aOcr, &QAction::triggered, this, [this] {
            if (QToolButton *b = m_editBar->findChild<QToolButton *>("snipOcr")) b->click();
        });
        more->setMenu(moreMenu);
    }

    // Annotation bar (shown once a snip is loaded): pens + copy/save/OCR
    m_editBar = new QWidget(this);
    m_editBar->setObjectName("snipEditBar");
    m_editBar->setFixedHeight(44);
    auto *el = new QHBoxLayout(m_editBar);
    el->setContentsMargins(12, 4, 12, 4);
    el->setSpacing(4);
    auto mkPen = [this](const QString &name, const QString &glyph, const QColor &ink, const QString &tip) {
        auto *b = new QToolButton(m_editBar);
        b->setObjectName(name);
        b->setAutoRaise(true);
        b->setCheckable(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setFixedSize(36, 32);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        const QIcon ic = FluentFont::icon(glyph, 18, ink);
        if (ic.isNull()) {
            b->setText(tip.left(1));
        } else {
            b->setIcon(ic);
            b->setIconSize(QSize(18, 18));
        }
        return b;
    };
    auto *penRed = mkPen("snipPenRed", "edit", QColor("#e81123"), "Balpen (rood)");
    auto *penBlue = mkPen("snipPenBlue", "edit", QColor("#0067c0"), "Balpen (blauw)");
    auto *hlYellow = mkPen("snipHighlighter", "brush", QColor("#e3b300"), "Markeerstift");
    auto *penGroup = new QButtonGroup(m_editBar);
    penGroup->setExclusive(true);
    for (QToolButton *b : {penRed, penBlue, hlYellow}) {
        penGroup->addButton(b);
        el->addWidget(b);
    }
    penRed->setChecked(true);
    auto *shapeBtn = mkPen("snipShapes", "shapes", QColor("#7a7a7a"), "Vormen");
    shapeBtn->setText(QString());
    tagDrawn(shapeBtn, "shapes", 18);
    shapeBtn->setPopupMode(QToolButton::InstantPopup);
    penGroup->addButton(shapeBtn);
    auto *shapeMenu = new QMenu(shapeBtn);
    const QList<QPair<QString, AnnotateCanvas::Tool>> shapes{{"Lijn", AnnotateCanvas::Line}, {"Pijl", AnnotateCanvas::Arrow},
                                                            {"Rechthoek", AnnotateCanvas::Rect}, {"Ovaal", AnnotateCanvas::Ellipse}};
    for (const auto &shape : shapes) {
        connect(shapeMenu->addAction(shape.first), &QAction::triggered, this, [this, shapeBtn, shape] {
            shapeBtn->setChecked(true);
            m_canvas->setTool(shape.second);
            m_status->setText("Teken: " + shape.first);
        });
    }
    shapeBtn->setMenu(shapeMenu);
    auto *cropBtn = mkPen("snipCrop", "crop", QColor("#7a7a7a"), "Bijsnijden");
    cropBtn->setText(QString());
    tagDrawn(cropBtn, "snip_rect", 18);
    penGroup->addButton(cropBtn);
    el->addWidget(shapeBtn);
    el->addWidget(cropBtn);
    auto *undoBtn = makeIconButton(m_editBar, "snipUndo", "undo", "↶", "Ongedaan maken (Ctrl+Z)", 18);
    auto *redoBtn = makeIconButton(m_editBar, "snipRedo", "redo", "↷", "Opnieuw (Ctrl+Y)", 18);
    for (QToolButton *b : {undoBtn, redoBtn}) {
        b->setFixedSize(36, 32);
        b->setEnabled(false);
        el->addWidget(b);
    }
    el->addStretch();
    auto *ocrBtn = makeIconButton(m_editBar, "snipOcr", "document", "Tekst", "Tekstacties (OCR)", 18);
    auto *copyBtn = makeIconButton(m_editBar, "snipCopy", "copy", "Kopiëren", "Kopiëren (Ctrl+C)", 18);
    auto *saveBtn = new QToolButton(m_editBar);
    saveBtn->setObjectName("snipSave");
    saveBtn->setAutoRaise(true);
    saveBtn->setFocusPolicy(Qt::NoFocus);
    saveBtn->setToolTip("Opslaan als (Ctrl+S)");
    saveBtn->setAccessibleName("Opslaan als");
    tagDrawn(saveBtn, "save", 18);
    for (QToolButton *b : {ocrBtn, copyBtn, saveBtn}) {
        b->setFixedSize(36, 32);
        el->addWidget(b);
    }
    m_editBar->hide();

    m_canvas = new AnnotateCanvas(this);
    m_status = new QLabel("", this);
    m_status->setObjectName("snipStatus");
    m_canvas->onChanged = [this, undoBtn, redoBtn] {
        undoBtn->setEnabled(m_canvas->canStep(true));
        redoBtn->setEnabled(m_canvas->canStep(false));
    };
    connect(undoBtn, &QToolButton::clicked, this, [this] { m_canvas->step(true); });
    connect(redoBtn, &QToolButton::clicked, this, [this] { m_canvas->step(false); });
    connect(cropBtn, &QToolButton::clicked, this, [this] {
        m_canvas->setTool(AnnotateCanvas::Crop);
        m_status->setText("Sleep over het deel dat je wilt houden.");
    });
    const std::pair<QKeySequence, QToolButton *> steps[] = {{QKeySequence(Qt::CTRL | Qt::Key_Z), undoBtn}, {QKeySequence(Qt::CTRL | Qt::Key_Y), redoBtn}};
    for (const auto &key : steps) {
        auto *sc = new QShortcut(key.first, this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, key.second, &QToolButton::click);
    }

    vl->addWidget(bar);
    vl->addWidget(m_editBar);
    vl->addWidget(m_canvas, 1);
    vl->addWidget(m_status);

    connect(penRed, &QToolButton::clicked, this, [this] { m_canvas->setPenStyle(QColor("#e81123"), 4); m_status->setText("Rode balpen actief"); });
    connect(penBlue, &QToolButton::clicked, this, [this] { m_canvas->setPenStyle(QColor("#0067c0"), 4); m_status->setText("Blauwe balpen actief"); });
    connect(hlYellow, &QToolButton::clicked, this, [this] { m_canvas->setPenStyle(QColor(250, 204, 21, 110), 18); m_status->setText("Markeerstift actief"); });

    connect(copyBtn, &QToolButton::clicked, this, [this] {
        if (!m_canvas->image().isNull()) {
            QApplication::clipboard()->setImage(finishedImage());
            m_status->setText("Knipsel gekopieerd naar klembord.");
        }
    });
    connect(saveBtn, &QToolButton::clicked, this, [this] {
        if (m_canvas->image().isNull()) return;
        const QString defDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        QDir().mkpath(defDir);
        const QString defFile = QDir(defDir).filePath("Knipsel_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".png");
        const QString path = QFileDialog::getSaveFileName(this, "Knipsel opslaan", defFile, "PNG-afbeelding (*.png)");
        if (!path.isEmpty() && finishedImage().save(path))
            m_status->setText("Opgeslagen: " + path);
    });
    // Ctrl+C / Ctrl+S as promised by the tooltips; scoped to this app so they do not
    // take over copy/save in other shell windows.
    setFocusPolicy(Qt::StrongFocus);
    m_canvas->setFocusPolicy(Qt::ClickFocus);
    auto *copySc = new QShortcut(QKeySequence::Copy, this);
    copySc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copySc, &QShortcut::activated, copyBtn, &QToolButton::click);
    auto *saveSc = new QShortcut(QKeySequence::Save, this);
    saveSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(saveSc, &QShortcut::activated, saveBtn, &QToolButton::click);

    connect(ocrBtn, &QToolButton::clicked, this, [this, ocrBtn] {
        if (m_canvas->image().isNull()) return;
        if (QStandardPaths::findExecutable("tesseract").isEmpty()) {
            m_status->setText("Installeer 'tesseract-ocr' voor automatische tekstherkenning.");
            return;
        }
        m_status->setText("Tekst herkennen...");
        ocrBtn->setEnabled(false);
        // Whatever is copied while tesseract runs must stay on the clipboard
        auto clipboardChanged = std::make_shared<bool>(false);
        auto *watch = new QObject(this);
        connect(QApplication::clipboard(), &QClipboard::dataChanged, watch,
                [clipboardChanged] { *clipboardChanged = true; });
        recognizeText(m_canvas->image(), this, [this, ocrBtn, watch, clipboardChanged](bool ok, const QString &txt) {
            delete watch;
            ocrBtn->setEnabled(true);
            if (!ok) {
                m_status->setText("Tekstherkenning mislukt of duurde te lang.");
                return;
            }
            if (txt.isEmpty()) {
                m_status->setText("Geen tekst herkend.");
            } else if (*clipboardChanged) {
                m_status->setText("Tekst herkend, maar het klembord is intussen gewijzigd. Klik nogmaals op Tekst om te kopiëren.");
            } else {
                QApplication::clipboard()->setText(txt);
                m_status->setText("Tekst herkend en gekopieerd naar klembord!");
            }
        });
    });

    setSnipMode(0);
    if (!initialSnip.isNull())
        setSnip(initialSnip);
    setDarkTheme(false);
}

QImage SnippingToolApp::finishedImage() const
{
    const bool border = QSettings("Arento", "ArentoOS").value("snip/border", false).toBool();
    return border ? AppTools::withBorder(m_canvas->image(), QColor("#1a1a1a"), 2) : m_canvas->image();
}

void SnippingToolApp::readCode()
{
    if (m_canvas->image().isNull())
        return;
    auto tmpDir = std::make_shared<QTemporaryDir>(); // lives until zbarimg is done
    const QString file = tmpDir->filePath("code.png");
    if (QStandardPaths::findExecutable("zbarimg").isEmpty() || !tmpDir->isValid() || !m_canvas->image().save(file)) {
        m_status->setText("Installeer 'zbar-tools' om codes te lezen.");
        return;
    }
    QStringList command = ProApps3::buildQrScanCommand(file);
    const QString program = command.takeFirst();
    AsyncProc::run(program, command, this, [this, tmpDir](int, const QString &out, const QString &) {
        const QString text = out.trimmed();
        if (text.isEmpty()) {
            m_status->setText("Geen code gevonden in dit knipsel.");
            return;
        }
        QApplication::clipboard()->setText(text);
        m_status->setText("Code gelezen en gekopieerd: " + text.left(120));
    }, 10000);
}

void SnippingToolApp::shareSnip()
{
    if (m_canvas->image().isNull())
        return;
    // The mail program reads the file later, so it stays in the cache folder
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/delen";
    QDir().mkpath(dir);
    AppTools::removeOldFiles(dir);
    const QString file = uniqueSnipPath(dir, QDateTime::currentDateTime());
    if (saveSnipPng(QPixmap::fromImage(finishedImage()), file) && QProcess::startDetached("xdg-email", {"--attach", file}))
        m_status->setText("Je e-mailprogramma wordt geopend met het knipsel.");
    else
        m_status->setText("Er is geen e-mailprogramma gevonden.");
}

void SnippingToolApp::coverSensitiveText()
{
    const QImage image = m_canvas->image();
    if (image.isNull())
        return;
    auto tmpDir = std::make_shared<QTemporaryDir>();
    const QString file = tmpDir->filePath("ocr.png");
    if (QStandardPaths::findExecutable("tesseract").isEmpty() || !tmpDir->isValid() || !image.save(file)) {
        m_status->setText("Installeer 'tesseract-ocr' voor automatische tekstherkenning.");
        return;
    }
    m_status->setText("Zoeken naar e-mailadressen, telefoon- en rekeningnummers...");
    AsyncProc::run("tesseract", {file, "stdout", "tsv"}, this, [this, tmpDir, size = image.size()](int code, const QString &tsv, const QString &) {
        if (code != 0 || m_canvas->image().size() != size) { // another snip meanwhile
            m_status->setText("Er is niets afgedekt: tekstherkenning is mislukt.");
            return;
        }
        const QList<QRect> found = AppConnect::sensitiveRects(tsv);
        if (!found.isEmpty())
            m_canvas->editImage(ProApps2::applyRedactionBars(m_canvas->image(), found));
        m_status->setText(found.isEmpty() ? QString("Geen gevoelige tekst gevonden. Kijk het zelf ook na.")
                                          : QString("%1 stukken tekst afgedekt. Kijk zelf na of er niets is gemist.").arg(found.size()));
    }, 15000);
}

void SnippingToolApp::recognizeText(const QImage &image, QObject *context,
                                    const std::function<void(bool ok, const QString &text)> &done)
{
    // The folder lives until tesseract is done (the lambda keeps it)
    auto tmpDir = std::make_shared<QTemporaryDir>();
    const QString file = tmpDir->filePath("ocr.png");
    if (!tmpDir->isValid() || !image.save(file)) {
        done(false, QString());
        return;
    }
    AsyncProc::run("tesseract", {file, "stdout"}, context,
                   [tmpDir, done](int code, const QString &text, const QString &) { done(code == 0, text); }, 8000);
}

SnippingToolApp::~SnippingToolApp()
{
    if (m_recProc) {
        m_recProc->disconnect(this);
        stopRecorderDetached(m_recProc, stopSignalFor(m_recProc), 5000);
        m_recProc = nullptr;
    }
}

void SnippingToolApp::startNew()
{
    // While a recording runs the button reads "Stoppen": always stop it, whatever
    // photo/video mode is selected now.
    if (m_recProc || (m_videoBtn && m_videoBtn->isChecked())) {
        toggleScreenRecording();
        return;
    }
    const bool fullScreen = m_snipMode == kSnipModeFull;
    const int delay = m_delayCombo ? m_delayCombo->currentData().toInt() : 0;
    if (delay > 0) {
        m_status->setText(QString("Knipsel wordt over %1 seconden gemaakt...").arg(delay));
        m_pendingFullScreen = fullScreen;
        m_delayTimer->start(delay * 1000);
        return;
    }
    m_delayTimer->stop();
    requestSnip(fullScreen);
}

QWidget *SnippingToolApp::snipHostWindow()
{
    // In the shell the hosting WinWindow (a child of the desktop), in its own process the
    // top-level frame; never the shell's desktop itself
    for (QWidget *p = this; p; p = p->parentWidget()) {
        if (p->inherits("WinWindow"))
            return p;
    }
    return isWindow() ? this : nullptr;
}

void SnippingToolApp::requestSnip(bool fullScreen)
{
    if (m_snipPending)
        return; // one capture at a time
    m_snipPending = true;
    // Like Windows: the Knipprogramma itself is not in the screenshot
    QWidget *host = snipHostWindow();
    if (host && host->isVisible()) {
        m_hiddenHost = host;
        host->hide();
    }
    m_snipWatchdog->start();
    emit newSnipRequested(fullScreen);
}

void SnippingToolApp::snipRequestFinished(bool captured, const QString &error)
{
    if (!m_snipPending)
        return;
    m_snipPending = false;
    m_snipWatchdog->stop();
    if (QWidget *host = m_hiddenHost.data()) {
        host->show();
        host->raise();
    }
    m_hiddenHost.clear();
    if (!error.isEmpty())
        m_status->setText(error);
    else if (!captured)
        m_status->setText(QStringLiteral("Knipsel geannuleerd."));
    else
        m_status->setText(QStringLiteral("Knipsel gemaakt en geopend."));
}

QString SnippingToolApp::uniqueSnipPath(const QString &dir, const QDateTime &when)
{
    const QString base = QDir(dir).filePath(QStringLiteral("Knipsel-") + when.toString(QStringLiteral("yyyyMMdd-HHmmss")));
    QString path = base + QStringLiteral(".png");
    for (int n = 2; QFileInfo::exists(path); ++n)
        path = base + QStringLiteral("-%1.png").arg(n);
    return path;
}

bool SnippingToolApp::saveSnipPng(const QPixmap &snip, const QString &path)
{
    if (snip.isNull() || path.isEmpty())
        return false;
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    if (!snip.save(&out, "PNG")) {
        out.cancelWriting();
        return false;
    }
    return out.commit();
}

void SnippingToolApp::toggleScreenRecording()
{
    if (m_recProc) {
        QProcess *proc = m_recProc;
        m_recProc = nullptr;
        proc->disconnect(this);
        const QString recPath = m_recPath;
        auto report = [this, recPath](bool ok) {
            // A newer recording owns the status line; an older one only reports by toast
            const bool current = !m_recProc && m_recPath == recPath;
            if (ok) {
                if (current)
                    m_status->setText("Schermopname opgeslagen: " + recPath);
                emit toastRequested("Knipprogramma", "Schermopname opgeslagen in Video's.");
            } else if (current) {
                m_status->setText("Schermopname afgebroken of mislukt.");
            } else {
                emit toastRequested("Knipprogramma", "Een eerdere schermopname is mislukt.");
            }
        };
        if (proc->state() == QProcess::NotRunning) {
            const bool ok = proc->exitStatus() == QProcess::NormalExit
                            && proc->exitCode() == 0 && QFileInfo(recPath).size() > 0;
            proc->deleteLater();
            updateNewButton();
            report(ok);
            return;
        }
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [recPath, report](int code, QProcess::ExitStatus st) {
            report(st == QProcess::NormalExit && code == 0 && QFileInfo(recPath).size() > 0);
        });
        connect(proc, &QProcess::errorOccurred, this, [report](QProcess::ProcessError err) {
            if (err == QProcess::FailedToStart)
                report(false);
        });
        updateNewButton();
        // Set first: a recorder that failed to start can report that while it is being stopped
        m_status->setText("Schermopname wordt afgerond: " + recPath);
        // No waiting here: the recorder gets 5 s to finish the file
        stopRecorderDetached(proc, stopSignalFor(proc), 5000);
        return;
    }
    // A photo snip already handed to the shell must not be grabbed while the video runs
    if (m_snipPending) {
        m_status->setText(QStringLiteral("Wacht tot het knipsel klaar is en start dan de video-opname."));
        return;
    }
    const bool isWayland = !qEnvironmentVariable("WAYLAND_DISPLAY").isEmpty();
    const bool hasWfRec = !QStandardPaths::findExecutable("wf-recorder").isEmpty();
    const bool hasFfmpeg = !QStandardPaths::findExecutable("ffmpeg").isEmpty();
    if (!(isWayland && hasWfRec) && !hasFfmpeg) {
        m_status->setText(isWayland ? "Installeer wf-recorder of ffmpeg voor schermopnames."
                                    : "Installeer ffmpeg voor schermopnames.");
        return;
    }
    // A pending delayed photo snip must not open the selection overlay during the video
    m_delayTimer->stop();
    const QString vdir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    QDir().mkpath(vdir);
    // A previous recording may still be finishing: never reuse its file
    const QString stem = QDir(vdir).filePath("Opname_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
    QString path = stem + ".mp4";
    for (int n = 2; QFileInfo::exists(path) || path == m_recPath; ++n)
        path = stem + QString("-%1.mp4").arg(n);
    m_recPath = path;
    m_recProc = new QProcess(this);
    QProcess *proc = m_recProc;
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart || m_recProc != proc) return;
        m_recProc = nullptr;
        proc->deleteLater();
        updateNewButton();
        m_status->setText("Schermopname kon niet worden gestart.");
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int code, QProcess::ExitStatus st) {
        if (m_recProc != proc) return;
        m_recProc = nullptr;
        proc->deleteLater();
        updateNewButton();
        m_status->setText((st == QProcess::NormalExit && code == 0)
            ? ("Schermopname opgeslagen: " + m_recPath)
            : QString("Schermopname onverwacht gestopt (foutcode %1).").arg(code));
    });
    QScreen *scr = QGuiApplication::primaryScreen();
    if (isWayland && hasWfRec) {
        QStringList wfArgs;
        if (scr && !scr->name().isEmpty())
            wfArgs << "-o" << scr->name();
        wfArgs << "-f" << m_recPath;
        m_recProc->start("wf-recorder", wfArgs);
    } else {
        const QString disp = qEnvironmentVariable("DISPLAY", ":0.0");
        const QRect sg = scr ? scr->geometry() : QRect(0, 0, 1920, 1080);
        const qreal dpr = scr ? qMax<qreal>(1.0, scr->devicePixelRatio()) : 1.0;
        const QString sz = QString("%1x%2").arg(qRound(sg.width() * dpr)).arg(qRound(sg.height() * dpr));
        const QString dispIn = QString("%1+%2,%3").arg(disp).arg(sg.x()).arg(sg.y());
        m_recProc->start("ffmpeg", {"-y", "-f", "x11grab", "-video_size", sz, "-framerate", "30",
                                    "-i", dispIn, "-pix_fmt", "yuv420p", m_recPath});
    }
    updateNewButton();
    m_status->setText("Schermopname bezig...");
}

void SnippingToolApp::setSnipMode(int mode)
{
    m_snipMode = qBound(0, mode, kSnipModeCount - 1);
    if (!m_modeBtn)
        return;
    const QString label = QString::fromUtf8(kSnipModes[m_snipMode].label);
    m_modeBtn->setToolTip("Knipselmodus: " + label);
    m_modeBtn->setAccessibleName("Knipselmodus: " + label);
    tagDrawn(m_modeBtn, QString::fromLatin1(kSnipModes[m_snipMode].icon), 18);
    m_modeBtn->setIcon(drawnIcon(QString::fromLatin1(kSnipModes[m_snipMode].icon), 18, themeInk(m_dark)));
}

void SnippingToolApp::updateNewButton()
{
    if (!m_newBtn)
        return;
    const bool recording = m_recProc != nullptr;
    const QIcon add = FluentFont::icon(QStringLiteral("add"), 16, m_dark ? QColor("#000000") : QColor("#ffffff"));
    m_newBtn->setIcon(recording ? QIcon() : add);
    m_newBtn->setIconSize(QSize(16, 16));
    if (recording)
        m_newBtn->setText("Stoppen");
    else
        m_newBtn->setText(add.isNull() ? QStringLiteral("+ Nieuw") : QStringLiteral("Nieuw"));
}

void SnippingToolApp::setSnip(const QPixmap &pm)
{
    m_canvas->setImage(pm);
    m_editBar->setVisible(!pm.isNull());
    if (!pm.isNull()) {
        QApplication::clipboard()->setPixmap(pm);
        m_status->setText(QString("Knipsel (%1 × %2 px) gekopieerd naar klembord.").arg(pm.width()).arg(pm.height()));
    }
}

void SnippingToolApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    const QString bg = dark ? QStringLiteral("#202020") : QStringLiteral("#f3f3f3");
    const QString bar = dark ? QStringLiteral("#2b2b2b") : QStringLiteral("#fbfbfb");
    const QString text = dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a");
    const QString line = dark ? QStringLiteral("#3a3a3a") : QStringLiteral("#e5e5e5");
    const QString hover = dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)");
    const QString checked = dark ? QStringLiteral("rgba(255,255,255,24)") : QStringLiteral("rgba(0,0,0,16)");
    const QString accent = dark ? QStringLiteral("#60cdff") : QStringLiteral("#0067c0");
    const QString accentHover = dark ? QStringLiteral("#5ab9e8") : QStringLiteral("#1975c5");
    const QString accentText = dark ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
    const QString control = dark ? QStringLiteral("#2d2d2d") : QStringLiteral("#ffffff");
    const QString dim = dark ? QStringLiteral("#c5c5c5") : QStringLiteral("#5f5f5f");
    setStyleSheet(QStringLiteral(
                      "SnippingToolApp { background: %1; color: %3; }"
                      "QWidget#snipBar, QWidget#snipEditBar { background: %2; border-bottom: 1px solid %4; }"
                      "QPushButton#primaryBtn { background: %7; color: %9; border: none; border-radius: 4px;"
                      " padding: 0px 14px; font-size: 13px; font-weight: 600; }"
                      "QPushButton#primaryBtn:hover { background: %8; }"
                      "QToolButton { background: transparent; color: %3; border: none; border-radius: 4px; padding: 4px; }"
                      "QToolButton:hover { background: %5; }"
                      "QToolButton:checked { background: %6; }"
                      "QToolButton::menu-indicator { image: none; width: 0px; }"
                      "QWidget#snipSegment { background: %5; border-radius: 6px; }"
                      "QComboBox#snipDelay { background: transparent; color: %3; border: none; border-radius: 4px;"
                      " padding: 4px 8px; min-height: 24px; font-size: 13px; }"
                      "QComboBox#snipDelay:hover { background: %5; }"
                      "QComboBox#snipDelay QAbstractItemView { background: %10; color: %3; border: 1px solid %4;"
                      " selection-background-color: %6; selection-color: %3; }"
                      "QLabel#snipStatus { color: %11; background: %1; padding: 6px 14px; font-size: 11px; }")
                      .arg(bg, bar, text, line, hover, checked, accent, accentHover, accentText)
                      .arg(control, dim)
                  + fluentMenuStyle(dark));
    if (m_canvas)
        m_canvas->setDark(dark);
    FluentFont::retint(this, dark);
    retintDrawn(this, dark);
    if (m_modeBtn && m_modeBtn->menu()) {
        for (QAction *a : m_modeBtn->menu()->actions()) {
            const int i = qBound(0, a->data().toInt(), kSnipModeCount - 1);
            a->setIcon(drawnIcon(QString::fromLatin1(kSnipModes[i].icon), 16, themeInk(dark)));
        }
    }
    updateNewButton();
}

// ============================================================================
// 3. NotepadAppV2 (Windows 11 Notepad: tabs in the title bar, menu bar,
//    borderless editor, status bar + Auto-Save session + Find/Replace + MD)
// ============================================================================
namespace {

// Tab close button like Windows 11 Notepad: a small grey "x", or a dot for a
// document with unsaved changes until the pointer hovers it.
class NotepadTabCloseButton : public QToolButton
{
public:
    explicit NotepadTabCloseButton(QWidget *parent = nullptr)
        : QToolButton(parent)
    {
        setObjectName(QStringLiteral("npTabClose"));
        setFixedSize(20, 20);
        setFocusPolicy(Qt::NoFocus);
        setAutoRaise(true);
        setToolTip(QStringLiteral("Tabblad sluiten (Ctrl+W)"));
        setAccessibleName(QStringLiteral("Tabblad sluiten"));
        refresh();
    }

    void setModified(bool modified)
    {
        m_modified = modified;
        setProperty("modified", modified);
        refresh();
    }

protected:
    void enterEvent(QEnterEvent *e) override
    {
        m_hovered = true;
        refresh();
        QToolButton::enterEvent(e);
    }

    void leaveEvent(QEvent *e) override
    {
        m_hovered = false;
        refresh();
        QToolButton::leaveEvent(e);
    }

private:
    void refresh()
    {
        setText((m_modified && !m_hovered) ? QStringLiteral("●") : QStringLiteral("✕"));
    }

    bool m_modified = false;
    bool m_hovered = false;
};

QString notepadTabStripStyle(bool dark, bool inTitleBar)
{
    const QString stripBg = inTitleBar ? QStringLiteral("transparent") : (dark ? QStringLiteral("#202020") : QStringLiteral("#f3f3f3"));
    const QString text = dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a");
    const QString dim = dark ? QStringLiteral("#c5c5c5") : QStringLiteral("#5f5f5f");
    const QString selected = dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#fbfbfb");
    const QString hover = dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)");
    const QString press = dark ? QStringLiteral("rgba(255,255,255,24)") : QStringLiteral("rgba(0,0,0,16)");
    return QStringLiteral(
               "QWidget#npTabStrip { background: %1; }"
               "QTabBar#npTabBar { background: transparent; border: none; }"
               "QTabBar#npTabBar::tab { background: transparent; color: %2; border: none;"
               " border-top-left-radius: 8px; border-top-right-radius: 8px;"
               " padding: 0px 6px 0px 12px; margin-right: 2px; height: 34px; min-width: 110px; font-size: 12px; }"
               "QTabBar#npTabBar::tab:selected { background: %4; }"
               "QTabBar#npTabBar::tab:hover:!selected { background: %5; }"
               "QToolButton#npTabClose { background: transparent; border: none; border-radius: 4px;"
               " color: %3; font-size: 10px; padding: 0px; }"
               "QToolButton#npTabClose:hover { background: %5; color: %2; }"
               "QToolButton#npTabClose:pressed { background: %6; }"
               "QToolButton#npNewTab { background: transparent; border: none; border-radius: 4px; color: %2; font-size: 16px; }"
               "QToolButton#npNewTab:hover { background: %5; }"
               "QToolButton#npNewTab:pressed { background: %6; }")
        .arg(stripBg, text, dim, selected, hover, press);
}

} // namespace

NotepadAppV2::UnsavedAnswer NotepadAppV2::s_unsavedAnswer = NotepadAppV2::UnsavedAnswer::Ask;

void NotepadAppV2::setUnsavedAnswerForTests(UnsavedAnswer answer)
{
    s_unsavedAnswer = answer;
}

NotepadAppV2::NotepadAppV2(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Kladblok");
    resize(820, 560);

    // Windows 11 Notepad uses Consolas 11; keep a generic monospace font elsewhere.
    if (QFontDatabase::families().contains(QStringLiteral("Consolas"))) {
        m_baseFont = QFont(QStringLiteral("Consolas"), 11);
    } else {
        m_baseFont = QFont(QStringLiteral("monospace"));
        m_baseFont.setStyleHint(QFont::Monospace);
        m_baseFont.setPointSize(10);
    }

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    // Tab strip: moves into the WinWindow title bar when hosted in one (see showEvent)
    m_tabStrip = new QWidget(this);
    m_tabStrip->setObjectName("npTabStrip");
    m_tabStrip->setMinimumHeight(40);
    auto *tl = new QHBoxLayout(m_tabStrip.data());
    tl->setContentsMargins(8, 0, 8, 0);
    tl->setSpacing(4);
    m_tabBar = new QTabBar(m_tabStrip.data());
    m_tabBar->setObjectName("npTabBar");
    m_tabBar->setDrawBase(false);
    m_tabBar->setExpanding(false);
    m_tabBar->setMovable(true);
    m_tabBar->setDocumentMode(true);
    m_tabBar->setElideMode(Qt::ElideRight);
    m_tabBar->setUsesScrollButtons(true);
    m_tabBar->setFocusPolicy(Qt::NoFocus);
    auto *newTabBtn = new QToolButton(m_tabStrip.data());
    newTabBtn->setObjectName("npNewTab");
    newTabBtn->setFixedSize(32, 32);
    newTabBtn->setFocusPolicy(Qt::NoFocus);
    newTabBtn->setToolTip("Nieuw tabblad (Ctrl+T)");
    newTabBtn->setAccessibleName("Nieuw tabblad");
    if (!FluentFont::tag(newTabBtn, QStringLiteral("add"), 14))
        newTabBtn->setText("+");
    tl->addWidget(m_tabBar.data(), 0, Qt::AlignBottom);
    tl->addWidget(newTabBtn, 0, Qt::AlignVCenter);
    tl->addStretch(1);
    connect(newTabBtn, &QToolButton::clicked, this, [this] { addNewTab(); });
    connect(m_tabBar.data(), &QTabBar::currentChanged, this, [this](int idx) {
        if (QWidget *page = pageAt(idx))
            m_pages->setCurrentWidget(page);
        updateStatusBar();
    });
    // Keep the page stack in tab order: saveSession() falls back to it once the tab bar is gone
    connect(m_tabBar.data(), &QTabBar::tabMoved, this, [this](int, int) { syncPageOrder(); });

    // Classic menu bar (Bestand / Bewerken / Weergeven) with the gear at the far right
    buildMenuBar();

    // Inline Find & Replace bar
    m_findBar = new QWidget(this);
    m_findBar->setObjectName("npFindBar");
    auto *fl = new QHBoxLayout(m_findBar);
    fl->setContentsMargins(10, 6, 10, 6);
    fl->setSpacing(6);
    m_findEdit = new QLineEdit(m_findBar);
    m_findEdit->setPlaceholderText("Zoeken");
    m_replaceEdit = new QLineEdit(m_findBar);
    m_replaceEdit->setPlaceholderText("Vervangen door");
    auto *btnPrev = new QPushButton("Vorige", m_findBar);
    auto *btnNext = new QPushButton("Volgende", m_findBar);
    auto *btnRep = new QPushButton("Alles vervangen", m_findBar);
    btnRep->setObjectName("npReplaceAll");
    auto *btnCloseFind = new QPushButton("✕", m_findBar);
    btnCloseFind->setFixedSize(26, 26);
    btnCloseFind->setToolTip("Sluiten");
    fl->addWidget(m_findEdit, 1);
    fl->addWidget(m_replaceEdit, 1);
    fl->addWidget(btnPrev);
    fl->addWidget(btnNext);
    fl->addWidget(btnRep);
    m_findCase = new QCheckBox("Aa", m_findBar);
    m_findCase->setToolTip("Hoofdlettergevoelig");
    m_findCase->setAccessibleName("Hoofdlettergevoelig");
    m_findRegex = new QCheckBox(".*", m_findBar);
    m_findRegex->setToolTip("Reguliere expressies gebruiken");
    m_findRegex->setAccessibleName("Reguliere expressies gebruiken");
    fl->addWidget(m_findCase);
    fl->addWidget(m_findRegex);
    fl->addWidget(btnCloseFind);
    m_findBar->hide();

    m_pages = new QStackedWidget(this);
    m_pages->setObjectName("npPages");

    // Status bar: "Rg 1, Kol 1 | 0 tekens" left, "100% | Unix (LF) | UTF-8" right
    m_statusBar = new QWidget(this);
    m_statusBar->setObjectName("npStatusBar");
    m_statusBar->setFixedHeight(28);
    auto *sl = new QHBoxLayout(m_statusBar);
    sl->setContentsMargins(14, 0, 14, 0);
    sl->setSpacing(12);
    auto mkStatusLabel = [this](const QString &name, const QString &text) {
        auto *l = new QLabel(text, m_statusBar);
        l->setObjectName(name);
        return l;
    };
    auto mkStatusSep = [this] {
        auto *s = new QWidget(m_statusBar);
        s->setObjectName("npStatusSep");
        s->setFixedSize(1, 16);
        return s;
    };
    m_posLabel = mkStatusLabel("npPos", "Rg 1, Kol 1");
    m_countLabel = mkStatusLabel("npCount", "0 tekens");
    m_zoomLabel = mkStatusLabel("npZoom", "100%");
    m_eolLabel = mkStatusLabel("npEol", "Unix (LF)");
    m_encLabel = mkStatusLabel("npEncoding", "UTF-8");
    sl->addWidget(m_posLabel);
    sl->addWidget(mkStatusSep());
    sl->addWidget(m_countLabel);
    sl->addStretch(1);
    sl->addWidget(m_zoomLabel);
    sl->addWidget(mkStatusSep());
    sl->addWidget(m_eolLabel);
    sl->addWidget(mkStatusSep());
    sl->addWidget(m_encLabel);

    vl->addWidget(m_tabStrip.data());
    vl->addWidget(m_menuBar);
    vl->addWidget(m_findBar);
    vl->addWidget(m_pages, 1);
    vl->addWidget(m_statusBar);

    connect(btnCloseFind, &QPushButton::clicked, m_findBar, &QWidget::hide);
    // Every match lights up while you type
    m_findBar->installEventFilter(this);
    connect(m_findEdit, &QLineEdit::textChanged, this, &NotepadAppV2::highlightMatches);
    connect(m_findCase, &QCheckBox::toggled, this, &NotepadAppV2::highlightMatches);
    connect(m_findRegex, &QCheckBox::toggled, this, &NotepadAppV2::highlightMatches);
    connect(m_pages, &QStackedWidget::currentChanged, this, &NotepadAppV2::highlightMatches);
    // Unsaved text survives a crash or a power cut
    m_autoSave = new QTimer(this);
    m_autoSave->setSingleShot(true);
    m_autoSave->setInterval(2000);
    connect(m_autoSave, &QTimer::timeout, this, &NotepadAppV2::saveSession);
    connect(btnNext, &QPushButton::clicked, this, [this] { findInCurrent(false); });
    connect(btnPrev, &QPushButton::clicked, this, [this] { findInCurrent(true); });
    connect(m_findEdit, &QLineEdit::returnPressed, this, [this] { findInCurrent(false); });
    connect(btnRep, &QPushButton::clicked, this, [this] {
        const QString needle = m_findEdit->text();
        if (needle.isEmpty()) return;
        if (QPlainTextEdit *ed = currentEditor()) {
            const QString before = ed->toPlainText();
            QString txt = before;
            const QRegularExpression expr = findExpression();
            if (!expr.isValid()) return;
            QString with = m_replaceEdit->text();
            if (!m_findRegex->isChecked())
                with.replace('\\', "\\\\"); // a backslash is only special with regular expressions
            txt.replace(expr, with);
            if (txt == before) return;
            // Through a cursor, as one edit: setPlainText() would wipe the undo history
            QTextCursor cur(ed->document());
            cur.beginEditBlock();
            cur.select(QTextCursor::Document);
            cur.insertText(txt);
            cur.endEditBlock();
        }
    });
    auto *scPreview = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), this);
    scPreview->setContext(Qt::WidgetWithChildrenShortcut);
    connect(scPreview, &QShortcut::activated, this, [this] { printCurrentTab(true); });

    loadSession();
    if (tabCount() == 0)
        addNewTab("Welkom.md", "# Kladblok\n\n- **Tabbladen** (`Ctrl+T` / `Ctrl+W`)\n- **Automatisch opslaan** van je sessie\n- **Zoeken & Vervangen** (`Ctrl+F` / `Ctrl+H`)\n- **Markdown-voorbeeld** (Weergeven > Markdown-voorbeeld)\n");
    setDarkTheme(false);
}

NotepadAppV2::~NotepadAppV2()
{
    saveSession();
}

void NotepadAppV2::buildMenuBar()
{
    m_menuBar = new QMenuBar(this);
    m_menuBar->setObjectName("npMenuBar");
    m_menuBar->setNativeMenuBar(false);

    // Shortcuts only fire inside this Notepad (several can be open in one shell window)
    auto mk = [this](QMenu *menu, const QString &text, const QKeySequence &keys) {
        QAction *a = menu->addAction(text);
        if (!keys.isEmpty()) {
            a->setShortcut(keys);
            a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
            this->addAction(a);
        }
        return a;
    };

    // Bestand
    QMenu *file = m_menuBar->addMenu("Bestand");
    file->setObjectName("npMenuBestand");
    QAction *newTab = mk(file, "Nieuw tabblad", QKeySequence(Qt::CTRL | Qt::Key_N));
    newTab->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_N), QKeySequence(Qt::CTRL | Qt::Key_T)});
    connect(newTab, &QAction::triggered, this, [this] { addNewTab(); });
    connect(mk(file, "Nieuw venster", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N)), &QAction::triggered, this, [this] {
        if (AppProcess::launch(QStringLiteral("notepad")))
            return;
        auto *w = new NotepadAppV2;
        w->setAttribute(Qt::WA_DeleteOnClose);
        w->setDarkTheme(m_dark);
        w->show();
    });
    connect(mk(file, "Openen…", QKeySequence(Qt::CTRL | Qt::Key_O)), &QAction::triggered, this, [this] {
        const QString p = QFileDialog::getOpenFileName(this, "Openen", QDir::homePath());
        if (!p.isEmpty()) openFile(p);
    });
    QMenu *recent = file->addMenu("Recent");
    recent->setObjectName("npMenuRecent");
    connect(file, &QMenu::aboutToShow, recent, [this, recent] {
        recent->clear();
        for (const QString &path : QSettings("Arento", "ArentoOS").value("notepad/recent").toStringList()) {
            QAction *a = recent->addAction(QFileInfo(path).fileName().replace('&', "&&"));
            a->setToolTip(path);
            connect(a, &QAction::triggered, this, [this, path] {
                if (QFileInfo::exists(path))
                    openFile(path);
                else
                    QMessageBox::information(this, "Kladblok", "Dit bestand bestaat niet meer:\n" + path);
            });
        }
        recent->setEnabled(!recent->isEmpty());
        if (recent->isEmpty())
            return;
        recent->addSeparator();
        connect(recent->addAction("Lijst wissen"), &QAction::triggered, this, [] { QSettings("Arento", "ArentoOS").remove("notepad/recent"); });
    });
    connect(mk(file, "Opslaan", QKeySequence(Qt::CTRL | Qt::Key_S)), &QAction::triggered, this, [this] { saveCurrentTab(false); });
    connect(mk(file, "Opslaan als…", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S)), &QAction::triggered, this, [this] { saveCurrentTab(true); });
    connect(mk(file, "Codering…", QKeySequence()), &QAction::triggered, this, [this] { chooseEncoding(); });
    connect(mk(file, "Alles opslaan", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_S)), &QAction::triggered, this, [this] { saveAllTabs(); });
    file->addSeparator();
    QAction *pageSetup = mk(file, "Pagina-instelling", QKeySequence());
    pageSetup->setEnabled(false); // no page setup dialog yet; the print dialog has the options
    connect(mk(file, "Afdrukken…", QKeySequence(Qt::CTRL | Qt::Key_P)), &QAction::triggered, this, [this] { printCurrentTab(false); });
    file->addSeparator();
    connect(mk(file, "Tabblad sluiten", QKeySequence(Qt::CTRL | Qt::Key_W)), &QAction::triggered, this, [this] {
        if (m_tabBar)
            closeTab(m_tabBar->currentIndex());
    });
    connect(mk(file, "Venster sluiten", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W)), &QAction::triggered, this, [this] { closeWindow(false); });
    connect(mk(file, "Afsluiten", QKeySequence()), &QAction::triggered, this, [this] { closeWindow(true); });

    // Bewerken
    QMenu *edit = m_menuBar->addMenu("Bewerken");
    edit->setObjectName("npMenuBewerken");
    connect(mk(edit, "Ongedaan maken", QKeySequence(Qt::CTRL | Qt::Key_Z)), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) ed->undo();
    });
    edit->addSeparator();
    connect(mk(edit, "Knippen", QKeySequence(Qt::CTRL | Qt::Key_X)), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) ed->cut();
    });
    connect(mk(edit, "Kopiëren", QKeySequence(Qt::CTRL | Qt::Key_C)), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) ed->copy();
    });
    connect(mk(edit, "Plakken", QKeySequence(Qt::CTRL | Qt::Key_V)), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) ed->paste();
    });
    connect(mk(edit, "Verwijderen", QKeySequence(QKeyCombination(Qt::Key_Delete))), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) {
            QTextCursor c = ed->textCursor();
            if (c.hasSelection())
                c.removeSelectedText();
            else
                c.deleteChar();
            ed->setTextCursor(c);
        }
    });
    edit->addSeparator();
    connect(mk(edit, "Zoeken", QKeySequence(Qt::CTRL | Qt::Key_F)), &QAction::triggered, this, [this] { showFindBar(false); });
    connect(mk(edit, "Zoeken op internet", QKeySequence(Qt::CTRL | Qt::Key_E)), &QAction::triggered, this, [this] {
        const QPlainTextEdit *ed = currentEditor();
        const QString text = ed ? ed->textCursor().selectedText().simplified().left(300) : QString();
        if (!text.isEmpty())
            QDesktopServices::openUrl(QUrl("https://duckduckgo.com/?q=" + QString::fromUtf8(QUrl::toPercentEncoding(text))));
    });
    connect(mk(edit, "Volgende zoeken", QKeySequence(QKeyCombination(Qt::Key_F3))), &QAction::triggered, this, [this] { findInCurrent(false); });
    connect(mk(edit, "Vorige zoeken", QKeySequence(Qt::SHIFT | Qt::Key_F3)), &QAction::triggered, this, [this] { findInCurrent(true); });
    connect(mk(edit, "Vervangen", QKeySequence(Qt::CTRL | Qt::Key_H)), &QAction::triggered, this, [this] { showFindBar(true); });
    connect(mk(edit, "Ga naar", QKeySequence(Qt::CTRL | Qt::Key_G)), &QAction::triggered, this, [this] { goToLine(); });
    edit->addSeparator();
    connect(mk(edit, "Alles selecteren", QKeySequence(Qt::CTRL | Qt::Key_A)), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) ed->selectAll();
    });
    connect(mk(edit, "Tijd/datum", QKeySequence(QKeyCombination(Qt::Key_F5))), &QAction::triggered, this, [this] { insertTimeDate(); });
    edit->addSeparator();
    QAction *fontAct = mk(edit, "Lettertype", QKeySequence());
    connect(fontAct, &QAction::triggered, this, [this] { chooseFont(); });

    // Weergeven
    QMenu *view = m_menuBar->addMenu("Weergeven");
    view->setObjectName("npMenuWeergeven");
    QMenu *zoom = view->addMenu("Zoomen");
    zoom->setObjectName("npMenuZoom");
    QAction *zoomIn = mk(zoom, "Inzoomen", QKeySequence(Qt::CTRL | Qt::Key_Plus));
    zoomIn->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Plus), QKeySequence(Qt::CTRL | Qt::Key_Equal)});
    connect(zoomIn, &QAction::triggered, this, [this] { setZoom(m_zoom + 10); });
    connect(mk(zoom, "Uitzoomen", QKeySequence(Qt::CTRL | Qt::Key_Minus)), &QAction::triggered, this, [this] { setZoom(m_zoom - 10); });
    connect(mk(zoom, "Standaardzoom herstellen", QKeySequence(Qt::CTRL | Qt::Key_0)), &QAction::triggered, this, [this] { setZoom(100); });
    QAction *statusAct = mk(view, "Statusbalk", QKeySequence());
    statusAct->setObjectName("npActStatusBar");
    statusAct->setCheckable(true);
    statusAct->setChecked(true);
    connect(statusAct, &QAction::toggled, this, [this](bool on) { m_statusBar->setVisible(on); });
    QAction *wrapAct = mk(view, "Automatische terugloop", QKeySequence());
    wrapAct->setObjectName("npActWordWrap");
    wrapAct->setCheckable(true);
    wrapAct->setChecked(m_wordWrap);
    connect(wrapAct, &QAction::toggled, this, [this](bool on) { setWordWrap(on); });
    QAction *mdAct = mk(view, "Markdown-voorbeeld", QKeySequence());
    mdAct->setObjectName("npActMarkdown");
    mdAct->setCheckable(true);
    connect(mdAct, &QAction::toggled, this, [this](bool on) {
        m_mdPreview = on;
        toggleMarkdownPreview();
    });

    // Gear "Instellingen" at the far right of the menu bar
    auto *gear = new QToolButton(m_menuBar);
    gear->setObjectName("npSettingsBtn");
    gear->setFixedSize(36, 30);
    gear->setFocusPolicy(Qt::NoFocus);
    gear->setToolTip("Instellingen");
    gear->setAccessibleName("Instellingen");
    gear->setPopupMode(QToolButton::InstantPopup);
    if (!FluentFont::tag(gear, QStringLiteral("settings"), 16))
        gear->setText("⚙");
    auto *gearMenu = new QMenu(gear);
    gearMenu->setObjectName("npSettingsMenu");
    connect(gearMenu->addAction("Lettertype…"), &QAction::triggered, this, [this] { chooseFont(); });
    gearMenu->addSeparator();
    gearMenu->addAction(wrapAct);
    gearMenu->addAction(statusAct);
    gearMenu->addAction(mdAct);
    gearMenu->addSeparator();
    QAction *sessionAct = gearMenu->addAction("Doorgaan met de vorige sessie");
    sessionAct->setCheckable(true);
    sessionAct->setChecked(QSettings("Arento", "ArentoOS").value("notepad/restoreSession", true).toBool());
    sessionAct->setToolTip("Uit: begin leeg. Tekst die nog niet is opgeslagen, komt altijd terug.");
    connect(sessionAct, &QAction::toggled, this, [](bool on) { QSettings("Arento", "ArentoOS").setValue("notepad/restoreSession", on); });
    gear->setMenu(gearMenu);
    m_menuBar->setCornerWidget(gear, Qt::TopRightCorner);
}

int NotepadAppV2::tabCount() const
{
    return m_tabBar ? m_tabBar->count() : 0;
}

QWidget *NotepadAppV2::pageAt(int index) const
{
    if (!m_tabBar || index < 0 || index >= m_tabBar->count())
        return nullptr;
    return m_tabBar->tabData(index).value<QWidget *>();
}

QPlainTextEdit *NotepadAppV2::editorAt(int index) const
{
    if (auto *sp = qobject_cast<QSplitter *>(pageAt(index)))
        return qobject_cast<QPlainTextEdit *>(sp->widget(0));
    return nullptr;
}

QPlainTextEdit *NotepadAppV2::currentEditor() const
{
    return m_tabBar ? editorAt(m_tabBar->currentIndex()) : nullptr;
}

int NotepadAppV2::indexOfEditor(const QPlainTextEdit *ed) const
{
    if (!m_tabBar)
        return -1;
    for (int i = 0; i < m_tabBar->count(); ++i) {
        if (editorAt(i) == ed)
            return i;
    }
    return -1;
}

void NotepadAppV2::addNewTab(const QString &title, const QString &content, const QString &filePath, bool crlf, const QString &encoding)
{
    if (!m_tabBar)
        return; // tab strip already destroyed together with a title bar: nothing to show it in
    auto *split = new QSplitter(Qt::Horizontal, m_pages);
    split->setObjectName("npPage");
    split->setProperty("npTitle", title);
    split->setHandleWidth(1);
    auto *ed = new QPlainTextEdit(split);
    ed->setObjectName("npEditor");
    ed->setFrameShape(QFrame::NoFrame);
    ed->setLineWrapMode(m_wordWrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    ed->setPlainText(content);
    ed->document()->setModified(false);
    ed->setProperty("filePath", filePath);
    ed->setProperty("crlf", crlf);
    ed->setProperty("encoding", encoding);
    auto *preview = new QTextBrowser(split);
    preview->setObjectName("npPreview");
    preview->setFrameShape(QFrame::NoFrame);
    // A hidden preview is filled when it is switched on: parsing a big file for nothing is slow
    if (m_mdPreview)
        preview->setMarkdown(content);
    preview->setVisible(m_mdPreview);
    split->addWidget(ed);
    split->addWidget(preview);
    split->setSizes({420, 380});
    m_pages->addWidget(split);

    connect(ed, &QPlainTextEdit::textChanged, this, [this, ed, preview] {
        if (m_mdPreview)
            preview->setMarkdown(ed->toPlainText());
        if (!m_autoSave->isActive()) // not restarted: somebody who keeps typing is saved as well
            m_autoSave->start();
        if (ed == currentEditor()) {
            updateStatusBar();
            if (m_findBar->isVisible())
                highlightMatches();
        }
    });
    connect(ed, &QPlainTextEdit::cursorPositionChanged, this, [this, ed] {
        if (ed == currentEditor())
            updateStatusBar();
    });
    connect(ed->document(), &QTextDocument::modificationChanged, this, [this, ed] {
        updateTabIndicator(indexOfEditor(ed));
    });

    const int idx = m_tabBar->addTab(title);
    m_tabBar->setTabData(idx, QVariant::fromValue<QWidget *>(split));
    m_tabBar->setTabToolTip(idx, filePath.isEmpty() ? title : filePath);
    auto *closeBtn = new NotepadTabCloseButton(m_tabBar.data());
    m_tabBar->setTabButton(idx, QTabBar::RightSide, closeBtn);
    connect(closeBtn, &QToolButton::clicked, this, [this, closeBtn] {
        for (int i = 0; m_tabBar && i < m_tabBar->count(); ++i) {
            if (m_tabBar->tabButton(i, QTabBar::RightSide) == closeBtn) {
                closeTab(i);
                return;
            }
        }
    });
    m_tabBar->setCurrentIndex(idx);
    m_pages->setCurrentWidget(split);
    applyEditorFont();
    updateStatusBar();
}

void NotepadAppV2::updateTabIndicator(int index)
{
    QPlainTextEdit *ed = editorAt(index);
    if (!ed || !m_tabBar)
        return;
    QWidget *btn = m_tabBar->tabButton(index, QTabBar::RightSide);
    if (btn && btn->objectName() == QLatin1String("npTabClose"))
        static_cast<NotepadTabCloseButton *>(btn)->setModified(ed->document()->isModified());
}

bool NotepadAppV2::maybeSaveTab(int index)
{
    // Like Windows 11 Notepad: ask before a tab with unsaved changes disappears
    QPointer<QPlainTextEdit> ed = editorAt(index);
    if (!ed || !m_tabBar || !ed->document()->isModified())
        return true;
    UnsavedAnswer answer = s_unsavedAnswer;
    if (answer == UnsavedAnswer::Ask) {
        QMessageBox box(this);
        box.setIcon(QMessageBox::NoIcon);
        box.setWindowTitle(QStringLiteral("Kladblok"));
        box.setText(QStringLiteral("Wilt u de wijzigingen in %1 opslaan?").arg(m_tabBar->tabText(index)));
        QPushButton *saveBtn = box.addButton(QStringLiteral("Opslaan"), QMessageBox::AcceptRole);
        QPushButton *discardBtn = box.addButton(QStringLiteral("Niet opslaan"), QMessageBox::DestructiveRole);
        QPushButton *cancelBtn = box.addButton(QStringLiteral("Annuleren"), QMessageBox::RejectRole);
        box.setDefaultButton(saveBtn);
        box.setEscapeButton(cancelBtn);
        box.exec();
        const QAbstractButton *clicked = box.clickedButton();
        if (clicked == saveBtn)
            answer = UnsavedAnswer::Save;
        else if (clicked == discardBtn)
            answer = UnsavedAnswer::Discard;
        else
            answer = UnsavedAnswer::Cancel;
    }
    if (answer == UnsavedAnswer::Discard)
        return true;
    if (answer == UnsavedAnswer::Cancel || !ed)
        return false;
    // The tab may have moved while the dialog was open
    const int current = indexOfEditor(ed.data());
    return current >= 0 && saveTab(current, false);
}

void NotepadAppV2::closeTab(int index)
{
    if (!m_tabBar || index < 0 || index >= m_tabBar->count())
        return;
    QPointer<QWidget> page = pageAt(index);
    // Keep the document when the user cancels or saving fails
    if (!maybeSaveTab(index) || !m_tabBar || !page)
        return;
    index = m_tabBar->count();
    for (int i = 0; i < m_tabBar->count(); ++i) {
        if (pageAt(i) == page.data()) {
            index = i;
            break;
        }
    }
    if (index >= m_tabBar->count())
        return;
    // Closing the last tab leaves an empty document behind instead of an empty window
    if (m_tabBar->count() == 1)
        addNewTab();
    m_tabBar->removeTab(index);
    m_pages->removeWidget(page.data());
    page->deleteLater();
    saveSession();
    updateStatusBar();
}

void NotepadAppV2::syncPageOrder()
{
    if (!m_tabBar)
        return;
    // Reorder the page stack to match the tab bar without losing the editor focus
    QPointer<QWidget> focus = QApplication::focusWidget();
    for (int i = 0; i < m_tabBar->count(); ++i) {
        QWidget *page = pageAt(i);
        if (!page)
            continue;
        const int at = m_pages->indexOf(page);
        if (at >= 0 && at != i) {
            m_pages->removeWidget(page);
            m_pages->insertWidget(i, page);
        }
    }
    if (QWidget *cur = pageAt(m_tabBar->currentIndex()))
        m_pages->setCurrentWidget(cur);
    if (focus && isAncestorOf(focus.data()) && focus->isVisible())
        focus->setFocus();
}

void NotepadAppV2::closeEvent(QCloseEvent *e)
{
    if (!closeTabs(true)) {
        e->ignore();
        return;
    }
    QWidget::closeEvent(e);
}

bool NotepadAppV2::closeTabs(bool onlyModified)
{
    // Back to front so the indices still to visit stay valid (closing the last tab appends a new one)
    for (int i = m_tabBar ? m_tabBar->count() - 1 : -1; i >= 0; --i) {
        if (!m_tabBar)
            return false;
        if (i >= m_tabBar->count())
            continue;
        QPlainTextEdit *ed = editorAt(i);
        if (onlyModified && !(ed && ed->document()->isModified()))
            continue;
        QPointer<QWidget> page = pageAt(i);
        if (!page)
            continue;
        closeTab(i);
        if (!m_tabBar)
            return false;
        for (int j = 0; j < m_tabBar->count(); ++j) {
            if (pageAt(j) == page.data())
                return false; // Annuleren, or saving failed: keep everything open
        }
    }
    return true;
}

void NotepadAppV2::closeWindow(bool quit)
{
    // Unsaved changes first: Annuleren (or a failed save) keeps the window open.
    // "Venster sluiten" only drops the tabs with changes (after asking); the rest stays in the
    // session. "Afsluiten" closes every tab.
    if (!closeTabs(!quit))
        return;
    // After "Samenvoegen als tabblad" this widget lives in the tab container of the WinWindow
    WinWindow *win = nullptr;
    QTabWidget *hostTabs = nullptr;
    int hostTabIndex = -1;
    for (QWidget *p = parentWidget(); p; p = p->parentWidget()) {
        if (auto *w = qobject_cast<WinWindow *>(p)) {
            win = w;
            break;
        }
        if (auto *tw = qobject_cast<QTabWidget *>(p)) {
            if (!hostTabs) {
                for (int i = 0; i < tw->count(); ++i) {
                    QWidget *tabPage = tw->widget(i);
                    if (tabPage && (tabPage == this || tabPage->isAncestorOf(this))) {
                        hostTabs = tw;
                        hostTabIndex = i;
                        break;
                    }
                }
            }
        }
    }
    if (win) {
        if (hostTabs && hostTabIndex >= 0 && hostTabs->count() > 1 && win->tabCount() > 1) {
            // One tab among several: close only ours, like its close button in the tab strip
            emit hostTabs->tabCloseRequested(hostTabIndex);
            return;
        }
        if (win->isStandalone())
            win->close();
        else
            emit win->closeRequested(win->id());
        return;
    }
    if (isWindow())
        close();
}

void NotepadAppV2::openFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return;
    QString encoding;
    QString txt = decodeText(f.readAll(), &encoding);
    const bool crlf = txt.contains(QLatin1String("\r\n"));
    txt.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    addNewTab(QFileInfo(path).fileName(), txt, path, crlf, encoding);
    rememberFile(path);
}

void NotepadAppV2::rememberFile(const QString &path)
{
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue("notepad/recent", WinParity::withRecent(cfg.value("notepad/recent").toStringList(), QFileInfo(path).absoluteFilePath(), 10));
}

bool NotepadAppV2::saveTab(int index, bool saveAs)
{
    QPointer<QPlainTextEdit> ed = editorAt(index);
    if (!ed || !m_tabBar) return false;
    const bool dialogsAllowed = s_unsavedAnswer == UnsavedAnswer::Ask;
    const QString oldPath = ed->property("filePath").toString();
    QString path = oldPath;
    if (saveAs || path.isEmpty()) {
        if (!dialogsAllowed)
            return false; // tests: a save-as dialog counts as cancelled
        path = QFileDialog::getSaveFileName(this, "Opslaan als", path.isEmpty() ? QDir::homePath() + "/document.txt" : path);
        if (path.isEmpty() || !ed || !m_tabBar) return false;
        index = indexOfEditor(ed.data());
        if (index < 0) return false;
    }
    QString txt = ed->toPlainText();
    txt.replace("\r\n", "\n");
    if (ed->property("crlf").toBool()) txt.replace("\n", "\r\n");
    QString encoding = ed->property("encoding").toString();
    if (encoding == QLatin1String("ISO-8859-1") && QString::fromLatin1(txt.toLatin1()) != txt) {
        // This encoding has no place for some of the characters: do not turn them into "?"
        encoding = QStringLiteral("UTF-8");
        ed->setProperty("encoding", encoding);
        updateStatusBar();
    }
    const QByteArray data = encodeText(txt, encoding);
    // QSaveFile only replaces the file once everything is written: no half-written documents
    QSaveFile f(path);
    bool ok = f.open(QIODevice::WriteOnly);
    if (ok)
        ok = f.write(data) == data.size();
    if (ok)
        ok = f.commit();
    else
        f.cancelWriting();
    if (!ok) {
        // Keep the modified state (and the old path) so nothing looks saved that is not
        const QString reason = f.errorString();
        if (dialogsAllowed)
            QMessageBox::warning(this, QStringLiteral("Kladblok"),
                                 QStringLiteral("Kan %1 niet opslaan.\n\n%2").arg(QDir::toNativeSeparators(path), reason));
        return false;
    }
    if (!ed || !m_tabBar) return true;
    if (path != oldPath) {
        index = indexOfEditor(ed.data());
        ed->setProperty("filePath", path);
        if (index >= 0) {
            m_tabBar->setTabText(index, QFileInfo(path).fileName());
            m_tabBar->setTabToolTip(index, path);
            if (QWidget *page = pageAt(index))
                page->setProperty("npTitle", QFileInfo(path).fileName());
        }
    }
    ed->document()->setModified(false);
    updateStatusBar();
    return true;
}

void NotepadAppV2::saveCurrentTab(bool saveAs)
{
    if (!m_tabBar) return;
    saveTab(m_tabBar->currentIndex(), saveAs);
    saveSession();
}

void NotepadAppV2::saveAllTabs()
{
    for (int i = 0; m_tabBar && i < m_tabBar->count(); ++i) {
        QPlainTextEdit *ed = editorAt(i);
        if (ed && ed->document()->isModified())
            saveTab(i, false);
    }
    saveSession();
}

void NotepadAppV2::printCurrentTab(bool preview)
{
    QPlainTextEdit *ed = currentEditor();
    if (!ed || !m_tabBar) return;
    const QString title = m_tabBar->tabText(m_tabBar->currentIndex());
    ed->ensurePolished();
    ArentoPrint::printText(this, ed->toPlainText(), ed->font(), title, preview);
}

void NotepadAppV2::saveSession()
{
    // Pages in tab order. When the tab strip lived in a WinWindow title bar, that bar is
    // destroyed before this widget: then fall back to the pages, which carry their title.
    QList<QWidget *> pages;
    if (m_tabBar) {
        for (int i = 0; i < m_tabBar->count(); ++i)
            pages.append(pageAt(i));
    } else {
        for (int i = 0; i < m_pages->count(); ++i)
            pages.append(m_pages->widget(i));
    }
    QJsonArray arr;
    for (QWidget *page : pages) {
        auto *sp = qobject_cast<QSplitter *>(page);
        auto *ed = sp ? qobject_cast<QPlainTextEdit *>(sp->widget(0)) : nullptr;
        if (!ed)
            continue;
        QJsonObject o;
        o["title"] = page->property("npTitle").toString();
        o["text"] = ed->toPlainText();
        o["path"] = ed->property("filePath").toString();
        o["crlf"] = ed->property("crlf").toBool();
        o["modified"] = ed->document()->isModified();
        arr.append(o);
    }
    const QString dir = QDir::homePath() + "/.config/arento";
    QDir().mkpath(dir);
    QFile f(dir + "/notepad_session.json");
    if (f.open(QIODevice::WriteOnly))
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void NotepadAppV2::loadSession()
{
    QFile f(QDir::homePath() + "/.config/arento/notepad_session.json");
    if (!f.open(QIODevice::ReadOnly)) return;
    const auto arr = QJsonDocument::fromJson(f.readAll()).array();
    const bool restore = QSettings("Arento", "ArentoOS").value("notepad/restoreSession", true).toBool();
    for (const auto &v : arr) {
        const auto o = v.toObject();
        // Starting empty never throws unsaved text away
        if (!restore && o.contains(QStringLiteral("modified")) && !o["modified"].toBool())
            continue;
        QString text = o["text"].toString();
        const QString path = o["path"].toString();
        bool crlf = o["crlf"].toBool();
        bool modified = o["modified"].toBool();
        // A tab without unsaved changes shows the file as it is now: the session copy may be
        // older than a change made by another program
        if (!path.isEmpty() && o.contains(QStringLiteral("modified")) && !modified) {
            QFile disk(path);
            if (disk.open(QIODevice::ReadOnly)) {
                const QByteArray raw = disk.readAll();
                if (disk.error() == QFileDevice::NoError) { // keep the session copy on a read error
                    text = QString::fromUtf8(raw);
                    crlf = text.contains(QLatin1String("\r\n"));
                    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
                }
            }
        }
        addNewTab(o["title"].toString("Naamloos"), text, path, crlf);
        if (!o.contains(QStringLiteral("modified"))) {
            // Older sessions did not store the modified state: never let unsaved text look saved
            if (path.isEmpty()) {
                modified = !text.isEmpty();
            } else {
                QFile disk(path);
                if (disk.open(QIODevice::ReadOnly)) {
                    QString onDisk = QString::fromUtf8(disk.readAll());
                    onDisk.replace(QLatin1String("\r\n"), QLatin1String("\n"));
                    modified = onDisk != text;
                } else {
                    modified = true; // file missing or unreadable
                }
            }
        }
        if (modified) {
            if (QPlainTextEdit *ed = currentEditor())
                ed->document()->setModified(true);
        }
    }
}

void NotepadAppV2::toggleMarkdownPreview()
{
    for (int i = 0; i < tabCount(); ++i) {
        if (auto *sp = qobject_cast<QSplitter *>(pageAt(i))) {
            auto *ed = qobject_cast<QPlainTextEdit *>(sp->widget(0));
            auto *pv = qobject_cast<QTextBrowser *>(sp->widget(1));
            if (ed && pv) {
                pv->setVisible(m_mdPreview);
                if (m_mdPreview) pv->setMarkdown(ed->toPlainText());
            }
        }
    }
}

void NotepadAppV2::updateStatusBar()
{
    QPlainTextEdit *ed = currentEditor();
    if (!ed) return;
    const QTextCursor c = ed->textCursor();
    const int chars = qMax(0, ed->document()->characterCount() - 1);
    const int selected = c.selectionEnd() - c.selectionStart();
    m_posLabel->setText(QString("Rg %1, Kol %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1));
    if (selected > 0)
        m_countLabel->setText(QString("%1 van %2 tekens").arg(selected).arg(chars));
    else if (chars == 1)
        m_countLabel->setText(QStringLiteral("1 teken"));
    else
        m_countLabel->setText(QString::number(chars) + QStringLiteral(" tekens"));
    m_eolLabel->setText(ed->property("crlf").toBool() ? QStringLiteral("Windows (CRLF)") : QStringLiteral("Unix (LF)"));
    const QString encoding = ed->property("encoding").toString();
    m_encLabel->setText(encoding.isEmpty() ? QStringLiteral("UTF-8") : encoding);
    const int idx = m_tabBar ? m_tabBar->currentIndex() : -1;
    if (idx >= 0)
        setWindowTitle(m_tabBar->tabText(idx) + QStringLiteral(" - Kladblok"));
}

void NotepadAppV2::showFindBar(bool withReplace)
{
    m_replaceEdit->setVisible(withReplace);
    if (auto *rep = m_findBar->findChild<QPushButton *>("npReplaceAll"))
        rep->setVisible(withReplace);
    m_findBar->show();
    if (QPlainTextEdit *ed = currentEditor()) {
        const QString sel = ed->textCursor().selectedText();
        if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator))
            m_findEdit->setText(sel);
    }
    m_findEdit->setFocus();
    m_findEdit->selectAll();
}

void NotepadAppV2::findInCurrent(bool backward)
{
    QPlainTextEdit *ed = currentEditor();
    if (!ed) return;
    const QString needle = m_findEdit->text();
    if (needle.isEmpty()) {
        showFindBar(m_replaceEdit->isVisible());
        return;
    }
    QTextDocument::FindFlags flags;
    if (backward)
        flags |= QTextDocument::FindBackward;
    if (m_findCase->isChecked()) // Qt lets this flag win over the option in the expression
        flags |= QTextDocument::FindCaseSensitively;
    const QRegularExpression expr = findExpression();
    m_findEdit->setToolTip(expr.isValid() ? QString() : "Ongeldige expressie: " + expr.errorString());
    if (!expr.isValid())
        return;
    if (ed->find(expr, flags))
        return;
    // Wrap around like Windows Notepad
    QTextCursor c = ed->textCursor();
    c.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
    ed->setTextCursor(c);
    ed->find(expr, flags);
}

int NotepadAppV2::highlightMatches()
{
    QPlainTextEdit *ed = currentEditor();
    if (!ed)
        return 0;
    QList<QTextEdit::ExtraSelection> marks;
    const QRegularExpression expr = findExpression();
    if (!m_findBar->isHidden() && !m_findEdit->text().isEmpty() && expr.isValid()) {
        QTextCharFormat look;
        look.setBackground(m_dark ? QColor("#6b5900") : QColor("#ffe58a"));
        const QString text = ed->toPlainText();
        auto it = expr.globalMatch(text);
        while (it.hasNext() && marks.size() < 2000) {
            const auto m = it.next();
            if (m.capturedLength() == 0)
                continue;
            QTextEdit::ExtraSelection mark;
            mark.format = look;
            mark.cursor = QTextCursor(ed->document());
            mark.cursor.setPosition(int(m.capturedStart()));
            mark.cursor.setPosition(int(m.capturedEnd()), QTextCursor::KeepAnchor);
            marks << mark;
        }
    }
    ed->setExtraSelections(marks);
    return int(marks.size());
}

bool NotepadAppV2::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_findBar && (event->type() == QEvent::Show || event->type() == QEvent::Hide))
        highlightMatches();
    return QWidget::eventFilter(watched, event);
}

QRegularExpression NotepadAppV2::findExpression() const
{
    const QString text = m_findEdit->text();
    QRegularExpression::PatternOptions options = QRegularExpression::MultilineOption;
    if (!m_findCase->isChecked())
        options |= QRegularExpression::CaseInsensitiveOption;
    return QRegularExpression(m_findRegex->isChecked() ? text : QRegularExpression::escape(text), options);
}

QString NotepadAppV2::decodeText(const QByteArray &bytes, QString *encoding)
{
    QString name = QStringLiteral("UTF-8");
    QString text;
    if (bytes.startsWith("\xFF\xFE")) {
        name = QStringLiteral("UTF-16 LE");
        text = QStringDecoder(QStringDecoder::Utf16LE).decode(bytes);
    } else if (bytes.startsWith("\xFE\xFF")) {
        name = QStringLiteral("UTF-16 BE");
        text = QStringDecoder(QStringDecoder::Utf16BE).decode(bytes);
    } else {
        if (bytes.startsWith("\xEF\xBB\xBF"))
            name = QStringLiteral("UTF-8 met BOM");
        QStringDecoder utf8(QStringDecoder::Utf8);
        text = utf8.decode(bytes);
        if (utf8.hasError()) {
            name = QStringLiteral("ISO-8859-1");
            text = QString::fromLatin1(bytes);
        }
    }
    if (encoding)
        *encoding = name;
    return text;
}

QByteArray NotepadAppV2::encodeText(const QString &text, const QString &encoding)
{
    if (encoding == QLatin1String("UTF-16 LE"))
        return QByteArray("\xFF\xFE", 2) + QByteArray(QStringEncoder(QStringEncoder::Utf16LE).encode(text));
    if (encoding == QLatin1String("UTF-16 BE"))
        return QByteArray("\xFE\xFF", 2) + QByteArray(QStringEncoder(QStringEncoder::Utf16BE).encode(text));
    if (encoding == QLatin1String("UTF-8 met BOM"))
        return "\xEF\xBB\xBF" + text.toUtf8();
    if (encoding == QLatin1String("ISO-8859-1"))
        return text.toLatin1();
    return text.toUtf8();
}

void NotepadAppV2::chooseEncoding()
{
    QPointer<QPlainTextEdit> ed = currentEditor();
    if (!ed) return;
    const QStringList names{"UTF-8", "UTF-8 met BOM", "UTF-16 LE", "UTF-16 BE", "ISO-8859-1"};
    bool ok = false;
    const QString chosen = QInputDialog::getItem(this, "Codering", "Opslaan als:", names,
                                                 qMax(0, int(names.indexOf(ed->property("encoding").toString()))), false, &ok);
    if (!ok || !ed || chosen == ed->property("encoding").toString()) return;
    ed->setProperty("encoding", chosen);
    ed->document()->setModified(true); // the file on disk still has the old one
    updateStatusBar();
}

void NotepadAppV2::goToLine()
{
    QPlainTextEdit *ed = currentEditor();
    if (!ed) return;
    bool ok = false;
    const int lines = qMax(1, ed->document()->blockCount());
    const int line = QInputDialog::getInt(this, "Ga naar regel", "Regelnummer:",
                                          ed->textCursor().blockNumber() + 1, 1, lines, 1, &ok);
    if (!ok) return;
    QTextCursor c(ed->document()->findBlockByNumber(line - 1));
    ed->setTextCursor(c);
    ed->centerCursor();
    ed->setFocus();
}

void NotepadAppV2::insertTimeDate()
{
    // Windows Notepad (nl-NL) inserts "HH:mm d-M-yyyy"
    if (QPlainTextEdit *ed = currentEditor())
        ed->insertPlainText(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm d-M-yyyy")));
}

void NotepadAppV2::chooseFont()
{
    bool ok = false;
    const QFont f = QFontDialog::getFont(&ok, m_baseFont, this, "Lettertype");
    if (!ok) return;
    m_baseFont = f;
    applyEditorFont();
}

void NotepadAppV2::setZoom(int percent)
{
    m_zoom = qBound(10, percent, 500);
    applyEditorFont();
}

void NotepadAppV2::applyEditorFont()
{
    QFont f = m_baseFont;
    const qreal base = m_baseFont.pointSizeF() > 0 ? m_baseFont.pointSizeF() : 11.0;
    f.setPointSizeF(qMax<qreal>(1.0, base * m_zoom / 100.0));
    for (int i = 0; i < tabCount(); ++i) {
        if (QPlainTextEdit *ed = editorAt(i))
            ed->setFont(f);
    }
    m_zoomLabel->setText(QString::number(m_zoom) + QLatin1Char('%'));
}

void NotepadAppV2::setWordWrap(bool on)
{
    m_wordWrap = on;
    for (int i = 0; i < tabCount(); ++i) {
        if (QPlainTextEdit *ed = editorAt(i))
            ed->setLineWrapMode(on ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    }
}

void NotepadAppV2::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    embedTabStripInTitleBar();
}

bool NotepadAppV2::event(QEvent *e)
{
    // "Samenvoegen als tabblad" moves this widget out of its WinWindow and deletes that window
    // together with its title bar: take the tab strip back before it is destroyed.
    if (e->type() == QEvent::ParentAboutToChange)
        restoreTabStrip();
    return QWidget::event(e); // re-embedding happens in showEvent once the new host is known
}

void NotepadAppV2::restoreTabStrip()
{
    if (!m_tabStripEmbedded || !m_tabStrip)
        return;
    m_tabStripEmbedded = false;
    QWidget *titleBar = m_tabStrip->parentWidget();
    // Reparenting removes the strip from the title bar layout (QLayout handles ChildRemoved)
    m_tabStrip->setParent(this);
    if (titleBar) {
        // The title bar hid its own caption for the strip; show it again
        if (auto *caption = titleBar->findChild<QLabel *>(QStringLiteral("titleLabel"), Qt::FindDirectChildrenOnly))
            caption->show();
    }
    if (auto *vl = qobject_cast<QVBoxLayout *>(layout()))
        vl->insertWidget(0, m_tabStrip.data());
    m_tabStrip->setMinimumHeight(40);
    m_tabStrip->show();
    setDarkTheme(m_dark);
}

void NotepadAppV2::embedTabStripInTitleBar()
{
    // Windows 11 Notepad draws its tabs in the title bar
    if (m_tabStripEmbedded || !m_tabStrip)
        return;
    // Only when this Notepad is the sole content of its window (not one tab of a merged window)
    auto *win = qobject_cast<WinWindow *>(parentWidget());
    if (!win || win->contentWidget() != this || win->tabCount() != 1)
        return;
    m_tabStripEmbedded = true;
    if (layout())
        layout()->removeWidget(m_tabStrip.data());
    win->setTitleBarContent(m_tabStrip.data());
    m_tabStrip->setMinimumHeight(0);
    m_tabStrip->show();
    setDarkTheme(m_dark);
}

void NotepadAppV2::setDarkTheme(bool dark)
{
    m_dark = dark;
    const QString surface = dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#fbfbfb");
    const QString editorBg = dark ? QStringLiteral("#272727") : QStringLiteral("#ffffff");
    const QString text = dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a");
    const QString line = dark ? QStringLiteral("#3a3a3a") : QStringLiteral("#e5e5e5");
    const QString hover = dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)");
    const QString menuBg = dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#f9f9f9");
    const QString disabled = dark ? QStringLiteral("#7a7a7a") : QStringLiteral("#a0a0a0");
    const QString inputBg = dark ? QStringLiteral("#1f1f1f") : QStringLiteral("#ffffff");
    const QString inputBorder = dark ? QStringLiteral("#454545") : QStringLiteral("#d4d4d8");
    const QString accent = dark ? QStringLiteral("#60cdff") : QStringLiteral("#0067c0");
    setStyleSheet(QStringLiteral(
                      "NotepadAppV2 { background: %2; color: %3; }"
                      "QMenuBar#npMenuBar { background: %1; color: %3; border: none; padding: 2px 6px; font-size: 13px; }"
                      "QMenuBar#npMenuBar::item { background: transparent; padding: 6px 10px; border-radius: 4px; }"
                      "QMenuBar#npMenuBar::item:selected, QMenuBar#npMenuBar::item:pressed { background: %5; }"
                      "QMenu { background: %6; color: %3; border: 1px solid %4; border-radius: 8px; padding: 4px; }"
                      "QMenu::item { background: transparent; padding: 6px 28px 6px 14px; border-radius: 4px; }"
                      "QMenu::item:selected { background: %5; color: %3; }"
                      "QMenu::item:disabled { color: %7; }"
                      "QMenu::separator { height: 1px; background: %4; margin: 4px 8px; }"
                      "QToolButton#npSettingsBtn { background: transparent; border: none; border-radius: 4px; }"
                      "QToolButton#npSettingsBtn:hover { background: %5; }"
                      "QToolButton#npSettingsBtn::menu-indicator { image: none; width: 0px; }"
                      "QPlainTextEdit#npEditor, QTextBrowser#npPreview { background: %2; color: %3; border: none; padding: 6px 10px; }"
                      "QSplitter#npPage::handle { background: %4; }"
                      "QWidget#npFindBar { background: %1; border-bottom: 1px solid %4; }"
                      "QWidget#npFindBar QLineEdit { background: %8; color: %3; border: 1px solid %9; border-radius: 4px; padding: 4px 8px; }"
                      "QWidget#npFindBar QPushButton { background: %8; color: %3; border: 1px solid %9; border-radius: 4px; padding: 4px 10px; font-size: 12px; }"
                      "QWidget#npFindBar QPushButton:hover { background: %5; }"
                      "QWidget#npStatusBar { background: %1; border-top: 1px solid %4; }"
                      "QWidget#npStatusBar QLabel { color: %3; font-size: 12px; background: transparent; }"
                      "QWidget#npStatusSep { background: %4; }")
                      .arg(surface, editorBg, text, line, hover, menuBg, disabled, inputBg, inputBorder)
                  + QStringLiteral(
                      "QPlainTextEdit#npEditor, QTextBrowser#npPreview { selection-background-color: %1; selection-color: %2; }"
                      "QWidget#npFindBar QLineEdit { border-bottom: 2px solid %1; }")
                      .arg(accent, dark ? QStringLiteral("#000000") : QStringLiteral("#ffffff")));
    // The tab strip may live in the WinWindow title bar, outside this widget's style sheet
    FluentFont::retint(this, dark);
    if (m_tabStrip) {
        m_tabStrip->setStyleSheet(notepadTabStripStyle(dark, m_tabStripEmbedded));
        FluentFont::retint(m_tabStrip.data(), dark);
    }
}

// ============================================================================
// 4. CalculatorAppV2 (Standaard, Wetenschappelijk, Programmeur, Eenheden/Datum)
// ============================================================================
namespace {
// Dutch number formatting for the calculator display (decimal comma)
QString calcFormat(double v)
{
    // 15 digits: 0,1 + 0,2 is 0,3 and not 0,30000000000000004
    QString s = QString::number(v, 'g', 15);
    if (std::isfinite(v) && std::abs(v) < 1e16 && v != 0 && v == std::floor(v))
        s = QString::number(v, 'f', 0); // whole numbers keep all their digits
    s.replace(QLatin1Char('.'), QLatin1Char(','));
    return s;
}

// Parses the display text; *ok is false for non-numeric text such as an error message
double calcParse(const QString &text, bool *ok = nullptr)
{
    QString s = text;
    s.replace(QLatin1Char(','), QLatin1Char('.'));
    s.replace(QChar(0x2212), QLatin1Char('-'));
    if (s.endsWith(QLatin1Char('.')))
        s.chop(1); // "7," while typing
    return s.toDouble(ok);
}

QString calcOpSymbol(const QString &op)
{
    return op == QStringLiteral("xʸ") ? QStringLiteral("^") : op;
}
} // namespace

CalculatorAppV2::CalculatorAppV2(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Rekenmachine");
    resize(340, 540);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(4, 4, 4, 4);
    vl->setSpacing(2);

    // Top row like Windows 11 Calculator: hamburger + mode title, history toggle at the right
    auto *top = new QHBoxLayout();
    top->setContentsMargins(0, 0, 0, 0);
    top->setSpacing(4);
    auto *navBtn = new QToolButton(this);
    navBtn->setObjectName("calcNavBtn");
    navBtn->setAutoRaise(true);
    navBtn->setFocusPolicy(Qt::NoFocus);
    navBtn->setFixedSize(40, 36);
    navBtn->setPopupMode(QToolButton::InstantPopup);
    navBtn->setToolTip("Navigatie openen");
    navBtn->setAccessibleName("Navigatie openen");
    tagDrawn(navBtn, "menu", 16);
    auto *nav = new QMenu(navBtn);
    nav->setObjectName("calcNavMenu");
    QAction *hdrCalc = nav->addAction("Rekenmachine");
    hdrCalc->setEnabled(false);
    const QList<QPair<QString, int>> calcModes = {
        {"Standaard", 0}, {"Wetenschappelijk", 1}, {"Grafieken", 4}, {"Programmeur", 2}, {"Datumberekening", 3}};
    for (const auto &m : calcModes) {
        QAction *a = nav->addAction(m.first);
        const QString title = m.first;
        const int page = m.second;
        connect(a, &QAction::triggered, this, [this, page, title] { setMode(page, title); });
    }
    nav->addSeparator();
    QAction *hdrConv = nav->addAction("Conversieprogramma");
    hdrConv->setEnabled(false);
    QAction *units = nav->addAction("Eenheden");
    connect(units, &QAction::triggered, this, [this] { setMode(3, QStringLiteral("Eenheden")); });
    navBtn->setMenu(nav);

    m_modeTitle = new QLabel("Standaard", this);
    m_modeTitle->setObjectName("calcModeTitle");
    auto *histBtn = makeIconButton(this, "calcHistoryBtn", "clock", "⌚", "Geschiedenis", 16);
    histBtn->setCheckable(true);
    histBtn->setFixedSize(40, 36);
    top->addWidget(navBtn);
    top->addWidget(m_modeTitle);
    top->addStretch();
    // Standaard only, like Windows: a small calculator that stays above the other windows
    auto *onTop = makeIconButton(this, "calcOnTop", "pin", "⇱", "Altijd op voorgrond", 16);
    onTop->setCheckable(true);
    onTop->setFixedSize(40, 36);
    connect(onTop, &QToolButton::toggled, this, [this, navBtn, histBtn, onTop](bool on) {
        if (!AppTools::keepOnTop(this, on) && on) {
            onTop->setToolTip("Dit venster kan hier niet op de voorgrond blijven");
            const QSignalBlocker quiet(onTop);
            onTop->setChecked(false);
            return;
        }
        onTop->setToolTip(on ? "Terug naar volledige weergave" : "Altijd op voorgrond");
        navBtn->setVisible(!on);
        histBtn->setVisible(!on);
        if (on)
            histBtn->setChecked(false);
        if (auto *memory = m_stack->widget(0)->findChild<QWidget *>("calcMemRow"))
            memory->setVisible(!on);
        QWidget *win = window();
        if (on) {
            m_fullSize = win->size();
            win->resize(320, 394);
        } else if (m_fullSize.isValid()) {
            win->resize(m_fullSize);
        }
    });
    top->addWidget(onTop);
    top->addWidget(histBtn);
    vl->addLayout(top);

    // History pane (Geschiedenis), toggled by the clock button
    m_historyPanel = new QWidget(this);
    m_historyPanel->setObjectName("calcHistoryPanel");
    m_historyPanel->setFixedWidth(240);
    auto *hvl = new QVBoxLayout(m_historyPanel);
    hvl->setContentsMargins(12, 8, 8, 8);
    hvl->setSpacing(6);
    auto *histTitle = new QLabel("Geschiedenis", m_historyPanel);
    histTitle->setObjectName("calcHistoryTitle");
    m_historyEmpty = new QLabel("Er is nog geen geschiedenis", m_historyPanel);
    m_historyEmpty->setObjectName("calcHistoryEmpty");
    m_historyEmpty->setWordWrap(true);
    m_historyList = new QListWidget(m_historyPanel);
    m_historyList->setObjectName("calcHistoryList");
    m_historyList->setFrameShape(QFrame::NoFrame);
    m_historyList->hide();
    hvl->addWidget(histTitle);
    hvl->addWidget(m_historyEmpty);
    hvl->addWidget(m_historyList, 1);
    hvl->addStretch();
    m_historyPanel->hide();
    connect(histBtn, &QToolButton::toggled, m_historyPanel, &QWidget::setVisible);

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(buildStandardPage(false));
    m_stack->addWidget(buildStandardPage(true));
    m_stack->addWidget(buildProgrammerPage());
    m_stack->addWidget(buildConverterPage());
    m_stack->addWidget(buildGraphPage());

    auto *body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    body->addWidget(m_stack, 1);
    body->addWidget(m_historyPanel);
    vl->addLayout(body, 1);
    setDarkTheme(false);
}

void CalculatorAppV2::setMode(int page, const QString &title)
{
    if (!m_stack || page < 0 || page >= m_stack->count())
        return;
    if (page == 3) {
        const bool dates = title == QLatin1String("Datumberekening");
        if (auto *part = m_stack->widget(page)->findChild<QWidget *>("calcUnits"))
            part->setVisible(!dates);
        if (auto *part = m_stack->widget(page)->findChild<QWidget *>("calcDates"))
            part->setVisible(dates);
    }
    // Standaard (0) and Wetenschappelijk (1) each keep their own state: like Windows, the
    // number on screen goes along and a pending operation does not
    const int from = m_stack->currentIndex();
    if (from != page && from <= 1 && page <= 1) {
        const QLabel *src = m_stack->widget(from)->findChild<QLabel *>("calcDisp");
        QWidget *dst = m_stack->widget(page);
        bool ok = false;
        if (src)
            calcParse(src->text(), &ok);
        if (ok) {
            for (QPushButton *b : dst->findChildren<QPushButton *>()) {
                if (b->text() == QLatin1String("C")) {
                    b->click();
                    break;
                }
            }
            if (QLabel *disp = dst->findChild<QLabel *>("calcDisp"))
                disp->setText(src->text());
        }
    }
    m_stack->setCurrentIndex(page);
    m_modeTitle->setText(title);
    if (auto *onTop = findChild<QToolButton *>("calcOnTop"))
        onTop->setVisible(page == 0);
}

QWidget *CalculatorAppV2::buildGraphPage()
{
    return AppExtras::graphCalculator(this);
}

QWidget *CalculatorAppV2::buildStandardPage(bool scientific)
{
    auto *w = new QWidget(this);
    auto *vl = new QVBoxLayout(w);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(2);

    // Display: small expression line above the large right-aligned value
    auto *expr = new QLabel(QString(), w);
    expr->setObjectName("calcExpr");
    expr->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    expr->setFixedHeight(24);
    auto *disp = new QLabel("0", w);
    disp->setObjectName("calcDisp");
    disp->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    disp->setFixedHeight(72);
    vl->addWidget(expr);
    vl->addWidget(disp);

    auto acc = std::make_shared<double>(0.0);
    auto op = std::make_shared<QString>();
    auto fresh = std::make_shared<bool>(true);
    auto mem = std::make_shared<QList<double>>(); // the newest value first
    // The display shows an error message: only digits, C, CE and backspace work until
    // the input restarts, so the message is never used as a number.
    auto err = std::make_shared<bool>(false);

    // Memory row: MC MR M+ M- MS (flat text buttons)
    auto *memRow = new QWidget(w);
    memRow->setObjectName("calcMemRow");
    auto *ml = new QHBoxLayout(memRow);
    ml->setContentsMargins(0, 0, 0, 0);
    ml->setSpacing(2);
    QPushButton *mcBtn = nullptr;
    QPushButton *mrBtn = nullptr;
    for (const QString &m : {QStringLiteral("MC"), QStringLiteral("MR"), QStringLiteral("M+"), QStringLiteral("M-"), QStringLiteral("MS")}) {
        auto *b = new QPushButton(m, memRow);
        b->setObjectName("calcMem");
        b->setFocusPolicy(Qt::NoFocus);
        b->setFlat(true);
        b->setFixedHeight(30);
        ml->addWidget(b, 1);
        if (m == QLatin1String("MC")) mcBtn = b;
        if (m == QLatin1String("MR")) mrBtn = b;
    }
    // Every value in the memory, each with its own MC, M+ and M−
    auto *memList = new QToolButton(memRow);
    memList->setObjectName("calcMemList");
    memList->setText("M▾");
    memList->setToolTip("Geheugen");
    memList->setAccessibleName("Geheugen");
    memList->setFocusPolicy(Qt::NoFocus);
    memList->setPopupMode(QToolButton::InstantPopup);
    memList->setFixedHeight(30);
    ml->addWidget(memList, 1);
    mcBtn->setEnabled(false);
    mrBtn->setEnabled(false);
    memList->setEnabled(false);
    const auto memoryChanged = [mem, mcBtn, mrBtn, memList] {
        for (QWidget *b : {static_cast<QWidget *>(mcBtn), static_cast<QWidget *>(mrBtn), static_cast<QWidget *>(memList)})
            b->setEnabled(!mem->isEmpty());
    };
    auto opJustSet = std::make_shared<bool>(false);
    for (QPushButton *b : memRow->findChildren<QPushButton *>()) {
        const QString m = b->text();
        connect(b, &QPushButton::clicked, w, [disp, fresh, mem, err, opJustSet, memoryChanged, m] {
            if (m == QLatin1String("MC")) {
                mem->clear();
                memoryChanged();
                return;
            }
            if (m == QLatin1String("MR")) {
                disp->setText(calcFormat(mem->value(0)));
                *fresh = true;
                *opJustSet = false;
                *err = false;
                return;
            }
            bool ok = false;
            const double cur = calcParse(disp->text(), &ok);
            if (*err || !ok)
                return;
            if (m == QLatin1String("MS") || mem->isEmpty())
                mem->prepend(m == QLatin1String("M-") ? -cur : cur);
            else
                mem->first() += m == QLatin1String("M-") ? -cur : cur;
            *fresh = true;
            memoryChanged();
        });
    }
    auto *memMenu = new QMenu(memList);
    memMenu->setObjectName("calcMemMenu");
    memList->setMenu(memMenu);
    connect(memMenu, &QMenu::aboutToShow, w, [disp, fresh, mem, err, opJustSet, memoryChanged, memMenu] {
        memMenu->clear();
        qDeleteAll(memMenu->findChildren<QMenu *>(Qt::FindDirectChildrenOnly));
        for (int i = 0; i < mem->size(); ++i) {
            QMenu *one = memMenu->addMenu(calcFormat(mem->at(i)));
            connect(one->addAction("Gebruiken"), &QAction::triggered, disp, [=] {
                disp->setText(calcFormat(mem->value(i)));
                *fresh = true;
                *opJustSet = false;
                *err = false;
            });
            const auto change = [=](double sign) {
                bool ok = false;
                const double cur = calcParse(disp->text(), &ok);
                if (ok && !*err && i < mem->size())
                    (*mem)[i] += sign * cur;
            };
            connect(one->addAction("Getal erbij optellen (M+)"), &QAction::triggered, disp, [=] { change(1); });
            connect(one->addAction("Getal ervan aftrekken (M−)"), &QAction::triggered, disp, [=] { change(-1); });
            connect(one->addAction("Wissen (MC)"), &QAction::triggered, disp, [=] {
                if (i < mem->size())
                    mem->removeAt(i);
                memoryChanged();
            });
        }
    });
    vl->addWidget(memRow);

    auto *grid = new QGridLayout();
    grid->setSpacing(2);

    QListWidget *hist = m_historyList;
    QLabel *histEmpty = m_historyEmpty;
    const QString minus = QStringLiteral("−");

    auto addBtn = [&](const QString &t, int r, int c, const QString &objName, int colSpan = 1) {
        auto *b = new QPushButton(t, w);
        b->setObjectName(objName);
        b->setFocusPolicy(Qt::NoFocus);
        b->setMinimumHeight(44);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        connect(b, &QPushButton::clicked, w, [disp, expr, acc, op, fresh, err, opJustSet, t, hist, histEmpty, minus] {
            const bool isOpKey = (t == "+" || t == minus || t == "×" || t == "÷" || t == "xʸ");
            if (!isOpKey) *opJustSet = false;
            const bool digitKey = (t.size() == 1 && t.at(0).isDigit()) || t == ",";
            if (t == "C") { *acc = 0; op->clear(); *fresh = true; *err = false; disp->setText("0"); expr->clear(); return; }
            if (t == "CE" || (*err && t == "⌫")) {
                if (*err) expr->clear();
                *fresh = true;
                *err = false;
                disp->setText("0");
                return;
            }
            if (*err) {
                if (!digitKey) return;
                // A new digit restarts the input after an error
                *err = false;
                *fresh = true;
                expr->clear();
            }
            // Backspace edits the typed text before it is converted: an entry too large for a
            // double (e.g. 2 followed by 308 zeros) can then be corrected one digit at a time
            if (t == "⌫") {
                if (*fresh) return;
                QString s = disp->text();
                s.chop(1);
                disp->setText((s.isEmpty() || s == "-") ? "0" : s);
                return;
            }
            bool ok = false;
            const double cur = calcParse(disp->text(), &ok);
            if (!ok && !digitKey) return;
            // Shows an error message instead of a result; the pending calculation is dropped
            auto fail = [&](const QString &msg) {
                disp->setText(msg);
                *acc = 0;
                op->clear();
                *fresh = true;
                *err = true;
            };
            // Shows a result, or an error when it is not a finite number
            auto show = [&](double v) {
                if (std::isnan(v)) fail(QStringLiteral("Ongeldige invoer"));
                else if (std::isinf(v)) fail(QStringLiteral("Overloop"));
                else { disp->setText(calcFormat(v)); *fresh = true; }
            };
            if (t == "%") {
                // Like Windows: a percentage of the left operand for + and −,
                // a plain fraction (cur / 100) for ×, ÷ and xʸ
                const bool additive = *op == "+" || *op == minus;
                show(additive ? *acc * cur / 100.0 : cur / 100.0);
                return;
            }
            if (t == "1/x") {
                // Only an exact zero has no inverse; tiny values such as 1e-13 are valid
                if (cur == 0.0) fail(QStringLiteral("Kan niet delen door nul"));
                else show(1.0 / cur);
                return;
            }
            if (t == "+/-") {
                QString s = disp->text();
                if (s == "0" || (!s.at(0).isDigit() && !s.startsWith('-'))) return;
                disp->setText(s.startsWith('-') ? s.mid(1) : "-" + s);
                return;
            }
            if (t == "sin") { show(std::sin(cur * M_PI / 180.0)); return; }
            if (t == "cos") { show(std::cos(cur * M_PI / 180.0)); return; }
            if (t == "tan") { show(std::tan(cur * M_PI / 180.0)); return; }
            if (t == "²√x") { if (cur < 0) fail(QStringLiteral("Ongeldige invoer")); else show(std::sqrt(cur)); return; }
            if (t == "x²") { show(cur * cur); return; }
            if (t == "log") { if (cur > 0) show(std::log10(cur)); else fail(QStringLiteral("Ongeldige invoer")); return; }
            if (t == "ln") { if (cur > 0) show(std::log(cur)); else fail(QStringLiteral("Ongeldige invoer")); return; }
            if (t == "10ˣ") { show(std::pow(10.0, cur)); return; }
            if (t == "π") { show(M_PI); return; }
            if (isOpKey) {
                if (!op->isEmpty() && *opJustSet) {
                    *op = t;
                    expr->setText(calcFormat(*acc) + " " + calcOpSymbol(t));
                    return;
                }
                double nextAcc = cur;
                if (!op->isEmpty() && !*fresh) {
                    if (*op == "+") nextAcc = *acc + cur;
                    else if (*op == minus) nextAcc = *acc - cur;
                    else if (*op == "×") nextAcc = *acc * cur;
                    else if (*op == "÷") {
                        if (cur == 0.0) { fail(QStringLiteral("Kan niet delen door nul")); return; }
                        nextAcc = *acc / cur;
                    } else if (*op == "xʸ") nextAcc = std::pow(*acc, cur);
                    show(nextAcc);
                    if (*err) return;
                }
                *acc = nextAcc; *op = t; *fresh = true; *opJustSet = true;
                expr->setText(calcFormat(*acc) + " " + calcOpSymbol(t));
                return;
            }
            if (t == "=") {
                double res = cur;
                bool divByZero = false;
                if (*op == "+") res = *acc + cur;
                else if (*op == minus) res = *acc - cur;
                else if (*op == "×") res = *acc * cur;
                else if (*op == "÷") { divByZero = cur == 0.0; res = divByZero ? 0.0 : *acc / cur; }
                else if (*op == "xʸ") res = std::pow(*acc, cur);
                const QString line = op->isEmpty() ? calcFormat(cur) + " ="
                                                   : calcFormat(*acc) + " " + calcOpSymbol(*op) + " " + calcFormat(cur) + " =";
                expr->setText(line);
                // A failed calculation shows an error and is not added to the history
                if (divByZero) { fail(QStringLiteral("Kan niet delen door nul")); return; }
                show(res);
                if (*err) return;
                if (hist) {
                    hist->insertItem(0, line + "\n" + disp->text());
                    hist->show();
                    if (histEmpty) histEmpty->hide();
                }
                op->clear(); *fresh = true; return;
            }
            // Digits and the decimal comma
            if (*fresh) { disp->setText(t == "," ? "0," : t); *fresh = false; return; }
            if (t == "," && disp->text().contains(',')) return;
            if (disp->text() == "0" && t != ",") disp->setText(t);
            else disp->setText(disp->text() + t);
        });
        grid->addWidget(b, r, c, 1, colSpan);
    };

    int rowOff = 0; // Standaard is the plain Windows 11 grid; xʸ lives in Wetenschappelijk
    if (scientific) {
        const QStringList sci0 = {"sin", "cos", "tan", "π"};
        const QStringList sci1 = {"log", "ln", "xʸ", "10ˣ"};
        for (int c = 0; c < 4; ++c) {
            addBtn(sci0[c], 0, c, "calcOp");
            addBtn(sci1[c], 1, c, "calcOp");
        }
        rowOff = 2;
    }

    // Windows 11 Standard layout: 6 rows x 4 columns
    const QList<QStringList> rows = {
        {"%", "CE", "C", "⌫"},
        {"1/x", "x²", "²√x", "÷"},
        {"7", "8", "9", "×"},
        {"4", "5", "6", minus},
        {"1", "2", "3", "+"},
        {"+/-", "0", ",", "="}
    };
    for (int r = 0; r < rows.size(); ++r) {
        for (int c = 0; c < 4; ++c) {
            const QString &t = rows[r][c];
            const bool isNum = (t.size() == 1 && t.at(0).isDigit()) || t == "+/-" || t == ",";
            addBtn(t, r + rowOff, c, t == "=" ? QStringLiteral("eqBtn") : (isNum ? QStringLiteral("calcNum") : QStringLiteral("calcOp")));
        }
    }
    vl->addLayout(grid, 1);

    // The keyboard presses the same buttons
    const QHash<QString, QStringList> keys = {
        {"⌫", {"Backspace"}}, {"C", {"Escape"}}, {"CE", {"Delete"}}, {"%", {"%"}}, {"÷", {"/"}},
        {"×", {"*"}}, {minus, {"-"}}, {"+", {"+"}}, {",", {",", "."}}, {"+/-", {"F9"}},
        {"=", {"Return", "Enter", "="}}, {"²√x", {"@"}}, {"1/x", {"R"}}, {"x²", {"Q"}}, {"xʸ", {"^", "Y"}}, {"π", {"P"}},
        {"sin", {"S"}}, {"cos", {"O"}}, {"tan", {"T"}}, {"log", {"L"}}, {"ln", {"N"}}};
    for (QPushButton *b : w->findChildren<QPushButton *>()) {
        QStringList mine = keys.value(b->text());
        if (b->text().size() == 1 && b->text().at(0).isDigit())
            mine << b->text();
        for (const QString &key : std::as_const(mine)) {
            auto *sc = new QShortcut(QKeySequence(key), w);
            connect(sc, &QShortcut::activated, b, &QPushButton::click);
        }
    }
    return w;
}

QWidget *CalculatorAppV2::buildProgrammerPage()
{
    auto *w = new QWidget(this);
    auto *vl = new QVBoxLayout(w);
    vl->setSpacing(10);

    auto *in = new QLineEdit("255", w);
    in->setPlaceholderText("Typ decimaal getal (bv. 255) of 0xFF...");
    auto *hexLbl = new QLabel("HEX:  FF", w);
    auto *decLbl = new QLabel("DEC:  255", w);
    auto *octLbl = new QLabel("OCT:  377", w);
    auto *binLbl = new QLabel("BIN:  1111 1111", w);
    for (auto *l : {hexLbl, decLbl, octLbl, binLbl})
        l->setStyleSheet("font-family: monospace; font-size: 14px; font-weight: bold; padding: 6px; border-radius: 6px;");

    auto parseProgValue = [](const QString &txt, bool &ok) -> quint64 {
        const QString s = txt.trimmed();
        ok = false;
        if (s.startsWith("0x", Qt::CaseInsensitive))
            return s.mid(2).toULongLong(&ok, 16);
        if (s.startsWith("0b", Qt::CaseInsensitive))
            return s.mid(2).toULongLong(&ok, 2);
        const qint64 sv = s.toLongLong(&ok, 10);
        if (ok) return static_cast<quint64>(sv);
        return s.toULongLong(&ok, 10);
    };

    auto updateBases = [hexLbl, decLbl, octLbl, binLbl, parseProgValue](const QString &txt) {
        bool ok = false;
        const quint64 uv = parseProgValue(txt, ok);
        if (!ok) return;
        hexLbl->setText("HEX:  " + QString::number(uv, 16).toUpper());
        decLbl->setText("DEC:  " + QString::number(static_cast<qint64>(uv), 10));
        octLbl->setText("OCT:  " + QString::number(uv, 8));
        binLbl->setText("BIN:  " + QString::number(uv, 2));
    };
    connect(in, &QLineEdit::textChanged, w, updateBases);

    auto *bitRow = new QHBoxLayout();
    for (const QString &op : QStringList{"<< 1", ">> 1", "NOT", "0xFF"}) {
        auto *b = new QPushButton(op, w);
        connect(b, &QPushButton::clicked, w, [in, op, parseProgValue] {
            bool ok = false;
            quint64 uv = parseProgValue(in->text(), ok);
            if (!ok) uv = 0ULL;
            if (op == "<< 1") uv <<= 1;
            else if (op == ">> 1") uv >>= 1;
            else if (op == "NOT") uv = ~uv;
            else if (op == "0xFF") uv = 255ULL;
            in->setText(QString::number(static_cast<qint64>(uv)));
        });
        bitRow->addWidget(b);
    }

    // The 64 bits, highest first; a click changes one bit
    auto *bits = new QGridLayout;
    bits->setHorizontalSpacing(1);
    bits->setVerticalSpacing(4);
    QList<QToolButton *> bitButtons;
    for (int i = 0; i < 64; ++i) {
        const int bit = 63 - i;
        auto *b = new QToolButton(w);
        b->setObjectName(QString("calcBit%1").arg(bit));
        b->setText("0");
        b->setFixedSize(16, 22);
        b->setToolTip(QString("Bit %1").arg(bit));
        b->setAccessibleName(b->toolTip());
        connect(b, &QToolButton::clicked, w, [in, bit, parseProgValue] {
            bool ok = false;
            const quint64 uv = parseProgValue(in->text(), ok);
            in->setText(QString::number(static_cast<qint64>((ok ? uv : 0ULL) ^ (1ULL << bit))));
        });
        bits->addWidget(b, i / 16, (i % 16) + (i % 16) / 4); // an empty column between two groups of four
        bitButtons.prepend(b);
    }
    for (int gap : {4, 9, 14})
        bits->setColumnMinimumWidth(gap, 6);
    bits->setColumnStretch(19, 1);
    const auto showBits = [bitButtons, parseProgValue](const QString &txt) {
        bool ok = false;
        const quint64 uv = parseProgValue(txt, ok);
        for (int bit = 0; ok && bit < 64; ++bit)
            bitButtons.at(bit)->setText((uv >> bit) & 1ULL ? "1" : "0");
    };
    connect(in, &QLineEdit::textChanged, w, showBits);
    showBits(in->text());

    vl->addWidget(new QLabel("<b>Programmeur-invoer</b>", w));
    vl->addWidget(in);
    vl->addLayout(bitRow);
    vl->addWidget(hexLbl);
    vl->addWidget(decLbl);
    vl->addWidget(octLbl);
    vl->addWidget(binLbl);
    vl->addLayout(bits);
    vl->addStretch();
    return w;
}

QWidget *CalculatorAppV2::buildConverterPage()
{
    auto *w = new QWidget(this);
    auto *vl = new QVBoxLayout(w);
    vl->setSpacing(10);

    // One page for two modes: setMode() shows the half that belongs to the chosen mode
    auto *units = new QWidget(w);
    units->setObjectName("calcUnits");
    auto *ul = new QVBoxLayout(units);
    ul->setContentsMargins(0, 0, 0, 0);
    ul->addWidget(new QLabel("<b>Eenheden omrekenen</b>", units));
    ul->addWidget(AppExtras::unitConverter(units));
    vl->addWidget(units);
    auto *dates = new QWidget(w);
    dates->setObjectName("calcDates");
    auto *outer = vl;
    vl = new QVBoxLayout(dates);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(10);
    outer->addWidget(dates);
    dates->hide();

    vl->addWidget(new QLabel("<b>Datumberekening (dagen tussen datums)</b>", w));
    auto *d1 = new QDateEdit(QDate::currentDate(), w);
    auto *d2 = new QDateEdit(QDate::currentDate().addDays(30), w);
    d1->setCalendarPopup(true);
    d2->setCalendarPopup(true);
    auto *dRes = new QLabel("Verschil: 30 dagen", w);
    dRes->setStyleSheet("font-size: 14px; font-weight: bold;");
    auto calcDate = [d1, d2, dRes] {
        const qint64 days = qAbs(d1->date().daysTo(d2->date()));
        dRes->setText(QString("Verschil: %1 dagen (%2 weken)").arg(days).arg(days / 7.0, 0, 'f', 1));
    };
    connect(d1, &QDateEdit::dateChanged, w, calcDate);
    connect(d2, &QDateEdit::dateChanged, w, calcDate);
    vl->addWidget(d1);
    vl->addWidget(d2);
    vl->addWidget(dRes);

    vl->addSpacing(12);
    vl->addWidget(new QLabel("<b>Dagen optellen of aftrekken</b>", w));
    auto *from = new QDateEdit(QDate::currentDate(), w);
    from->setCalendarPopup(true);
    from->setAccessibleName("Begindatum");
    auto *amounts = new QHBoxLayout;
    QList<QDoubleSpinBox *> parts;
    for (const char *unit : {" jaar", " mnd", " dgn"}) {
        auto *box = new QDoubleSpinBox(w);
        box->setDecimals(0);
        box->setRange(-9999, 9999);
        box->setSuffix(unit);
        box->setAccessibleName(QString(unit).trimmed());
        amounts->addWidget(box);
        parts << box;
    }
    auto *sum = new QLabel(w);
    sum->setObjectName("calcDateSum");
    sum->setStyleSheet("font-size: 14px; font-weight: bold;");
    const auto addDays = [from, parts, sum] {
        const QDate day = from->date().addYears(int(parts.at(0)->value())).addMonths(int(parts.at(1)->value())).addDays(qint64(parts.at(2)->value()));
        sum->setText(UiTranslate::locale().toString(day, "dddd d MMMM yyyy"));
    };
    connect(from, &QDateEdit::dateChanged, w, addDays);
    for (QDoubleSpinBox *box : std::as_const(parts))
        connect(box, &QDoubleSpinBox::valueChanged, w, addDays);
    addDays();
    vl->addWidget(from);
    vl->addLayout(amounts);
    vl->addWidget(sum);
    outer->addStretch();
    return w;
}

void CalculatorAppV2::setDarkTheme(bool dark)
{
    m_dark = dark;
    // Windows 11 Calculator: mica background, light number keys, subtle operator keys,
    // accent "=" key, 4 px corner radius, 46 px semibold result
    const QString bg = dark ? QStringLiteral("#202020") : QStringLiteral("#f3f3f3");
    const QString text = dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a");
    const QString dim = dark ? QStringLiteral("#c5c5c5") : QStringLiteral("#5f5f5f");
    const QString num = dark ? QStringLiteral("#3b3b3b") : QStringLiteral("#ffffff");
    const QString numHover = dark ? QStringLiteral("#323232") : QStringLiteral("#f6f6f6");
    const QString opKey = dark ? QStringLiteral("#323232") : QStringLiteral("#f9f9f9");
    const QString opHover = dark ? QStringLiteral("#3b3b3b") : QStringLiteral("#fdfdfd");
    const QString pressed = dark ? QStringLiteral("#2b2b2b") : QStringLiteral("#f0f0f0");
    const QString border = dark ? QStringLiteral("rgba(255,255,255,12)") : QStringLiteral("rgba(0,0,0,15)");
    const QString accent = dark ? QStringLiteral("#60cdff") : QStringLiteral("#0067c0");
    const QString accentHover = dark ? QStringLiteral("#5ab9e8") : QStringLiteral("#1975c5");
    const QString accentText = dark ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
    const QString hover = dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)");
    const QString disabled = dark ? QStringLiteral("#6f6f6f") : QStringLiteral("#a0a0a0");
    const QString input = dark ? QStringLiteral("#2d2d2d") : QStringLiteral("#ffffff");
    setStyleSheet(QStringLiteral(
                      "CalculatorAppV2 { background: %1; color: %2; }"
                      "QLabel { color: %2; background: transparent; }"
                      "QLabel#calcModeTitle { font-size: 20px; font-weight: 600; padding-left: 4px; }"
                      "QLabel#calcExpr { color: %3; font-size: 14px; padding: 0px 12px; }"
                      "QLabel#calcDisp { color: %2; font-size: 46px; font-weight: 600; padding: 0px 12px; }"
                      "QToolButton { background: transparent; color: %2; border: none; border-radius: 4px; }"
                      "QToolButton:hover { background: %13; }"
                      "QToolButton:checked { background: %13; }"
                      "QToolButton::menu-indicator { image: none; width: 0px; }"
                      "QPushButton { background: %6; color: %2; border: 1px solid %9; border-radius: 4px; font-size: 15px; padding: 4px 8px; }"
                      "QPushButton:hover { background: %7; }"
                      "QPushButton:pressed { background: %8; color: %3; }"
                      "QPushButton#calcNum { background: %4; font-size: 18px; font-weight: 600; }"
                      "QPushButton#calcNum:hover { background: %5; }"
                      "QPushButton#calcNum:pressed { background: %8; color: %3; }"
                      "QPushButton#eqBtn { background: %10; color: %12; border: none; font-size: 20px; }"
                      "QPushButton#eqBtn:hover { background: %11; }")
                      .arg(bg, text, dim, num, numHover, opKey, opHover, pressed, border)
                      .arg(accent, accentHover, accentText, hover)
                  + QStringLiteral(
                      "QPushButton#calcMem { background: transparent; border: none; font-size: 12px; font-weight: 600; padding: 0px; }"
                      "QPushButton#calcMem:hover { background: %1; }"
                      "QPushButton#calcMem:disabled, QToolButton#calcMemList:disabled { color: %2; }"
                      "QToolButton#calcMemList { font-size: 12px; font-weight: 600; }"
                      "QWidget#calcHistoryPanel { background: %3; border-left: 1px solid %4; }"
                      "QLabel#calcHistoryTitle { font-size: 14px; font-weight: 600; }"
                      "QLabel#calcHistoryEmpty { color: %5; font-size: 13px; }"
                      "QListWidget#calcHistoryList { background: transparent; color: %6; border: none; font-size: 14px; }"
                      "QListWidget#calcHistoryList::item { padding: 8px 6px; border-radius: 4px; }"
                      "QListWidget#calcHistoryList::item:hover { background: %1; }"
                      "QComboBox, QLineEdit, QDoubleSpinBox, QDateEdit { background: %7; color: %6; border: 1px solid %4;"
                      " border-radius: 4px; padding: 6px; }")
                      .arg(hover, disabled, bg, border, dim, text, input)
                  + fluentMenuStyle(dark));
    FluentFont::retint(this, dark);
    retintDrawn(this, dark);
}

// ============================================================================
// 5. StickyNotesApp (Windows 11 Plaknotities: coloured notes, top bar, formatting bar)
// ============================================================================
namespace {
// Windows 11 Sticky Notes colours: stored key (light body colour), name, light header,
// dark body, dark header. Legacy colours from older versions map onto these.
struct StickyColor
{
    const char *body;
    const char *name;
    const char *header;
    const char *darkBody;
    const char *darkHeader;
};
const StickyColor kStickyColors[] = {
    {"#fff7d1", "Geel", "#fff2ab", "#4d4630", "#5c5438"},
    {"#e4f9e0", "Groen", "#cbf1c4", "#33473a", "#3c5545"},
    {"#ffe4f1", "Roze", "#ffcce5", "#4d3441", "#5c3d4e"},
    {"#f2e6ff", "Paars", "#e7cfff", "#423657", "#4e4067"},
    {"#e2f1ff", "Blauw", "#cde9ff", "#2f4154", "#384e64"},
    {"#f3f2f1", "Grijs", "#e0e0e0", "#3b3b3b", "#474747"},
    {"#7a7a7a", "Houtskool", "#686868", "#2b2b2b", "#363636"},
};

int stickyColorIndex(const QString &hex)
{
    const QString h = hex.trimmed().toLower();
    for (int i = 0; i < int(std::size(kStickyColors)); ++i) {
        if (h == QLatin1String(kStickyColors[i].body))
            return i;
    }
    if (h == QLatin1String("#bbf7d0")) return 1;
    if (h == QLatin1String("#fbcfe8")) return 2;
    if (h == QLatin1String("#e9d5ff")) return 3;
    if (h == QLatin1String("#bae6fd")) return 4;
    return 0; // "#fef08a" and anything unknown: yellow
}
} // namespace

// The copy in the folder that the user shares between computers; empty when not used
static QString stickySyncFile()
{
    const QString dir = QSettings("Arento", "ArentoOS").value("stickyNotes/folder").toString();
    return dir.isEmpty() ? QString() : dir + "/plaknotities.json";
}

StickyNotesApp::StickyNotesApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Plaknotities");
    resize(440, 560);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(12, 8, 12, 12);
    vl->setSpacing(8);

    auto *hdr = new QHBoxLayout();
    hdr->setSpacing(4);
    auto *addBtn = makeIconButton(this, "stickyAddNote", "add", "+", "Nieuwe notitie (Ctrl+N)", 16);
    addBtn->setFixedSize(36, 32);
    auto *ttl = new QLabel("Plaknotities", this);
    ttl->setObjectName("stickyTitle");
    hdr->addWidget(addBtn);
    hdr->addStretch();
    hdr->addWidget(ttl);
    hdr->addStretch();
    auto *syncBtn = makeIconButton(this, "stickySync", "more", "…", "Synchroniseren", 16);
    syncBtn->setFixedSize(36, 32);
    syncBtn->setPopupMode(QToolButton::InstantPopup);
    auto *syncMenu = new QMenu(syncBtn);
    QAction *syncOn = syncMenu->addAction("Synchroniseren via een cloudmap…");
    QAction *syncOff = syncMenu->addAction("Niet meer synchroniseren");
    connect(syncMenu, &QMenu::aboutToShow, this, [syncOff] { syncOff->setEnabled(!stickySyncFile().isEmpty()); });
    connect(syncOff, &QAction::triggered, this, [] { QSettings("Arento", "ArentoOS").remove("stickyNotes/folder"); });
    connect(syncOn, &QAction::triggered, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, "Kies een map die tussen je computers wordt gedeeld", QDir::homePath());
        if (dir.isEmpty())
            return;
        QSettings("Arento", "ArentoOS").setValue("stickyNotes/folder", dir);
        // Notes of the other computer join the ones here
        QStringList known;
        for (const QTextEdit *ed : m_notesBox->findChildren<QTextEdit *>())
            known << ed->toPlainText();
        QFile f(stickySyncFile());
        if (f.open(QIODevice::ReadOnly)) {
            for (const auto &v : QJsonDocument::fromJson(f.readAll()).array()) {
                const auto o = v.toObject();
                if (!known.contains(o["text"].toString()))
                    addNoteCard(o["html"].toString(), o["color"].toString(kStickyColors[0].body), false, true);
            }
            f.close();
        }
        saveAllNotes();
    });
    syncBtn->setMenu(syncMenu);
    hdr->addWidget(syncBtn);
    vl->addLayout(hdr);
    m_search = new QLineEdit(this);
    m_search->setObjectName("stickySearch");
    m_search->setPlaceholderText("Zoeken...");
    m_search->setAccessibleName("Zoeken in notities");
    m_search->setClearButtonEnabled(true);
    vl->addWidget(m_search);
    m_noMatch = new QLabel("Geen notities gevonden", this);
    m_noMatch->setObjectName("stickyNoMatch");
    m_noMatch->setAlignment(Qt::AlignCenter);
    m_noMatch->hide();
    vl->addWidget(m_noMatch);
    connect(m_search, &QLineEdit::textChanged, this, &StickyNotesApp::filterNotes);
    auto *findSc = new QShortcut(QKeySequence::Find, this);
    findSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findSc, &QShortcut::activated, m_search, qOverload<>(&QWidget::setFocus));

    auto *scroll = new QScrollArea(this);
    scroll->setObjectName("stickyScroll");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_notesBox = new QWidget(scroll);
    m_notesBox->setObjectName("stickyNotesBox");
    auto *nvl = new QVBoxLayout(m_notesBox);
    nvl->setContentsMargins(0, 0, 0, 0);
    nvl->setSpacing(10);
    nvl->addStretch();
    scroll->setWidget(m_notesBox);
    vl->addWidget(scroll, 1);

    connect(addBtn, &QToolButton::clicked, this, [this] { addNoteCard("", kStickyColors[0].body, true); });
    auto *newSc = new QShortcut(QKeySequence::New, this);
    newSc->setContext(Qt::WidgetWithChildrenShortcut); // two windows must not make Ctrl+N ambiguous
    connect(newSc, &QShortcut::activated, addBtn, &QToolButton::click);

    QByteArray raw = QSettings("Arento", "ArentoOS").value("stickyNotes/json").toByteArray();
    QFile shared(stickySyncFile());
    if (!shared.fileName().isEmpty() && shared.open(QIODevice::ReadOnly)
        && QFileInfo(shared).lastModified().toMSecsSinceEpoch() > QSettings("Arento", "ArentoOS").value("stickyNotes/changed").toLongLong()) {
        const QByteArray newer = shared.readAll(); // changed on another computer
        if (QJsonDocument::fromJson(newer).isArray())
            raw = newer;
    }
    const auto arr = QJsonDocument::fromJson(raw).array();
    if (arr.isEmpty()) {
        addNoteCard("Welkom bij Plaknotities!\nAl je notities worden automatisch bewaard.", kStickyColors[0].body, false);
        addNoteCard("Tip: druk op Win + Shift + S voor het nieuwe Knipprogramma.", kStickyColors[4].body, false);
    } else {
        for (const auto &v : arr) {
            const auto o = v.toObject();
            const QString html = o["html"].toString();
            if (!html.isEmpty())
                addNoteCard(html, o["color"].toString(kStickyColors[0].body), false, true);
            else
                addNoteCard(o["text"].toString(), o["color"].toString(kStickyColors[0].body), false);
        }
    }
    setDarkTheme(false);
}

void StickyNotesApp::addNoteCard(const QString &text, const QString &colorHex, bool save, bool isHtml)
{
    auto *vl = qobject_cast<QVBoxLayout *>(m_notesBox->layout());
    if (!vl) return;
    auto *card = new QFrame(m_notesBox);
    card->setObjectName("stickyNote");
    card->setProperty("noteColor", QString::fromLatin1(kStickyColors[stickyColorIndex(colorHex)].body));
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);

    // Thin top bar: "+" (new note) left, "..." (colours / delete) and close right
    auto *topBar = new QWidget(card);
    topBar->setObjectName("stickyTopBar");
    topBar->setFixedHeight(32);
    auto *top = new QHBoxLayout(topBar);
    top->setContentsMargins(4, 0, 4, 0);
    top->setSpacing(2);
    auto *plus = makeIconButton(topBar, "stickyNoteAdd", "add", "+", "Nieuwe notitie", 14);
    auto *more = makeIconButton(topBar, "stickyNoteMore", "more", "…", "Menu", 14);
    auto *del = makeIconButton(topBar, "stickyNoteClose", "close", "✕", "Notitie verwijderen", 12);
    for (QToolButton *b : {plus, more, del})
        b->setFixedSize(30, 28);
    more->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(more);
    menu->setObjectName("stickyColorMenu");
    for (int i = 0; i < int(std::size(kStickyColors)); ++i) {
        QAction *a = menu->addAction(QString::fromLatin1(kStickyColors[i].name));
        QPixmap sw(14, 14);
        sw.fill(QColor(QString::fromLatin1(kStickyColors[i].header)));
        a->setIcon(QIcon(sw));
        const QString body = QString::fromLatin1(kStickyColors[i].body);
        connect(a, &QAction::triggered, this, [this, card, body] {
            card->setProperty("noteColor", body);
            applyNoteStyle(card);
            saveAllNotes();
        });
    }
    menu->addSeparator();
    QAction *delAct = menu->addAction("Notitie verwijderen");
    more->setMenu(menu);
    top->addWidget(plus);
    top->addStretch();
    top->addWidget(more);
    top->addWidget(del);
    connect(plus, &QToolButton::clicked, this, [this] { addNoteCard("", kStickyColors[0].body, true); });
    auto removeCard = [this, card] {
        // Save right away: closing the app before a deferred save would bring the note back
        card->setProperty("noteRemoved", true);
        card->hide();
        saveAllNotes();
        card->deleteLater();
    };
    connect(del, &QToolButton::clicked, this, removeCard);
    connect(delAct, &QAction::triggered, this, removeCard);

    auto *ed = new QTextEdit(card);
    ed->setObjectName("stickyEditor");
    ed->setAcceptRichText(true);
    ed->setPlaceholderText("Notitie maken...");
    ed->setFixedHeight(110);
    if (isHtml)
        ed->setHtml(text);
    else
        ed->setPlainText(text);
    connect(ed, &QTextEdit::textChanged, this, &StickyNotesApp::saveAllNotes);

    // Formatting bar: Vet, Cursief, Onderstrepen, Doorhalen, Opsommingstekens, Afbeelding
    auto *fmtBar = new QWidget(card);
    fmtBar->setObjectName("stickyFormatBar");
    fmtBar->setFixedHeight(36);
    auto *fl = new QHBoxLayout(fmtBar);
    fl->setContentsMargins(6, 0, 6, 4);
    fl->setSpacing(2);
    auto mkFmt = [fmtBar, fl](const QString &name, const QString &letter, const QString &tip) {
        auto *b = new QToolButton(fmtBar);
        b->setObjectName(name);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setFixedSize(30, 28);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setText(letter);
        fl->addWidget(b);
        return b;
    };
    auto *bBold = mkFmt("stickyBold", "B", "Vet (Ctrl+B)");
    auto *bItalic = mkFmt("stickyItalic", "I", "Cursief (Ctrl+I)");
    auto *bUnder = mkFmt("stickyUnderline", "U", "Onderstrepen (Ctrl+U)");
    auto *bStrike = mkFmt("stickyStrike", "ab", "Doorhalen (Ctrl+T)");
    QFont fb = bBold->font();
    fb.setBold(true);
    bBold->setFont(fb);
    QFont fi = bItalic->font();
    fi.setItalic(true);
    bItalic->setFont(fi);
    QFont fu = bUnder->font();
    fu.setUnderline(true);
    bUnder->setFont(fu);
    QFont fs = bStrike->font();
    fs.setStrikeOut(true);
    bStrike->setFont(fs);
    auto *bList = mkFmt("stickyBullets", QString(), "Opsommingstekens in-/uitschakelen (Ctrl+Shift+L)");
    tagDrawn(bList, "list", 16);
    auto *bImage = mkFmt("stickyImage", QString(), "Afbeelding toevoegen");
    if (!FluentFont::tag(bImage, "image", 16))
        bImage->setText("▣");
    fl->addStretch();

    connect(bBold, &QToolButton::clicked, ed, [ed] {
        QTextCharFormat f;
        f.setFontWeight(ed->fontWeight() >= QFont::Bold ? QFont::Normal : QFont::Bold);
        ed->mergeCurrentCharFormat(f);
    });
    connect(bItalic, &QToolButton::clicked, ed, [ed] {
        QTextCharFormat f;
        f.setFontItalic(!ed->fontItalic());
        ed->mergeCurrentCharFormat(f);
    });
    connect(bUnder, &QToolButton::clicked, ed, [ed] {
        QTextCharFormat f;
        f.setFontUnderline(!ed->fontUnderline());
        ed->mergeCurrentCharFormat(f);
    });
    connect(bStrike, &QToolButton::clicked, ed, [ed] {
        QTextCharFormat f;
        f.setFontStrikeOut(!ed->currentCharFormat().fontStrikeOut());
        ed->mergeCurrentCharFormat(f);
    });
    connect(bList, &QToolButton::clicked, ed, [ed] {
        QTextCursor c = ed->textCursor();
        if (QTextList *list = c.currentList()) {
            // Remove the bullet from the current paragraph
            QTextBlockFormat bf = c.blockFormat();
            list->remove(c.block());
            bf.setIndent(0);
            c.setBlockFormat(bf);
        } else {
            QTextListFormat lf;
            lf.setStyle(QTextListFormat::ListDisc);
            c.createList(lf);
        }
    });
    connect(bImage, &QToolButton::clicked, this, [this, ed] {
        const QString path = QFileDialog::getOpenFileName(this, "Afbeelding toevoegen",
                                                          QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                                                          "Afbeeldingen (*.png *.jpg *.jpeg *.bmp *.gif)");
        if (path.isEmpty())
            return;
        QTextImageFormat img;
        img.setName(QUrl::fromLocalFile(path).toString());
        img.setWidth(qMin(220, QImage(path).width()));
        ed->textCursor().insertImage(img);
    });
    const std::pair<QKeySequence, QToolButton *> fmtKeys[] = {
        {QKeySequence(QKeySequence::Bold), bBold},
        {QKeySequence(QKeySequence::Italic), bItalic},
        {QKeySequence(QKeySequence::Underline), bUnder},
        {QKeySequence(Qt::CTRL | Qt::Key_T), bStrike},
        {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L), bList},
    };
    for (const auto &k : fmtKeys) {
        auto *sc = new QShortcut(k.first, ed);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, k.second, &QToolButton::click);
    }

    cl->addWidget(topBar);
    cl->addWidget(ed);
    cl->addWidget(fmtBar);
    if (save)
        m_search->clear(); // a new note is always visible
    vl->insertWidget(0, card);
    applyNoteStyle(card);
    if (save) saveAllNotes();
}

void StickyNotesApp::filterNotes()
{
    const QString wanted = m_search->text().trimmed();
    int shown = 0;
    const auto cards = m_notesBox->findChildren<QFrame *>("stickyNote", Qt::FindDirectChildrenOnly);
    for (QFrame *card : cards) {
        if (card->property("noteRemoved").toBool())
            continue;
        const auto *ed = card->findChild<QTextEdit *>();
        const bool match = wanted.isEmpty() || (ed && ed->toPlainText().contains(wanted, Qt::CaseInsensitive));
        card->setVisible(match);
        shown += match ? 1 : 0;
    }
    m_noMatch->setVisible(!wanted.isEmpty() && shown == 0);
}

void StickyNotesApp::applyNoteStyle(QWidget *card)
{
    if (!card)
        return;
    const StickyColor &c = kStickyColors[stickyColorIndex(card->property("noteColor").toString())];
    const bool charcoal = QLatin1String(c.name) == QLatin1String("Houtskool");
    const bool lightText = m_dark || charcoal;
    const QString body = QString::fromLatin1(m_dark ? c.darkBody : c.body);
    const QString header = QString::fromLatin1(m_dark ? c.darkHeader : c.header);
    const QString text = lightText ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a");
    const QString hover = lightText ? QStringLiteral("rgba(255,255,255,24)") : QStringLiteral("rgba(0,0,0,14)");
    card->setStyleSheet(QStringLiteral(
                            "QFrame#stickyNote { background: %1; border-radius: 8px; border: 1px solid rgba(0,0,0,20); }"
                            "QWidget#stickyTopBar { background: %2; border-top-left-radius: 8px; border-top-right-radius: 8px; }"
                            "QWidget#stickyFormatBar { background: transparent; }"
                            "QTextEdit#stickyEditor { background: transparent; color: %3; border: none; font-size: 14px; padding: 4px 8px; }"
                            "QToolButton { background: transparent; color: %3; border: none; border-radius: 4px; font-size: 14px; }"
                            "QToolButton:hover { background: %4; }"
                            "QToolButton::menu-indicator { image: none; width: 0px; }")
                            .arg(body, header, text, hover)
                        + fluentMenuStyle(m_dark));
    FluentFont::retint(card, lightText);
    retintDrawn(card, lightText);
}

void StickyNotesApp::saveAllNotes()
{
    auto *vl = qobject_cast<QVBoxLayout *>(m_notesBox->layout());
    if (!vl) return;
    QJsonArray arr;
    for (int i = 0; i < vl->count(); ++i) {
        QWidget *card = vl->itemAt(i)->widget();
        // Only removed notes are skipped: a card just added to the open window is still hidden
        // until Qt shows it (queued), but must be saved right away
        if (!card || card->property("noteRemoved").toBool())
            continue;
        if (auto *ed = card->findChild<QTextEdit *>()) {
            QJsonObject o;
            o["text"] = ed->toPlainText();
            o["html"] = ed->toHtml();
            const QString col = card->property("noteColor").toString();
            o["color"] = col.isEmpty() ? QString::fromLatin1(kStickyColors[0].body) : col;
            arr.append(o);
        }
    }
    const QByteArray json = QJsonDocument(arr).toJson(QJsonDocument::Compact);
    QSettings("Arento", "ArentoOS").setValue("stickyNotes/json", json);
    if (const QString file = stickySyncFile(); !file.isEmpty()) {
        QSaveFile out(file);
        if (out.open(QIODevice::WriteOnly) && out.write(json) == json.size())
            out.commit();
        QSettings("Arento", "ArentoOS").setValue("stickyNotes/changed", QDateTime::currentMSecsSinceEpoch());
    }
}

void StickyNotesApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(QStringLiteral(
                      "StickyNotesApp { background: %1; color: %2; }"
                      "QScrollArea, QWidget#stickyNotesBox { background: transparent; }"
                      "QLabel#stickyTitle { color: %2; font-size: 14px; font-weight: 600; }"
                      "QToolButton#stickyAddNote, QToolButton#stickySync { background: transparent; border: none; border-radius: 4px; color: %2; }"
                      "QToolButton#stickySync::menu-indicator { image: none; width: 0px; }"
                      "QToolButton#stickyAddNote:hover, QToolButton#stickySync:hover { background: %3; }"
                      "QLabel#stickyNoMatch { color: %2; }"
                      "QLineEdit#stickySearch { background: %4; color: %2; border: 1px solid %5; border-radius: 4px; padding: 6px 8px; }")
                      .arg(dark ? QStringLiteral("#202020") : QStringLiteral("#f3f3f3"),
                           dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a"),
                           dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)"),
                           dark ? QStringLiteral("#2d2d2d") : QStringLiteral("#ffffff"),
                           dark ? QStringLiteral("#3a3a3a") : QStringLiteral("#e5e5e5")));
    if (auto *sync = findChild<QToolButton *>("stickySync", Qt::FindDirectChildrenOnly))
        sync->setIcon(WinIcons::fluentGlyph("more", 16, dark ? QColor("#ffffff") : QColor("#1a1a1a")));
    if (auto *add = findChild<QToolButton *>("stickyAddNote", Qt::FindDirectChildrenOnly))
        FluentFont::retint(add, dark);
    for (QFrame *card : m_notesBox->findChildren<QFrame *>("stickyNote", Qt::FindDirectChildrenOnly))
        applyNoteStyle(card);
}

// ============================================================================
// 6. SoundRecorderApp (Windows 11 Geluidsrecorder: list pane, timer, round record button)
// ============================================================================
class SoundRecorderApp::WaveWidget : public QWidget
{
public:
    explicit WaveWidget(QWidget *parent = nullptr) : QWidget(parent) { setFixedHeight(84); }
    void setRecording(bool on) { m_rec = on; if (!on) m_bars.clear(); update(); }
    void setDark(bool dark) { m_dark = dark; update(); }
    // One new bar with the volume (0 to 1) of the last moment
    void pulse(double level)
    {
        m_bars.append(0.05 + 0.95 * std::sqrt(qBound(0.0, level, 1.0))); // soft speech stays visible
        if (m_bars.size() > 44) m_bars.removeFirst();
        update();
    }
    // A finished recording: its volumes, the marks and the position, all from 0 to 1
    std::function<void(double)> onSeek;
    void setPeaks(const QList<float> &peaks) { m_peaks = peaks; update(); }
    void setMarks(const QList<double> &marks) { m_marks = marks; update(); }
    void setPosition(double position) { m_position = position; update(); }
protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (m_rec || m_peaks.isEmpty() || !onSeek)
            return;
        double at = qBound(0.0, (e->position().x() - 12) / qMax(1.0, width() - 24.0), 1.0);
        for (double mark : std::as_const(m_marks)) { // a click close to a mark means that mark
            if (std::abs(mark - at) * (width() - 24) < 7)
                at = mark;
        }
        onSeek(at);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor accent = m_dark ? QColor("#60cdff") : QColor("#0067c0");
        if (!m_rec && !m_peaks.isEmpty()) {
            const double area = width() - 24.0, step = area / m_peaks.size();
            p.setPen(Qt::NoPen);
            for (int i = 0; i < m_peaks.size(); ++i) {
                const double h = qMax(2.0, std::sqrt(double(m_peaks.at(i))) * (height() - 18));
                p.setBrush(double(i) / m_peaks.size() < m_position ? accent : (m_dark ? QColor(255, 255, 255, 110) : QColor(0, 0, 0, 90)));
                p.drawRoundedRect(QRectF(12 + i * step, (height() - h) / 2.0, qMax(1.0, step - 1), h), 1, 1);
            }
            p.setPen(QPen(m_dark ? QColor("#ffffff") : QColor("#1a1a1a"), 1.5));
            p.drawLine(QPointF(12 + m_position * area, 2), QPointF(12 + m_position * area, height() - 2));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#f7630c"));
            for (double mark : std::as_const(m_marks)) {
                const double x = 12 + mark * area;
                p.drawPolygon(QPolygonF(QList<QPointF>{{x - 5, 0}, {x + 5, 0}, {x, 8}}));
            }
            return;
        }
        if (m_bars.isEmpty()) {
            // Idle: a thin centre line like Windows 11 Sound Recorder
            p.setPen(QPen(m_dark ? QColor(255, 255, 255, 60) : QColor(0, 0, 0, 45), 1));
            p.drawLine(QPointF(12, height() / 2.0), QPointF(width() - 12, height() / 2.0));
            return;
        }
        p.setPen(Qt::NoPen);
        p.setBrush(m_rec ? (m_dark ? QColor("#ff99a4") : QColor("#c42b1c")) : (m_dark ? QColor("#60cdff") : QColor("#0067c0")));
        const qreal bw = qMax(4.0, (width() - 24.0) / 48.0);
        for (int i = 0; i < m_bars.size(); ++i) {
            const qreal h = m_bars[i] * (height() - 18);
            p.drawRoundedRect(QRectF(12 + i * (bw + 3), (height() - h) / 2.0, bw, h), 2, 2);
        }
    }
private:
    bool m_rec = false;
    bool m_dark = false;
    double m_position = 0;
    QList<float> m_peaks;
    QList<double> m_marks;
    QVector<double> m_bars;
};

SoundRecorderApp::SoundRecorderApp(QWidget *parent)
    : QWidget(parent)
    , m_tick(new QTimer(this))
{
    setWindowTitle("Geluidsrecorder");
    resize(760, 480);
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Left pane: recordings list with the microphone picker at the bottom
    auto *left = new QWidget(this);
    left->setObjectName("recListPane");
    left->setFixedWidth(280);
    auto *lvl = new QVBoxLayout(left);
    lvl->setContentsMargins(8, 8, 8, 8);
    lvl->setSpacing(6);
    m_list = new QListWidget(left);
    m_list->setObjectName("recList");
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setToolTip("Dubbelklik om af te spelen, klik rechts voor meer");
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) { selectRecording(it->data(Qt::UserRole).toString()); });
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *it) {
        selectRecording(it->data(Qt::UserRole).toString());
        if (!m_player)
            togglePlaying();
    });
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const QListWidgetItem *it = m_list->itemAt(pos);
        const QString path = it ? it->data(Qt::UserRole).toString() : QString();
        if (path.isEmpty())
            return;
        const auto report = [self = QPointer<SoundRecorderApp>(this)](const QString &text) {
            if (!self)
                return;
            self->m_statusLbl->setText(text);
            self->refreshRecordings();
        };
        QMenu menu(this);
        connect(menu.addAction("Afspelen"), &QAction::triggered, this, [this, path] {
            stopPlaying();
            selectRecording(path);
            togglePlaying();
        });
        connect(menu.addAction("Openen in een andere app"), &QAction::triggered, this, [path] { QProcess::startDetached("xdg-open", {path}); });
        connect(menu.addAction("Inkorten…"), &QAction::triggered, this, [this, path, report] { AppConnect::trimRecording(path, this, report); });
        connect(menu.addAction("Uitschrijven als tekst"), &QAction::triggered, this, [this, path, report] { AppConnect::transcribeRecording(path, this, report); });
        QMenu *formats = menu.addMenu("Opslaan in een ander formaat");
        for (const QString &format : {QString("mp3"), QString("flac"), QString("ogg")})
            connect(formats->addAction(format.toUpper()), &QAction::triggered, this, [this, path, format, report] { AppConnect::exportRecording(path, format, this, report); });
        menu.exec(m_list->viewport()->mapToGlobal(pos));
    });
    auto *micRow = new QHBoxLayout();
    micRow->setSpacing(6);
    auto *micIcon = new QLabel(left);
    micIcon->setObjectName("recMicIcon");
    if (!FluentFont::tag(micIcon, "mic", 16))
        micIcon->setText("\U0001F399");
    m_micCombo = new QComboBox(left);
    m_micCombo->setObjectName("recMicCombo");
    m_micCombo->setFocusPolicy(Qt::NoFocus);
    // Item data: the PulseAudio/PipeWire source name; empty = the default device
    m_micCombo->addItem("Microfoon (standaardapparaat)", QString());
    m_micCombo->setToolTip("Microfoon");
    m_micCombo->setAccessibleName("Microfoon");
    loadMicrophones();
    micRow->addWidget(micIcon);
    micRow->addWidget(m_micCombo, 1);
    lvl->addWidget(m_list, 1);
    lvl->addLayout(micRow);

    // Main pane: waveform, large timer and the round red record button
    auto *mainPane = new QWidget(this);
    mainPane->setObjectName("recMainPane");
    auto *mvl = new QVBoxLayout(mainPane);
    mvl->setContentsMargins(24, 24, 24, 28);
    mvl->setSpacing(16);
    m_wave = new WaveWidget(mainPane);
    m_wave->setObjectName("recWave");
    m_wave->setAccessibleName("Golfvorm van de opname");
    m_wave->onSeek = [this](double at) {
        const bool playing = m_player != nullptr;
        stopPlaying();
        m_playFrom = at * m_length;
        showPosition();
        if (playing)
            togglePlaying();
    };
    m_playBtn = makeIconButton(mainPane, "recPlay", "play", "▶", "Afspelen", 18);
    m_markBtn = makeIconButton(mainPane, "recMark", "pin", "⚑", "Markering toevoegen (Ctrl+M)", 18);
    for (QToolButton *b : {m_playBtn, m_markBtn}) {
        b->setFixedSize(40, 36);
        b->setEnabled(false);
    }
    connect(m_playBtn, &QToolButton::clicked, this, &SoundRecorderApp::togglePlaying);
    connect(m_markBtn, &QToolButton::clicked, this, &SoundRecorderApp::addMark);
    auto *markSc = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_M), this);
    markSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(markSc, &QShortcut::activated, m_markBtn, &QToolButton::click);
    m_level = new QTimer(this);
    m_level->setInterval(100);
    connect(m_level, &QTimer::timeout, this, [this] {
        if (!m_proc) {
            showPosition();
            return;
        }
        // The new part of the WAV file (44 bytes of header, then 16-bit samples)
        QFile f(m_currentFile);
        if (!f.open(QIODevice::ReadOnly))
            return;
        const qint64 end = f.size() & ~qint64(1);
        if (end - qMax<qint64>(44, m_levelAt) < 512)
            return;
        f.seek(qMax(qMax<qint64>(44, m_levelAt), end - 38400));
        m_levelAt = end;
        m_wave->pulse(AppTools::wavePeaks(f.read(38400), 1).value(0));
    });
    m_timerLbl = new QLabel("00:00", mainPane);
    m_timerLbl->setObjectName("recTimer");
    m_timerLbl->setAlignment(Qt::AlignCenter);
    auto *recBtn = new RoundCaptureButton("record", 72, mainPane);
    recBtn->setObjectName("recRecordBtn");
    recBtn->setToolTip("Opname starten (Ctrl+R)");
    recBtn->setAccessibleName("Opnemen");
    m_recBtn = recBtn;
    connect(m_recBtn, &QAbstractButton::clicked, this, &SoundRecorderApp::toggleRecording);
    auto *recSc = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_R), this);
    recSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(recSc, &QShortcut::activated, this, &SoundRecorderApp::toggleRecording);

    mvl->addStretch(2);
    mvl->addWidget(m_timerLbl);
    mvl->addWidget(m_wave);
    auto *playRow = new QHBoxLayout;
    playRow->addStretch();
    playRow->addWidget(m_playBtn);
    playRow->addWidget(m_markBtn);
    playRow->addStretch();
    mvl->addLayout(playRow);
    mvl->addStretch(3);
    mvl->addWidget(m_recBtn, 0, Qt::AlignHCenter);
    // Why a recording ended on its own (e.g. the microphone was disconnected)
    m_statusLbl = new QLabel(mainPane);
    m_statusLbl->setObjectName("recStatus");
    m_statusLbl->setAlignment(Qt::AlignCenter);
    m_statusLbl->setWordWrap(true);
    mvl->addWidget(m_statusLbl);

    root->addWidget(left);
    root->addWidget(mainPane, 1);

    connect(m_tick, &QTimer::timeout, this, [this] {
        ++m_seconds;
        m_timerLbl->setText(QString("%1:%2").arg(m_seconds / 60, 2, 10, QChar('0')).arg(m_seconds % 60, 2, 10, QChar('0')));
    });
    refreshRecordings();
    setDarkTheme(false);
}

void SoundRecorderApp::selectRecording(const QString &path)
{
    if (m_proc || path.isEmpty() || (path == m_selected && m_length > 0))
        return;
    stopPlaying();
    m_selected = path;
    m_length = 0;
    m_playFrom = 0;
    m_marks.clear();
    const auto saved = QSettings("Arento", "ArentoOS").value("recorder/marks").toMap().value(path).toList();
    for (const QVariant &mark : saved)
        m_marks << mark.toDouble();
    m_wave->setPeaks({});
    m_playBtn->setEnabled(true);
    m_statusLbl->setText(QFileInfo(path).completeBaseName());
    showPosition();
    auto dir = std::make_shared<QTemporaryDir>(); // lives until the sound was read
    const QString raw = dir->filePath("golf.raw");
    AsyncProc::run("ffmpeg", {"-nostdin", "-v", "error", "-i", "file:" + path, "-ac", "1", "-ar", "4000", "-f", "s16le", raw}, this,
                   [this, dir, raw, path](int code, const QString &, const QString &) {
        QFile f(raw);
        if (path != m_selected || m_proc || code != 0 || !f.open(QIODevice::ReadOnly))
            return; // without ffmpeg it can still be played, only without the picture
        const QByteArray pcm = f.readAll();
        m_length = pcm.size() / 2 / 4000.0;
        m_wave->setPeaks(AppTools::wavePeaks(pcm, 160));
        m_markBtn->setEnabled(m_length > 0);
        showPosition();
    }, 60000);
}

double SoundRecorderApp::playPosition() const
{
    const double now = m_playFrom + (m_player ? double(m_clock.elapsed()) / 1000.0 : 0.0);
    return m_length > 0 ? qMin(now, m_length) : now;
}

void SoundRecorderApp::showPosition()
{
    const int now = int(playPosition());
    m_timerLbl->setText(QString("%1:%2").arg(now / 60, 2, 10, QChar('0')).arg(now % 60, 2, 10, QChar('0')));
    QList<double> marks;
    for (double mark : std::as_const(m_marks)) {
        if (m_length > 0)
            marks << mark / m_length;
    }
    m_wave->setMarks(marks);
    m_wave->setPosition(m_length > 0 ? playPosition() / m_length : 0);
}

void SoundRecorderApp::togglePlaying()
{
    if (m_player) { // pause: the next time it goes on from here
        const double at = playPosition();
        stopPlaying();
        m_playFrom = at;
        showPosition();
        return;
    }
    if (m_selected.isEmpty() || m_proc)
        return;
    if (m_length > 0 && m_playFrom > m_length - 0.1)
        m_playFrom = 0;
    const QString from = QString::number(m_playFrom, 'f', 2);
    m_player = new QProcess(this);
    QProcess *proc = m_player;
    connect(proc, &QProcess::finished, this, [this, proc] {
        if (m_player != proc)
            return;
        stopPlaying();
        m_playFrom = 0;
        showPosition();
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError error) {
        if (m_player != proc || error != QProcess::FailedToStart)
            return;
        stopPlaying();
        m_statusLbl->setText("Installeer 'mpv' om opnames hier af te spelen.");
    });
    m_clock.start();
    m_level->start();
    m_playBtn->setToolTip("Pauze");
    m_playBtn->setAccessibleName("Pauze");
    FluentFont::tag(m_playBtn, "pause", 18);
    FluentFont::retint(this, m_dark);
    if (!QStandardPaths::findExecutable("mpv").isEmpty())
        proc->start("mpv", {"--no-terminal", "--no-video", "--start=" + from, "--", m_selected});
    else
        proc->start("ffplay", {"-nodisp", "-autoexit", "-loglevel", "quiet", "-ss", from, "-i", "file:" + m_selected});
}

void SoundRecorderApp::stopPlaying()
{
    if (!m_player)
        return;
    QProcess *proc = m_player;
    m_player = nullptr;
    proc->disconnect(this);
    proc->setParent(nullptr); // closing the window does not have to wait for it
    if (proc->state() == QProcess::NotRunning) {
        proc->deleteLater();
    } else {
        connect(proc, &QProcess::finished, proc, &QObject::deleteLater);
        QTimer::singleShot(1000, proc, &QProcess::kill);
        proc->terminate();
    }
    m_level->stop();
    m_playBtn->setToolTip("Afspelen");
    m_playBtn->setAccessibleName("Afspelen");
    FluentFont::tag(m_playBtn, "play", 18);
    FluentFont::retint(this, m_dark);
}

void SoundRecorderApp::addMark()
{
    const double at = m_proc ? double(m_clock.elapsed()) / 1000.0 : playPosition();
    m_marks << at;
    std::sort(m_marks.begin(), m_marks.end());
    m_statusLbl->setText(QString("Markering %1 toegevoegd").arg(m_marks.size()));
    if (m_proc)
        return; // kept when the recording stops
    saveMarks(m_selected);
    showPosition();
}

void SoundRecorderApp::saveMarks(const QString &path) const
{
    QSettings settings("Arento", "ArentoOS");
    QVariantMap all = settings.value("recorder/marks").toMap();
    for (const QString &file : all.keys()) { // recordings that were deleted
        if (!QFileInfo::exists(file))
            all.remove(file);
    }
    QVariantList marks;
    for (double mark : m_marks)
        marks << mark;
    if (!marks.isEmpty())
        all.insert(path, marks);
    settings.setValue("recorder/marks", all);
}

SoundRecorderApp::~SoundRecorderApp()
{
    stopPlaying();
    if (m_proc) {
        m_proc->disconnect(this); // no "recording stopped" handling while being destroyed
        stopRecorderDetached(m_proc, StopSignal::Terminate, 1500);
        m_proc = nullptr;
    }
}

void SoundRecorderApp::resetRecordingUi()
{
    m_tick->stop();
    m_level->stop();
    m_wave->setRecording(false);
    if (!m_marks.isEmpty())
        saveMarks(m_currentFile);
    m_marks.clear();
    m_markBtn->setEnabled(false);
    m_recBtn->setProperty("active", false);
    m_recBtn->setAccessibleName("Opnemen");
    m_recBtn->setToolTip("Opname starten (Ctrl+R)");
    m_recBtn->update();
}

void SoundRecorderApp::toggleRecording()
{
    if (m_proc) {
        // Stopped by the user: no "recording stopped" message from finished()
        QProcess *old = m_proc;
        old->disconnect(this);
        m_proc = nullptr;
        resetRecordingUi();
        if (old->state() == QProcess::NotRunning) {
            old->deleteLater();
            refreshRecordings();
            return;
        }
        stopRecorderDetached(old, StopSignal::Terminate, 1500);
        // Also for a recorder that has not created its file yet, which the refresh below cannot see
        connect(old, &QProcess::finished, this, &SoundRecorderApp::refreshRecordings, Qt::UniqueConnection);
        refreshRecordings();
        return;
    }
    stopPlaying();
    m_selected.clear();
    m_length = 0;
    m_playFrom = 0;
    m_marks.clear();
    m_wave->setPeaks({});
    m_playBtn->setEnabled(false);
    m_levelAt = 0;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + "/Opnames";
    QDir().mkpath(dir);
    const QString stem = QDir(dir).filePath("Opname_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
    QString path = stem + ".wav";
    for (int n = 2; QFileInfo::exists(path) || path == m_currentFile; ++n)
        path = stem + QString("-%1.wav").arg(n);
    m_currentFile = path;
    m_proc = new QProcess(this);
    // The recorder can end on its own (microphone gone, program missing or crashed): then the
    // stopped state returns and the user is told; no other microphone is picked silently
    QProcess *proc = m_proc;
    auto ended = [this, proc](const QString &message) {
        if (m_proc != proc)
            return;
        m_proc = nullptr;
        proc->disconnect(this);
        proc->deleteLater();
        resetRecordingUi();
        m_statusLbl->setText(message);
        refreshRecordings();
    };
    connect(proc, &QProcess::finished, this, [ended](int, QProcess::ExitStatus) {
        ended(QStringLiteral("De opname is gestopt. Controleer de microfoon en start opnieuw."));
    });
    connect(proc, &QProcess::errorOccurred, this, [ended, proc](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            ended(QStringLiteral("De opname kon niet worden gestart (pw-record of arecord ontbreekt)."));
        else if (proc->state() == QProcess::NotRunning)
            ended(QStringLiteral("De opname is gestopt. Controleer de microfoon en start opnieuw."));
    });
    const QString source = m_micCombo ? m_micCombo->currentData().toString() : QString();
    if (!QStandardPaths::findExecutable("pw-record").isEmpty()) {
        QStringList args;
        if (!source.isEmpty())
            args << "--target" << source;
        m_proc->start("pw-record", args << m_currentFile);
    } else if (!source.isEmpty()) {
        // ALSA's pulse plugin records from the source named in PULSE_SOURCE
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("PULSE_SOURCE", source);
        m_proc->setProcessEnvironment(env);
        m_proc->start("arecord", {"-D", "pulse", "-f", "cd", m_currentFile});
    } else {
        m_proc->start("arecord", {"-f", "cd", m_currentFile});
    }
    if (!m_proc)
        return; // could not start: ended() already restored the stopped state
    m_statusLbl->clear();
    m_seconds = 0;
    m_timerLbl->setText("00:00");
    m_wave->setRecording(true);
    m_recBtn->setProperty("active", true);
    m_recBtn->setAccessibleName("Stoppen");
    m_recBtn->setToolTip("Opname stoppen (Ctrl+R)");
    m_recBtn->update();
    m_tick->start(1000);
    m_clock.start();
    m_level->start();
    m_markBtn->setEnabled(true);
}

void SoundRecorderApp::loadMicrophones()
{
    // Lists the capture sources (no monitors of outputs) via pactl, which works on
    // PulseAudio and PipeWire; without pactl only the default device is offered.
    if (QStandardPaths::findExecutable("pactl").isEmpty())
        return;
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        if (status != QProcess::NormalExit || code != 0 || !m_micCombo)
            return;
        QString name;
        const QStringList lines = QString::fromUtf8(p->readAllStandardOutput()).split('\n');
        for (const QString &raw : lines) {
            const QString line = raw.trimmed();
            if (line.startsWith(QLatin1String("Name:"))) {
                name = line.mid(5).trimmed();
            } else if (line.startsWith(QLatin1String("Description:")) && !name.isEmpty()) {
                if (!name.endsWith(QLatin1String(".monitor")) && m_micCombo->findData(name) < 0)
                    m_micCombo->addItem(line.mid(12).trimmed(), name);
                name.clear();
            }
        }
    });
    connect(p, &QProcess::errorOccurred, p, &QObject::deleteLater);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C"); // English field names
    p->setProcessEnvironment(env);
    p->start("pactl", {"list", "sources"});
}

void SoundRecorderApp::refreshRecordings()
{
    m_list->clear();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + "/Opnames";
    for (const QFileInfo &fi : QDir(dir).entryInfoList({"*.wav", "*.mp3", "*.flac", "*.ogg"}, QDir::Files, QDir::Time)) {
        const QString path = fi.absoluteFilePath();
        if (m_proc && path == m_currentFile)
            continue; // being recorded: cannot be played yet
        if (QProcess *writing = recorderStillWriting(path)) {
            // Every window that leaves the file out refreshes when it is finished
            connect(writing, &QProcess::finished, this, &SoundRecorderApp::refreshRecordings,
                    Qt::UniqueConnection);
            continue;
        }
        auto *it = new QListWidgetItem(QString("%1\n%2  •  %3 kB")
                                           .arg(fi.completeBaseName(),
                                                fi.lastModified().toString("d-M-yyyy HH:mm"))
                                           .arg(qMax<qint64>(1, fi.size() / 1024)),
                                       m_list);
        it->setData(Qt::UserRole, fi.absoluteFilePath());
        it->setToolTip(fi.fileName());
    }
}

void SoundRecorderApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    const QString bg = dark ? QStringLiteral("#202020") : QStringLiteral("#f3f3f3");
    const QString pane = dark ? QStringLiteral("#272727") : QStringLiteral("#fbfbfb");
    const QString text = dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a");
    const QString line = dark ? QStringLiteral("#3a3a3a") : QStringLiteral("#e5e5e5");
    const QString hover = dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)");
    const QString sel = dark ? QStringLiteral("rgba(255,255,255,24)") : QStringLiteral("rgba(0,0,0,16)");
    const QString control = dark ? QStringLiteral("#2d2d2d") : QStringLiteral("#ffffff");
    setStyleSheet(QStringLiteral(
                      "SoundRecorderApp { background: %1; color: %3; }"
                      "QWidget#recListPane { background: %2; border-right: 1px solid %4; }"
                      "QWidget#recMainPane { background: %1; }"
                      "QLabel { color: %3; background: transparent; }"
                      "QLabel#recTimer { font-size: 48px; font-weight: 300; }"
                      "QToolButton { background: transparent; color: %3; border: none; border-radius: 4px; }"
                      "QToolButton:hover { background: %5; }"
                      "QListWidget#recList { background: transparent; color: %3; border: none; font-size: 13px; }"
                      "QListWidget#recList::item { padding: 8px 10px; border-radius: 4px; }"
                      "QListWidget#recList::item:hover { background: %5; }"
                      "QListWidget#recList::item:selected { background: %6; color: %3; }"
                      "QComboBox#recMicCombo { background: %7; color: %3; border: 1px solid %4; border-radius: 4px; padding: 5px 8px; }"
                      "QComboBox#recMicCombo QAbstractItemView { background: %7; color: %3; selection-background-color: %6; selection-color: %3; }"
                      "QToolTip { color: %3; background: %2; border: 1px solid %4; }")
                      .arg(bg, pane, text, line, hover, sel, control));
    m_wave->setDark(dark);
    m_recBtn->setProperty("dark", dark);
    m_recBtn->update();
    FluentFont::retint(this, dark);
}

// ============================================================================
// 7. DiskManagerApp (Schijfbeheer: lsblk partities + USB formatteren)
// ============================================================================
static qint64 jsonBytes(const QJsonValue &v)
{
    return v.isString() ? v.toString().toLongLong() : qint64(v.toDouble());
}

static QString diskSize(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes, bytes >= 1024LL * 1024 * 1024 ? 1 : 0, QLocale::DataSizeTraditionalFormat);
}

// "Systeem" or "Partitie 3", instead of the device name of Linux
static QString partitionLabel(const QJsonObject &part)
{
    const QString mount = part["mountpoint"].toString();
    if (mount == "/")
        return QStringLiteral("Systeem");
    if (mount.startsWith("/boot"))
        return QStringLiteral("Opstarten");
    if (mount == "/home")
        return QStringLiteral("Persoonlijke bestanden");
    if (mount == "[SWAP]" || part["fstype"].toString() == "swap")
        return QStringLiteral("Wisselgeheugen");
    static const QRegularExpression number("(\\d+)$");
    const auto m = number.match(part["name"].toString());
    return m.hasMatch() ? QStringLiteral("Partitie %1").arg(m.captured(1)) : QStringLiteral("Volledige schijf");
}

QList<DiskPart> diskParts(const QJsonObject &disk)
{
    const qint64 total = jsonBytes(disk["size"]);
    QList<QPair<qint64, DiskPart>> parts; // by first byte
    const auto children = disk["children"].toArray();
    for (const auto &value : children) {
        const QJsonObject c = value.toObject();
        const QString mount = c["mountpoint"].toString();
        const QString fs = c["fstype"].toString();
        const DiskPart::Kind kind = mount == "/" ? DiskPart::System : fs == "swap" ? DiskPart::Swap : DiskPart::Data;
        parts.append({jsonBytes(c["start"]) * 512, {partitionLabel(c), jsonBytes(c["size"]), kind}});
    }
    std::stable_sort(parts.begin(), parts.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QList<DiskPart> out;
    constexpr qint64 kHole = 16LL * 1024 * 1024; // smaller gaps are alignment
    if (parts.isEmpty() && (!disk["fstype"].toString().isEmpty() || !disk["mountpoint"].toString().isEmpty())) // a disk without partitions, in use as a whole
        return {DiskPart{partitionLabel(disk), total, disk["mountpoint"].toString() == "/" ? DiskPart::System : DiskPart::Data}};
    qint64 at = 0, used = 0;
    for (const auto &[start, part] : std::as_const(parts)) {
        if (start > 0 && start - at > kHole) {
            out << DiskPart{"Niet toegewezen", start - at, DiskPart::Free};
            used += start - at;
        }
        out << part;
        used += part.bytes;
        at = qMax(at, start + part.bytes);
    }
    if (total - used > kHole || out.isEmpty())
        out << DiskPart{"Niet toegewezen", total - used, DiskPart::Free};
    return out;
}

// The layout of a disk, in proportion
class DiskBar : public QWidget
{
public:
    DiskBar(const QList<DiskPart> &parts, QWidget *parent) : QWidget(parent), m_parts(parts)
    {
        setFixedHeight(48);
        QStringList text;
        for (const DiskPart &p : parts)
            text << QString("%1, %2").arg(p.name, diskSize(p.bytes));
        setAccessibleName("Indeling: " + text.join("; "));
        setToolTip(text.join('\n'));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        double total = 0;
        for (const DiskPart &part : m_parts)
            total += double(part.bytes);
        constexpr int gap = 2, least = 28; // a small partition stays visible
        const double room = qMax(1.0, width() - double(gap + least) * m_parts.size() + gap);
        double x = 0;
        for (const DiskPart &part : m_parts) {
            const QRectF r(x, 0, least + (total > 0 ? room * double(part.bytes) / total : 0), height());
            x += r.width() + gap;
            const bool dark = palette().color(QPalette::Window).lightness() < 128;
            const QColor color = part.kind == DiskPart::System ? QColor("#0067c0") : part.kind == DiskPart::Swap ? QColor("#8764b8")
                               : part.kind == DiskPart::Data ? QColor("#0f7b6c") : QColor(128, 128, 128, 50);
            p.setPen(Qt::NoPen);
            p.setBrush(color);
            p.drawRoundedRect(r, 4, 4);
            p.setPen(part.kind != DiskPart::Free || dark ? Qt::white : QColor("#1a1a1a"));
            QFont f = font();
            f.setPixelSize(12);
            p.setFont(f);
            const QRectF inner = r.adjusted(6, 4, -4, -4);
            const QFontMetrics fm(f);
            const QString size = diskSize(part.bytes);
            if (inner.width() >= fm.horizontalAdvance(size))
                p.drawText(inner, Qt::AlignLeft | Qt::AlignVCenter,
                           fm.elidedText(part.name, Qt::ElideRight, int(inner.width())) + '\n' + size);
        }
    }

private:
    QList<DiskPart> m_parts;
};

DiskManagerApp::DiskManagerApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Schijfbeheer");
    resize(780, 520);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(18, 16, 18, 14);
    vl->setSpacing(12);

    auto *hdr = new QHBoxLayout();
    hdr->addWidget(new QLabel("<b style='font-size:18px;'>Schijfbeheer</b>", this));
    hdr->addStretch();
    auto *refBtn = new QPushButton("Vernieuwen", this);
    connect(refBtn, &QPushButton::clicked, this, &DiskManagerApp::refreshDisks);
    hdr->addWidget(refBtn);
    vl->addLayout(hdr);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_listBox = new QWidget(scroll);
    auto *lvl = new QVBoxLayout(m_listBox);
    lvl->setContentsMargins(0, 0, 0, 0);
    lvl->setSpacing(10);
    scroll->setWidget(m_listBox);
    vl->addWidget(scroll, 1);

    m_status = new QLabel(this); // result of the last eject; the scan reports in the list
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    refreshDisks();
    setDarkTheme(false);
}

void DiskManagerApp::refreshDisks()
{
    auto *vl = qobject_cast<QVBoxLayout *>(m_listBox->layout());
    if (!vl) return;
    while (QLayoutItem *it = vl->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }

    // lsblk can be slow (sleeping disks): the cards appear when it has answered; a newer refresh wins
    const int generation = property("disksGen").toInt() + 1;
    setProperty("disksGen", generation);
    auto *note = new QLabel("Schijven laden...", m_listBox);
    vl->addWidget(note);
    AsyncProc::run("lsblk", {"-J", "-b", "-o", "NAME,SIZE,FSTYPE,MOUNTPOINT,MODEL,TYPE,RM,HOTPLUG,START"}, this,
                   [this, generation, note = QPointer<QLabel>(note), vl = QPointer<QVBoxLayout>(vl)](int code, const QString &lsblkOut, const QString &) {
        if (!vl || property("disksGen").toInt() != generation)
            return;
        const auto doc = QJsonDocument::fromJson(lsblkOut.toUtf8());
        if (code != 0 || !doc.object().value("blockdevices").isArray()) {
            if (note)
                note->setText("Schijven laden is mislukt. Probeer het opnieuw.");
            return;
        }
        if (note) {
            note->hide();
            note->deleteLater();
        }
        {
            auto jsonBool = [](const QJsonValue &v) {
                if (v.isBool()) return v.toBool();
                if (v.isDouble()) return v.toInt() != 0;
                const QString s = v.toString().trimmed().toLower();
                return s == "1" || s == "true";
            };
            const auto devs = doc.object().value("blockdevices").toArray();
            int diskNumber = 0;
            for (const auto &dv : devs) {
                const auto d = dv.toObject();
                // Not disks: disk images, compressed memory and empty card readers
                if (d["type"].toString() == "loop" || d["name"].toString().startsWith("zram") || jsonBytes(d["size"]) <= 0) continue;
                const bool diskRemovable = jsonBool(d["rm"]) || jsonBool(d["hotplug"]);
                auto *card = new QWidget(m_listBox);
                card->setObjectName("diskCard");
                auto *cl = new QVBoxLayout(card);
                cl->setContentsMargins(14, 12, 14, 12);
                cl->setSpacing(6);

                const QString model = d["model"].toString().trimmed();
                auto *title = new QLabel(QString("<b>Schijf %1</b>  •  %2  •  %3")
                    .arg(QString::number(diskNumber++), diskSize(jsonBytes(d["size"])), (model.isEmpty() ? QString("Basisschijf") : model).toHtmlEscaped()), card);
                title->setToolTip("/dev/" + d["name"].toString());
                cl->addWidget(title);
                cl->addWidget(new DiskBar(diskParts(d), card));

                auto *partRow = new QHBoxLayout();
                partRow->setSpacing(6);
                const auto children = d["children"].toArray();
                if (children.isEmpty()) {
                    auto *b = new QLabel(QString("Geen partities (%1)").arg(diskSize(jsonBytes(d["size"]))), card);
                    b->setStyleSheet("background: rgba(128,128,128,28); padding: 8px 12px; border-radius: 6px; font-size: 11px;");
                    partRow->addWidget(b, 1);
                } else {
                    for (const auto &cv : children) {
                        const auto c = cv.toObject();
                        const QString mnt = c["mountpoint"].toString();
                        const QString fs = c["fstype"].toString("raw");
                        auto *pb = new QLabel(QString("<b>%1</b><br>%2 • %3%4")
                            .arg(partitionLabel(c), diskSize(jsonBytes(c["size"])), fs, mnt.isEmpty() || mnt == "[SWAP]" ? "" : "<br>" + mnt), card);
                        pb->setToolTip("/dev/" + c["name"].toString());
                        pb->setStyleSheet(mnt == "/"
                            ? "background: rgba(0,103,192,32); border: 1px solid #0067c0; border-radius: 6px; padding: 8px 10px; font-size: 11px;"
                            : "background: rgba(22,163,74,24); border: 1px solid #16a34a; border-radius: 6px; padding: 8px 10px; font-size: 11px;");
                        partRow->addWidget(pb, 1);

                        // UDisks2 Safe Eject only for genuinely removable/hotplug non-system partitions
                        const bool partRemovable = diskRemovable || jsonBool(c["rm"]) || jsonBool(c["hotplug"]);
                        const bool isSystemMount = mnt == "/" || mnt == "[SWAP]" || mnt.startsWith("/boot")
                            || mnt == "/home" || mnt == "/var" || mnt == "/usr" || mnt == "/etc" || mnt == "/opt";
                        if (partRemovable && !mnt.isEmpty() && !isSystemMount) {
                            const QString devPath = "/dev/" + c["name"].toString();
                            auto *ejBtn = new QPushButton("Uitwerpen", card);
                            ejBtn->setFocusPolicy(Qt::NoFocus);
                            QPointer<DiskManagerApp> self(this);
                            QPointer<QPushButton> safeBtn(ejBtn);
                            connect(ejBtn, &QPushButton::clicked, this, [self, safeBtn, devPath] {
                                if (!self) return;
                                if (safeBtn) safeBtn->setEnabled(false);
                                self->m_status->setText("Het station wordt uitgeworpen...");
                                AsyncProc::run("udisksctl", {"unmount", "-b", devPath}, self,
                                               [self, safeBtn, devPath](int code, const QString &, const QString &err) {
                                    if (!self) return;
                                    if (code == 0) {
                                        self->m_status->setText("Je kunt het station nu veilig loskoppelen.");
                                        self->refreshDisks();
                                    } else {
                                        if (safeBtn) safeBtn->setEnabled(true);
                                        self->m_status->setText("Uitwerpen is mislukt: " + err.trimmed());
                                    }
                                });
                            });
                            partRow->addWidget(ejBtn);
                        }
                    }
                }
                cl->addLayout(partRow);
                vl->addWidget(card);
            }
        }
        vl->addStretch();
    }, 5000);
}

void DiskManagerApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(dark
        ? "DiskManagerApp { background: #191919; color: #f3f3f3; } QWidget#diskCard { background: #242428; border: 1px solid #383840; border-radius: 10px; }"
          "QPushButton { background: #2d2d34; color: #f3f3f3; border: 1px solid #40404a; border-radius: 6px; padding: 6px 12px; }"
        : "DiskManagerApp { background: #f3f4f6; color: #1a1a1a; } QWidget#diskCard { background: #ffffff; border: 1px solid #e2e4e9; border-radius: 10px; }"
          "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 6px 12px; }");
}

// ============================================================================
// 8. ArentoTerminalApp (Windows Terminal: tabs in the title bar, profiles, Campbell colours)
// ============================================================================
namespace {
const char kRootProfile[] = "Root shell (sudo)";
const char kDistroProfile[] = "Distrobox (container)";
const char kSshProfile[] = "SSH: ";

// Windows Terminal draws its tabs in the title bar; the selected tab takes the
// terminal background in dark mode.
QString terminalTabStripStyle(bool dark, bool inTitleBar)
{
    const QString stripBg = inTitleBar ? QStringLiteral("transparent") : (dark ? QStringLiteral("#202020") : QStringLiteral("#f3f3f3"));
    const QString text = dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a");
    const QString dim = dark ? QStringLiteral("#c5c5c5") : QStringLiteral("#5f5f5f");
    const QString selected = dark ? QStringLiteral("#0c0c0c") : QStringLiteral("#ffffff");
    const QString hover = dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)");
    const QString press = dark ? QStringLiteral("rgba(255,255,255,24)") : QStringLiteral("rgba(0,0,0,16)");
    return QStringLiteral(
               "QWidget#wtTabStrip { background: %1; }"
               "QTabBar#wtTabBar { background: transparent; border: none; }"
               "QTabBar#wtTabBar::tab { background: transparent; color: %3; border: none;"
               " border-top-left-radius: 8px; border-top-right-radius: 8px;"
               " padding: 0px 6px 0px 12px; margin-right: 2px; height: 34px; min-width: 140px; font-size: 12px; }"
               "QTabBar#wtTabBar::tab:selected { background: %4; color: %2; }"
               "QTabBar#wtTabBar::tab:hover:!selected { background: %5; }"
               "QToolButton#npTabClose { background: transparent; border: none; border-radius: 4px;"
               " color: %3; font-size: 10px; padding: 0px; }"
               "QToolButton#npTabClose:hover { background: %5; color: %2; }"
               "QToolButton#npTabClose:pressed { background: %6; }"
               "QToolButton#wtNewTab, QToolButton#wtProfileBtn { background: transparent; border: none; border-radius: 4px; color: %2; }"
               "QToolButton#wtNewTab:hover, QToolButton#wtProfileBtn:hover { background: %5; }"
               "QToolButton#wtNewTab:pressed, QToolButton#wtProfileBtn:pressed { background: %6; }"
               "QToolButton#wtProfileBtn::menu-indicator { image: none; width: 0px; }")
        .arg(stripBg, text, dim, selected, hover, press)
        + fluentMenuStyle(dark);
}
} // namespace

ArentoTerminalApp::ArentoTerminalApp(const QString &startDir, QWidget *parent)
    : QWidget(parent)
    , m_startDir(startDir.isEmpty() ? QDir::homePath() : startDir)
{
    setWindowTitle("Arento Terminal");
    setProperty("arentoFrameColor", QColor(0x0c, 0x0c, 0x0c)); // no light line around the black
    resize(840, 520);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    // Tab strip: tabs, "+" and the profile dropdown; moves into the WinWindow title bar
    m_tabStrip = new QWidget(this);
    m_tabStrip->setObjectName("wtTabStrip");
    m_tabStrip->setMinimumHeight(40);
    auto *tl = new QHBoxLayout(m_tabStrip.data());
    tl->setContentsMargins(8, 0, 8, 0);
    tl->setSpacing(2);
    m_tabBar = new QTabBar(m_tabStrip.data());
    m_tabBar->setObjectName("wtTabBar");
    m_tabBar->setDrawBase(false);
    m_tabBar->setExpanding(false);
    m_tabBar->setMovable(true);
    m_tabBar->setDocumentMode(true);
    m_tabBar->setElideMode(Qt::ElideRight);
    m_tabBar->setUsesScrollButtons(true);
    m_tabBar->setFocusPolicy(Qt::NoFocus);
    auto *newTabBtn = new QToolButton(m_tabStrip.data());
    newTabBtn->setObjectName("wtNewTab");
    newTabBtn->setFixedSize(32, 32);
    newTabBtn->setFocusPolicy(Qt::NoFocus);
    newTabBtn->setToolTip("Nieuw tabblad (Ctrl+Shift+T)");
    newTabBtn->setAccessibleName("Nieuw tabblad");
    if (!FluentFont::tag(newTabBtn, QStringLiteral("add"), 14))
        newTabBtn->setText("+");
    auto *profileBtn = new QToolButton(m_tabStrip.data());
    profileBtn->setObjectName("wtProfileBtn");
    profileBtn->setFixedSize(28, 32);
    profileBtn->setFocusPolicy(Qt::NoFocus);
    profileBtn->setPopupMode(QToolButton::InstantPopup);
    profileBtn->setToolTip("Een nieuw tabblad openen");
    profileBtn->setAccessibleName("Een nieuw tabblad openen");
    if (!FluentFont::tag(profileBtn, QStringLiteral("chevron_down"), 12))
        profileBtn->setText("˅");
    auto *profiles = new QMenu(profileBtn);
    profiles->setObjectName("wtProfileMenu");
    const QIcon termIcon = FluentFont::icon(QStringLiteral("terminal"), 16, QColor("#7a7a7a"));
    QAction *aBash = profiles->addAction(termIcon, "Bash");
    QAction *aRoot = profiles->addAction(termIcon, QString::fromLatin1(kRootProfile));
    profiles->addSeparator();
    QAction *aDistro = profiles->addAction(termIcon, QString::fromLatin1(kDistroProfile));
    for (const QString &name : {QStringLiteral("Zsh"), QStringLiteral("Fish")}) {
        if (!QStandardPaths::findExecutable(name.toLower()).isEmpty())
            connect(profiles->addAction(termIcon, name), &QAction::triggered, this, [this, name] { addProfileTab(name); });
    }
    connect(profiles->addAction(termIcon, "SSH-verbinding…"), &QAction::triggered, this, [this] {
        const QString host = QInputDialog::getText(this, "SSH-verbinding", "gebruiker@server").trimmed();
        static const QRegularExpression valid("^[A-Za-z0-9_.@:-]+$");
        if (valid.match(host).hasMatch() && !host.startsWith('-'))
            addProfileTab(QLatin1String(kSshProfile) + host);
    });
    profiles->addSeparator();
    // Same keys as Windows Terminal
    auto splitAction = [this, profiles](const QString &text, const QList<QKeySequence> &keys, Qt::Orientation o) {
        connect(profiles->addAction(text + '\t' + keys.first().toString(QKeySequence::NativeText)), &QAction::triggered, this,
                [this, o] { splitActivePane(o); });
        for (const QKeySequence &key : keys) {
            auto *sc = new QShortcut(key, this);
            sc->setContext(Qt::WidgetWithChildrenShortcut);
            connect(sc, &QShortcut::activated, this, [this, o] { splitActivePane(o); });
        }
    };
    splitAction("Venster naast elkaar splitsen", {QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Plus), QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Equal)}, Qt::Horizontal);
    splitAction("Venster onder elkaar splitsen", {QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Minus), QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Underscore)}, Qt::Vertical);
    connect(profiles->addAction("Kleurenschema…"), &QAction::triggered, this, [this] { showColorSchemes(); });
    const auto redraw = [this] {
        for (TerminalView *view : findChildren<TerminalView *>())
            view->viewport()->update();
    };
    connect(profiles->addAction("Achtergrondafbeelding…"), &QAction::triggered, this, [this, redraw] {
        const QString path = QFileDialog::getOpenFileName(this, "Achtergrondafbeelding", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                                                          "Afbeeldingen (*.png *.jpg *.jpeg *.bmp *.webp)");
        if (path.isEmpty())
            return;
        TerminalView::setBackgroundPicture(path);
        redraw();
    });
    connect(profiles->addAction("Geen achtergrondafbeelding"), &QAction::triggered, this, [redraw] {
        TerminalView::setBackgroundPicture(QString());
        redraw();
    });
    QMenu *opacity = profiles->addMenu("Doorzichtigheid van het venster");
    auto *opacities = new QActionGroup(opacity);
    for (int percent : {100, 95, 90, 85, 80, 70}) {
        QAction *a = opacity->addAction(QString("%1%").arg(percent));
        a->setCheckable(true);
        a->setChecked(percent == QSettings("Arento", "ArentoOS").value("terminal/opacity", 100).toInt());
        opacities->addAction(a);
        connect(a, &QAction::triggered, this, [this, percent] {
            QSettings("Arento", "ArentoOS").setValue("terminal/opacity", percent);
            applyOpacity();
        });
    }
    QAction *broadcast = profiles->addAction("Typen in alle deelvensters tegelijk");
    broadcast->setCheckable(true);
    connect(broadcast, &QAction::toggled, this, [this](bool on) { m_broadcast = on; });
    QAction *restore = profiles->addAction("Tabbladen van de vorige keer openen");
    restore->setCheckable(true);
    restore->setChecked(QSettings("Arento", "ArentoOS").value("terminal/restoreTabs", false).toBool());
    connect(restore, &QAction::toggled, this, [this](bool on) {
        QSettings("Arento", "ArentoOS").setValue("terminal/restoreTabs", on);
        saveTabs();
    });
    profiles->addSeparator();
    connect(profiles->addAction("Opdrachtenpalet\tCtrl+Shift+P"), &QAction::triggered, this, &ArentoTerminalApp::showCommandPalette);
    auto *paletteSc = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), this);
    paletteSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(paletteSc, &QShortcut::activated, this, &ArentoTerminalApp::showCommandPalette);
    profileBtn->setMenu(profiles);
    tl->addWidget(m_tabBar.data(), 0, Qt::AlignBottom);
    tl->addWidget(newTabBtn, 0, Qt::AlignVCenter);
    tl->addWidget(profileBtn, 0, Qt::AlignVCenter);
    tl->addStretch(1);

    m_pages = new QStackedWidget(this);
    m_pages->setObjectName("wtPages");
    vl->addWidget(m_tabStrip.data());
    vl->addWidget(m_pages, 1);
    buildFindBar();
    connect(profiles->addAction("Zoeken\tCtrl+Shift+F"), &QAction::triggered, this, [this] {
        m_findBar->show();
        m_findEdit->setFocus();
        m_findEdit->selectAll();
    });
    m_tabBar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tabBar.data(), &QWidget::customContextMenuRequested, this, &ArentoTerminalApp::showTabMenu);

    connect(newTabBtn, &QToolButton::clicked, this, [this] { addProfileTab(QStringLiteral("Bash")); });
    connect(aBash, &QAction::triggered, this, [this] { addProfileTab(QStringLiteral("Bash")); });
    connect(aRoot, &QAction::triggered, this, [this] { addProfileTab(QString::fromLatin1(kRootProfile)); });
    connect(aDistro, &QAction::triggered, this, [this] { addProfileTab(QString::fromLatin1(kDistroProfile)); });
    auto *newSc = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T), this);
    newSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(newSc, &QShortcut::activated, newTabBtn, &QToolButton::click);
    // Ctrl+Shift+W closes the active tab (closeTerminalTab keeps the last one open)
    auto *closeSc = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W), this);
    closeSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(closeSc, &QShortcut::activated, this, [this] {
        if (m_tabBar)
            closeTerminalTab(m_tabBar->currentIndex());
    });
    connect(m_tabBar.data(), &QTabBar::currentChanged, this, [this](int idx) {
        if (!m_tabBar || idx < 0)
            return;
        if (auto *page = m_tabBar->tabData(idx).value<QWidget *>()) {
            m_pages->setCurrentWidget(page);
            if (auto *view = page->findChild<TerminalView *>())
                view->setFocus();
        }
    });

    // A folder was asked for: only that one
    if (!startDir.isEmpty() || !restoreTabs())
        addTerminalTab("Bash", m_startDir);
    // The folders change while you work, so look now and then
    auto *saver = new QTimer(this);
    connect(saver, &QTimer::timeout, this, &ArentoTerminalApp::saveTabs);
    saver->start(5000);
    setDarkTheme(true);
}

void ArentoTerminalApp::saveTabs()
{
    if (!m_tabBar || !QSettings("Arento", "ArentoOS").value("terminal/restoreTabs", false).toBool())
        return;
    QJsonArray tabs;
    for (int i = 0; i < m_tabBar->count(); ++i) {
        const auto *page = m_tabBar->tabData(i).value<QWidget *>();
        const auto *view = page ? page->findChild<TerminalView *>() : nullptr;
        if (!view)
            continue;
        tabs << QJsonObject{{"profile", view->property("profile").toString()}, {"name", m_tabBar->tabText(i)}, {"dir", view->currentDirectory()}};
    }
    const QByteArray json = QJsonDocument(tabs).toJson(QJsonDocument::Compact);
    if (json == m_savedTabs)
        return;
    m_savedTabs = json;
    QSettings("Arento", "ArentoOS").setValue("terminal/tabs", json);
}

bool ArentoTerminalApp::restoreTabs()
{
    const QSettings settings("Arento", "ArentoOS");
    if (!settings.value("terminal/restoreTabs", false).toBool())
        return false;
    const auto tabs = QJsonDocument::fromJson(settings.value("terminal/tabs").toByteArray()).array();
    for (qsizetype i = 0; i < qMin<qsizetype>(tabs.size(), 12); ++i) {
        const QJsonObject tab = tabs.at(i).toObject();
        const QString dir = tab["dir"].toString();
        addTerminalTab(tab["profile"].toString("Bash"), QFileInfo(dir).isDir() ? dir : m_startDir);
        if (const QString name = tab["name"].toString(); !name.isEmpty())
            m_tabBar->setTabText(m_tabBar->count() - 1, name);
    }
    if (!tabs.isEmpty())
        m_tabBar->setCurrentIndex(0);
    return !tabs.isEmpty();
}

void ArentoTerminalApp::applyOpacity()
{
    // Only a window of its own; inside the shell this would be the whole desktop
    const double wanted = qBound(50, QSettings("Arento", "ArentoOS").value("terminal/opacity", 100).toInt(), 100) / 100.0;
    if (auto *win = qobject_cast<WinWindow *>(window()); win && std::abs(win->windowOpacity() - wanted) > 0.01)
        win->setWindowOpacity(wanted);
}

// Every action by name, like Ctrl+Shift+P in Windows Terminal
void ArentoTerminalApp::showCommandPalette()
{
    QList<QPair<QString, std::function<void()>>> commands;
    if (auto *menu = m_tabStrip ? m_tabStrip->findChild<QMenu *>("wtProfileMenu") : nullptr) {
        for (QAction *a : menu->actions()) {
            const QString name = UiTranslate::text(a->text().section('\t', 0, 0));
            if (a->isSeparator() || name == UiTranslate::text("Opdrachtenpalet"))
                continue;
            if (!a->menu()) {
                commands.append({name, [a] { a->trigger(); }});
                continue;
            }
            for (QAction *sub : a->menu()->actions())
                commands.append({name + ": " + UiTranslate::text(sub->text()), [sub] { sub->trigger(); }});
        }
    }
    commands.append({UiTranslate::text("Tabblad sluiten"), [this] { closeTerminalTab(m_tabBar ? m_tabBar->currentIndex() : -1); }});
    for (int i = 0; m_tabBar && i < m_tabBar->count(); ++i)
        commands.append({UiTranslate::text("Naar tabblad") + QString(" %1: %2").arg(i + 1).arg(m_tabBar->tabText(i)), [this, i] {
            if (m_tabBar && i < m_tabBar->count())
                m_tabBar->setCurrentIndex(i);
        }});
    QStringList names;
    for (const auto &c : std::as_const(commands))
        names << c.first;

    QDialog dlg(this);
    dlg.setObjectName("wtPalette");
    dlg.setWindowTitle("Opdrachtenpalet");
    dlg.resize(460, 360);
    auto *vl = new QVBoxLayout(&dlg);
    auto *edit = new QLineEdit(&dlg);
    edit->setPlaceholderText("Typ de naam van een opdracht");
    edit->setAccessibleName("Opdracht zoeken");
    auto *list = new QListWidget(&dlg);
    list->setFocusPolicy(Qt::NoFocus);
    list->setStyleSheet("QListWidget::item { padding: 5px 6px; }");
    vl->addWidget(edit);
    vl->addWidget(list, 1);
    const auto fill = [&names, list](const QString &typed) {
        list->clear();
        for (int i : AppTools::matchCommands(names, typed)) {
            auto *item = new QListWidgetItem(names.at(i), list);
            item->setData(Qt::UserRole, i);
        }
        list->setCurrentRow(0);
    };
    connect(edit, &QLineEdit::textChanged, &dlg, fill);
    connect(edit, &QLineEdit::returnPressed, &dlg, &QDialog::accept);
    connect(list, &QListWidget::itemClicked, &dlg, &QDialog::accept);
    for (int step : {-1, 1}) { // the arrows move through the list while you type
        auto *sc = new QShortcut(QKeySequence(step < 0 ? Qt::Key_Up : Qt::Key_Down), &dlg);
        connect(sc, &QShortcut::activated, list, [list, step] {
            if (list->count() > 0)
                list->setCurrentRow((list->currentRow() + step + list->count()) % list->count());
        });
    }
    fill(QString());
    edit->setFocus();
    if (dlg.exec() == QDialog::Accepted && list->currentItem())
        commands.at(list->currentItem()->data(Qt::UserRole).toInt()).second();
}

int ArentoTerminalApp::tabCount() const
{
    return m_pages ? m_pages->count() : 0;
}

void ArentoTerminalApp::addProfileTab(const QString &profile)
{
    addTerminalTab(profile, m_startDir);
}

void ArentoTerminalApp::addTerminalTab(const QString &profile, const QString &dir)
{
    const bool root = profile == QLatin1String(kRootProfile);
    auto *w = new QWidget(m_pages);
    w->setObjectName("wtPage");
    auto *vl = new QVBoxLayout(w);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    auto *split = new QSplitter(Qt::Horizontal, w);
    split->setChildrenCollapsible(false);
    vl->addWidget(split, 1);
    TerminalView *view = createTerminal(profile, dir, split);
    split->addWidget(view);
    w->setFocusProxy(view);

    connect(view, &TerminalView::titleChanged, this, [this, w](const QString &title) {
        for (int i = 0; m_tabBar && i < m_tabBar->count(); ++i) {
            if (m_tabBar->tabData(i).value<QWidget *>() == w)
                m_tabBar->setTabToolTip(i, title);
        }
    });

    m_pages->addWidget(w);
    if (!m_tabBar) {
        m_pages->setCurrentWidget(w);
        return;
    }
    const int idx = m_tabBar->addTab(profile);
    m_tabBar->setTabData(idx, QVariant::fromValue<QWidget *>(w));
    m_tabBar->setTabToolTip(idx, profile + " — " + dir);
    const QIcon tabIcon = FluentFont::icon(QStringLiteral("terminal"), 16, root ? QColor("#e74856") : QColor("#7a7a7a"));
    if (!tabIcon.isNull())
        m_tabBar->setTabIcon(idx, tabIcon);
    auto *closeBtn = new NotepadTabCloseButton(m_tabBar.data());
    closeBtn->setToolTip("Tabblad sluiten (Ctrl+Shift+W)");
    m_tabBar->setTabButton(idx, QTabBar::RightSide, closeBtn);
    connect(closeBtn, &QToolButton::clicked, this, [this, closeBtn] {
        for (int i = 0; m_tabBar && i < m_tabBar->count(); ++i) {
            if (m_tabBar->tabButton(i, QTabBar::RightSide) == closeBtn) {
                closeTerminalTab(i);
                return;
            }
        }
    });
    m_tabBar->setCurrentIndex(idx);
    m_pages->setCurrentWidget(w);
    view->setFocus();
}

TerminalView *ArentoTerminalApp::createTerminal(const QString &profile, const QString &dir, QWidget *parent)
{
    auto *view = new TerminalView(parent);
    view->setObjectName("wtTerminal");
    view->setAccessibleName(profile);
    view->setProperty("profile", profile);
    const QString shell = QStringLiteral("/bin/bash");
    QStringList command{shell};
    if (profile == QLatin1String(kRootProfile)) // sudo asks for the password inside the terminal; the shell never handles it
        command = QStringList{QStringLiteral("sudo"), QStringLiteral("-s")};
    else if (profile == QLatin1String(kDistroProfile))
        // Never fall back to a host shell under the container label
        command = QStringList{shell, QStringLiteral("-c"),
                              QStringLiteral("if command -v distrobox >/dev/null 2>&1; then exec distrobox enter; fi; "
                                             "echo 'Distrobox is niet geinstalleerd.'; exit 127")};
    else if (profile.startsWith(QLatin1String(kSshProfile)))
        command = QStringList{QStringLiteral("ssh"), QStringLiteral("--"), profile.mid(int(qstrlen(kSshProfile)))};
    else if (profile != QLatin1String("Bash") && !QStandardPaths::findExecutable(profile.toLower()).isEmpty())
        command = QStringList{QStandardPaths::findExecutable(profile.toLower())}; // Zsh, Fish
    if (!view->start(command, dir))
        view->setToolTip("De shell kon niet worden gestart.");
    connect(view, &TerminalView::finished, this, [this, view](int code) { paneFinished(view, code); });
    connect(view, &TerminalView::typed, this, [this, view](const QByteArray &bytes) {
        for (int i = 0; m_broadcast && i < m_pages->count(); ++i) {
            if (!m_pages->widget(i)->isAncestorOf(view))
                continue;
            for (TerminalView *other : m_pages->widget(i)->findChildren<TerminalView *>()) {
                if (other != view)
                    other->send(bytes);
            }
        }
    });
    return view;
}

// Like Windows Terminal: a clean exit closes the pane or tab, anything else stays readable
void ArentoTerminalApp::paneFinished(TerminalView *view, int exitCode)
{
    if (!m_tabBar || exitCode != 0)
        return;
    for (int i = 0; i < m_tabBar->count(); ++i) {
        auto *page = m_tabBar->tabData(i).value<QWidget *>();
        if (!page || !page->isAncestorOf(view))
            continue;
        const auto panes = page->findChildren<TerminalView *>();
        if (panes.size() > 1) {
            TerminalView *other = panes.first() == view ? panes.at(1) : panes.first();
            page->setFocusProxy(other);
            other->setFocus();
            view->hide();
            view->setParent(nullptr); // out of the splitter now; deleted once its signal is handled
            view->deleteLater();
        } else if (m_tabBar->count() > 1) {
            closeTerminalTab(i);
        } else { // later: closing the window destroys the view that is still emitting
            QTimer::singleShot(0, this, &ArentoTerminalApp::closeHostWindow);
        }
        return;
    }
}

void ArentoTerminalApp::splitActivePane(Qt::Orientation orientation)
{
    QWidget *page = m_pages->currentWidget();
    const auto panes = page ? page->findChildren<TerminalView *>() : QList<TerminalView *>();
    if (panes.isEmpty() || panes.size() >= 8)
        return;
    TerminalView *active = panes.first();
    for (TerminalView *p : panes) {
        if (p->hasFocus())
            active = p;
    }
    auto *outer = qobject_cast<QSplitter *>(active->parentWidget());
    if (!outer)
        return;
    QSplitter *target = outer;
    if (outer->count() == 1) {
        outer->setOrientation(orientation);
    } else if (outer->orientation() != orientation) {
        // The pane itself is divided: a splitter of the other direction takes its place
        const int at = outer->indexOf(active);
        const QList<int> sizes = outer->sizes();
        target = new QSplitter(orientation);
        target->setChildrenCollapsible(false);
        outer->insertWidget(at, target);
        target->addWidget(active);
        outer->setSizes(sizes);
    }
    TerminalView *fresh = createTerminal(active->property("profile").toString(), m_startDir, target);
    target->insertWidget(target->indexOf(active) + 1, fresh);
    target->setSizes(QList<int>(target->count(), 1000));
    fresh->show();
    fresh->setFocus();
}

void ArentoTerminalApp::showColorSchemes()
{
    const QStringList names = TerminalView::colorSchemes();
    bool ok = false;
    const QString name = QInputDialog::getItem(this, "Kleurenschema", "Kleuren van de terminal:", names,
                                               qMax(0, int(names.indexOf(TerminalView::colorScheme()))), false, &ok);
    if (!ok)
        return;
    TerminalView::setColorScheme(name);
    for (TerminalView *view : findChildren<TerminalView *>())
        view->viewport()->update();
}

void ArentoTerminalApp::closeHostWindow()
{
    for (QWidget *p = parentWidget(); p; p = p->parentWidget()) {
        if (auto *win = qobject_cast<WinWindow *>(p)) {
            if (win->closeHostTab(this))
                return; // merged window: only our tab goes, the other tabs stay
            if (win->isStandalone())
                win->close();
            else
                emit win->closeRequested(win->id());
            return;
        }
    }
    if (isWindow())
        close();
}

TerminalView *ArentoTerminalApp::activeTerminal() const
{
    QWidget *page = m_pages->currentWidget();
    if (!page)
        return nullptr;
    // With split panes: the one used last
    if (auto *view = qobject_cast<TerminalView *>(page->focusWidget()))
        return view;
    return page->findChild<TerminalView *>();
}

void ArentoTerminalApp::buildFindBar()
{
    m_findBar = new QWidget(this);
    m_findBar->setObjectName("wtFindBar");
    auto *row = new QHBoxLayout(m_findBar);
    row->setContentsMargins(8, 4, 8, 4);
    m_findEdit = new QLineEdit(m_findBar);
    m_findEdit->setObjectName("wtFindEdit");
    m_findEdit->setPlaceholderText("Zoeken");
    m_findEdit->setAccessibleName("Zoeken in de uitvoer");
    m_findStatus = new QLabel(m_findBar);
    auto *up = new QPushButton("Vorige", m_findBar);
    auto *down = new QPushButton("Volgende", m_findBar);
    auto *close = new QPushButton("Sluiten", m_findBar);
    row->addWidget(m_findEdit, 1);
    row->addWidget(m_findStatus);
    row->addWidget(up);
    row->addWidget(down);
    row->addWidget(close);
    layout()->addWidget(m_findBar);
    m_findBar->hide();
    const auto hideBar = [this] {
        m_findBar->hide();
        if (TerminalView *view = activeTerminal())
            view->setFocus();
    };
    connect(up, &QPushButton::clicked, this, [this] { findInTerminal(true); });
    connect(down, &QPushButton::clicked, this, [this] { findInTerminal(false); });
    connect(close, &QPushButton::clicked, this, hideBar);
    // The newest output is at the bottom, so Enter looks upwards like Windows Terminal
    connect(m_findEdit, &QLineEdit::returnPressed, this, [this] { findInTerminal(true); });
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), m_findBar);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, hideBar);
    auto *open = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), this);
    open->setContext(Qt::WidgetWithChildrenShortcut);
    connect(open, &QShortcut::activated, this, [this] {
        m_findBar->show();
        m_findEdit->setFocus();
        m_findEdit->selectAll();
    });
}

void ArentoTerminalApp::findInTerminal(bool backward)
{
    TerminalView *view = activeTerminal();
    if (view && !m_findEdit->text().isEmpty())
        m_findStatus->setText(view->find(m_findEdit->text(), backward) ? QString() : QString("Niet gevonden"));
}

void ArentoTerminalApp::showTabMenu(const QPoint &pos)
{
    const int index = m_tabBar ? m_tabBar->tabAt(pos) : -1;
    if (index < 0)
        return;
    // By page: tabs can move or close while the menu or the dialog is open
    const QPointer<QWidget> page = m_tabBar->tabData(index).value<QWidget *>();
    const auto tabOf = [this, page] {
        for (int i = 0; page && m_tabBar && i < m_tabBar->count(); ++i) {
            if (m_tabBar->tabData(i).value<QWidget *>() == page)
                return i;
        }
        return -1;
    };
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    connect(menu->addAction("Naam van tabblad wijzigen"), &QAction::triggered, this, [this, tabOf] {
        const int now = tabOf();
        if (now < 0)
            return;
        bool ok = false;
        const QString name = QInputDialog::getText(this, "Naam van tabblad wijzigen", "Naam", QLineEdit::Normal, m_tabBar->tabText(now), &ok).trimmed();
        if (const int i = tabOf(); ok && !name.isEmpty() && i >= 0)
            m_tabBar->setTabText(i, name);
    });
    QMenu *colors = menu->addMenu("Kleur");
    const std::pair<const char *, const char *> choices[] = {{"Standaard", ""}, {"Rood", "#e74856"}, {"Oranje", "#f7630c"},
                                                             {"Groen", "#16c60c"}, {"Blauw", "#3b9eff"}, {"Paars", "#b4009e"}};
    for (const auto &choice : choices) {
        const QColor color = *choice.second ? QColor(QLatin1String(choice.second)) : QColor("#7a7a7a");
        const QIcon icon = FluentFont::icon(QStringLiteral("terminal"), 16, color);
        connect(colors->addAction(icon, choice.first), &QAction::triggered, this, [this, tabOf, icon] {
            if (const int i = tabOf(); i >= 0)
                m_tabBar->setTabIcon(i, icon);
        });
    }
    menu->addSeparator();
    connect(menu->addAction("Tabblad sluiten"), &QAction::triggered, this, [this, tabOf] { closeTerminalTab(tabOf()); });
    menu->popup(m_tabBar->mapToGlobal(pos));
}

void ArentoTerminalApp::closeTerminalTab(int index)
{
    // Keep at least one shell open (as before)
    if (!m_tabBar || index < 0 || index >= m_tabBar->count() || m_tabBar->count() <= 1)
        return;
    QWidget *page = m_tabBar->tabData(index).value<QWidget *>();
    m_tabBar->removeTab(index);
    if (page) {
        m_pages->removeWidget(page);
        page->deleteLater();
    }
}

void ArentoTerminalApp::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    embedTabStripInTitleBar();
    applyOpacity();
}

bool ArentoTerminalApp::event(QEvent *e)
{
    // A window merge reparents this widget and deletes the old WinWindow with its title bar:
    // take the tab strip back first (same approach as Kladblok)
    if (e->type() == QEvent::ParentAboutToChange)
        restoreTabStrip();
    return QWidget::event(e);
}

void ArentoTerminalApp::restoreTabStrip()
{
    if (!m_tabStripEmbedded || !m_tabStrip)
        return;
    m_tabStripEmbedded = false;
    QWidget *titleBar = m_tabStrip->parentWidget();
    m_tabStrip->setParent(this);
    if (titleBar) {
        if (auto *caption = titleBar->findChild<QLabel *>(QStringLiteral("titleLabel"), Qt::FindDirectChildrenOnly))
            caption->show();
    }
    if (auto *vl = qobject_cast<QVBoxLayout *>(layout()))
        vl->insertWidget(0, m_tabStrip.data());
    m_tabStrip->setMinimumHeight(40);
    m_tabStrip->show();
    setDarkTheme(m_dark);
}

void ArentoTerminalApp::embedTabStripInTitleBar()
{
    if (m_tabStripEmbedded || !m_tabStrip)
        return;
    auto *win = qobject_cast<WinWindow *>(parentWidget());
    if (!win || win->contentWidget() != this || win->tabCount() != 1)
        return;
    m_tabStripEmbedded = true;
    if (layout())
        layout()->removeWidget(m_tabStrip.data());
    win->setTitleBarContent(m_tabStrip.data());
    m_tabStrip->setMinimumHeight(0);
    m_tabStrip->show();
    setDarkTheme(m_dark);
}

void ArentoTerminalApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    // The terminal body stays Campbell (#0c0c0c / #cccccc) in both themes, like Windows Terminal
    setStyleSheet(QStringLiteral(
        "ArentoTerminalApp { background: #0c0c0c; }"
        "QStackedWidget#wtPages, QWidget#wtPage { background: #0c0c0c; }"
        "QWidget#wtFindBar { background: #2d2d2d; }"
        "QWidget#wtFindBar QLabel { color: #cccccc; }"
        "QWidget#wtFindBar QLineEdit { background: #1a1a1a; color: #ffffff; border: 1px solid #555555; border-radius: 4px; padding: 4px 8px; }"
        "QWidget#wtFindBar QPushButton { background: #3b3b3b; color: #ffffff; border: none; border-radius: 4px; padding: 5px 12px; }"
        "QLabel { background: transparent; }"));
    if (m_tabStrip) {
        m_tabStrip->setStyleSheet(terminalTabStripStyle(dark, m_tabStripEmbedded));
        FluentFont::retint(m_tabStrip.data(), dark);
    }
}

// ============================================================================
// 9. CameraApp (Windows 11 Camera: right control strip with round shutter; V4L2 + ffmpeg)
// ============================================================================
namespace {
// Rule-of-thirds lines over the picture
class CameraGrid : public QWidget
{
public:
    explicit CameraGrid(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        parent->installEventFilter(this);
        resize(parent->size());
    }

protected:
    bool eventFilter(QObject *watched, QEvent *e) override
    {
        if (watched == parentWidget() && e->type() == QEvent::Resize)
            resize(parentWidget()->size());
        return QWidget::eventFilter(watched, e);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setPen(QPen(QColor(255, 255, 255, 140), 1));
        p.drawLines(ProApps3::computeRuleOfThirdsGrid(rect()));
    }
};
} // namespace

CameraApp::CameraApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Camera");
    resize(720, 480);
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Preview area (black, like Windows 11 Camera) with the device picker on top
    auto *view = new QWidget(this);
    view->setObjectName("camView");
    auto *vvl = new QVBoxLayout(view);
    vvl->setContentsMargins(12, 10, 12, 10);
    vvl->setSpacing(8);
    m_devCombo = new QComboBox(view);
    m_devCombo->setObjectName("camDevice");
    m_devCombo->setFocusPolicy(Qt::NoFocus);
    m_devCombo->setToolTip("Camera");
    m_preview = new QLabel("Er is geen camera gevonden.\nSluit een webcam aan om foto's te maken.", view);
    m_preview->setObjectName("camPreview");
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setMinimumSize(320, 240);
    m_status = new QLabel("", view);
    m_status->setObjectName("camStatus");
    m_grid = new CameraGrid(m_preview);
    m_grid->setVisible(QSettings("Arento", "ArentoOS").value("camera/grid", false).toBool());
    vvl->addWidget(m_devCombo, 0, Qt::AlignLeft);
    vvl->addWidget(m_preview, 1);
    vvl->addWidget(m_status);

    // Vertical control strip on the right: switch camera, photo mode, shutter, video mode, gallery
    auto *strip = new QWidget(this);
    strip->setObjectName("camControlStrip");
    strip->setFixedWidth(88);
    auto *svl = new QVBoxLayout(strip);
    svl->setContentsMargins(0, 16, 0, 16);
    svl->setSpacing(12);
    auto *switchBtn = makeIconButton(strip, "camSwitch", "rotate", "↻", "Camera wisselen", 20);
    m_photoModeBtn = makeIconButton(strip, "camPhotoMode", "camera", "Foto", "Fotomodus", 20);
    m_videoModeBtn = makeIconButton(strip, "camVideoMode", "video", "Video", "Videomodus", 20);
    auto *galleryBtn = makeIconButton(strip, "camGallery", "gallery", "▣", "Galerie openen", 20);
    for (QToolButton *b : {switchBtn, m_photoModeBtn, m_videoModeBtn, galleryBtn})
        b->setFixedSize(44, 44);
    m_photoModeBtn->setCheckable(true);
    m_videoModeBtn->setCheckable(true);
    auto *modeGroup = new QButtonGroup(strip);
    modeGroup->setExclusive(true);
    modeGroup->addButton(m_photoModeBtn);
    modeGroup->addButton(m_videoModeBtn);
    m_photoModeBtn->setChecked(true);

    auto *shutter = new RoundCaptureButton("photo", 64, strip);
    shutter->setObjectName("camShutter");
    shutter->setToolTip("Foto maken");
    shutter->setAccessibleName("Foto maken");
    m_shutter = shutter;

    auto *optionsBtn = makeIconButton(strip, "camOptions", "more", "…", "Opties", 20);
    optionsBtn->setFixedSize(44, 44);
    optionsBtn->setPopupMode(QToolButton::InstantPopup);
    auto *options = new QMenu(optionsBtn);
    QAction *gridAct = options->addAction("Rasterlijnen");
    gridAct->setCheckable(true);
    gridAct->setChecked(QSettings("Arento", "ArentoOS").value("camera/grid", false).toBool());
    connect(gridAct, &QAction::toggled, this, [this](bool on) {
        QSettings("Arento", "ArentoOS").setValue("camera/grid", on);
        m_grid->setVisible(on);
    });
    QAction *blurAct = options->addAction("Achtergrond van foto's vervagen");
    blurAct->setCheckable(true);
    connect(blurAct, &QAction::toggled, this, [this](bool on) { m_blurBackground = on; });
    optionsBtn->setMenu(options);
    optionsBtn->setStyleSheet("QToolButton::menu-indicator { image: none; width: 0px; }");

    svl->addWidget(switchBtn, 0, Qt::AlignHCenter);
    svl->addWidget(optionsBtn, 0, Qt::AlignHCenter);
    svl->addStretch(1);
    svl->addWidget(m_photoModeBtn, 0, Qt::AlignHCenter);
    svl->addWidget(m_shutter, 0, Qt::AlignHCenter);
    svl->addWidget(m_videoModeBtn, 0, Qt::AlignHCenter);
    svl->addStretch(1);
    svl->addWidget(galleryBtn, 0, Qt::AlignHCenter);

    root->addWidget(view, 1);
    root->addWidget(strip);

    // Camera access turned off in Instellingen (also from another process) stops a
    // running recording; the check before a new recording stays in toggleVideo().
    m_privacyWatch = new QTimer(this);
    m_privacyWatch->setInterval(1000);
    connect(m_privacyWatch, &QTimer::timeout, this, [this] {
        if (m_videoProc && !m_videoStopping && !QSettings("Arento", "ArentoOS").value("privacy/camera", true).toBool()) {
            stopVideo();
            m_status->setText("Cameratoegang is uitgeschakeld: de video-opname wordt gestopt.");
        }
    });

    connect(m_shutter, &QAbstractButton::clicked, this, [this] {
        if (m_videoMode || m_videoProc)
            toggleVideo();
        else
            capturePhoto();
    });
    connect(m_photoModeBtn, &QToolButton::clicked, this, [this] { setVideoMode(false); });
    connect(m_videoModeBtn, &QToolButton::clicked, this, [this] { setVideoMode(true); });
    connect(switchBtn, &QToolButton::clicked, this, [this] {
        if (m_devCombo->count() > 1)
            m_devCombo->setCurrentIndex((m_devCombo->currentIndex() + 1) % m_devCombo->count());
    });
    connect(galleryBtn, &QToolButton::clicked, this, [] {
        QProcess::startDetached("xdg-open", {QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)});
    });

    detectCameras();
    setDarkTheme(false);
}

CameraApp::~CameraApp()
{
    if (m_videoProc) {
        m_videoProc->disconnect(this);
        stopRecorderDetached(m_videoProc, StopSignal::QuitKey, 3000); // ffmpeg finalizes the MP4
        m_videoProc = nullptr;
    }
}

void CameraApp::setVideoMode(bool video)
{
    if (m_videoProc)
        return; // finish the running video first
    m_videoMode = video;
    m_photoModeBtn->setChecked(!video);
    m_videoModeBtn->setChecked(video);
    m_shutter->setProperty("captureKind", video ? QStringLiteral("video") : QStringLiteral("photo"));
    m_shutter->setToolTip(video ? QStringLiteral("Video maken") : QStringLiteral("Foto maken"));
    m_shutter->setAccessibleName(m_shutter->toolTip());
    m_shutter->update();
}

void CameraApp::detectCameras()
{
    m_devCombo->clear();
    const auto devs = QDir("/dev").entryList({"video*"}, QDir::System | QDir::Readable);
    for (const QString &d : devs) {
        QFile nameFile("/sys/class/video4linux/" + d + "/name");
        const QString name = nameFile.open(QIODevice::ReadOnly) ? QString::fromUtf8(nameFile.readAll()).trimmed() : QString();
        m_devCombo->addItem(name.isEmpty() ? QStringLiteral("Camera %1").arg(m_devCombo->count() + 1) : name, "/dev/" + d);
    }
    if (m_devCombo->count() == 0)
        m_devCombo->addItem("Geen webcam aangesloten");
    else
        m_preview->setText("Webcam gereed (" + m_devCombo->currentText() + "). Klik op de sluiterknop om een foto te maken.");
}

void CameraApp::capturePhoto()
{
    if (!QSettings("Arento", "ArentoOS").value("privacy/camera", true).toBool()) {
        m_status->setText("Cameratoegang is uitgeschakeld in Instellingen > Privacy en beveiliging.");
        return;
    }
    const QString dev = m_devCombo->currentData().toString();
    if (!dev.startsWith("/dev/video")) {
        m_status->setText("Geen actieve webcam gevonden.");
        return;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    QDir().mkpath(dir);
    const QString stem = QDir(dir).filePath("Camera_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
    // ffmpeg writes into a folder that belongs to this attempt and vanishes with it (also when the
    // window closes); the photo appears in Pictures only when it is complete
    auto tmpDir = std::make_shared<QTemporaryDir>();
    if (!tmpDir->isValid()) {
        m_status->setText("Opname mislukt (geen tijdelijke map).");
        return;
    }
    const QString tmp = tmpDir->filePath("foto.jpg");
    m_shutter->setEnabled(false); // one photo at a time
    m_status->setText("Foto maken...");
    AsyncProc::run("ffmpeg", {"-y", "-f", "v4l2", "-i", dev, "-frames:v", "1", tmp}, this,
                   [this, tmpDir, tmp, stem](int code, const QString &, const QString &) {
        m_shutter->setEnabled(true);
        const QPixmap pm(tmp);
        QString out = stem + ".jpg";
        for (int n = 2; QFileInfo::exists(out); ++n)
            out = stem + QString("-%1.jpg").arg(n);
        if (code == 0 && !pm.isNull() && QFile::rename(tmp, out)) {
            m_preview->setPixmap(pm.scaled(m_preview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
            m_status->setText("Foto opgeslagen: " + out);
            if (m_blurBackground) {
                m_status->setText("Achtergrond vervagen...");
                AppConnect::replaceBackground(pm.toImage(), AppConnect::Backdrop::Blurred, this, [this, out](const QImage &result, const QString &problem) {
                    const QString soft = out.chopped(4) + "-vervaagd.jpg"; // the original stays
                    if (result.isNull() || !result.save(soft, nullptr, 92)) {
                        m_status->setText("Foto opgeslagen: " + out + ". " + problem);
                        return;
                    }
                    m_preview->setPixmap(QPixmap::fromImage(result).scaled(m_preview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                    m_status->setText("Foto opgeslagen: " + soft);
                });
            }
            // A QR code or barcode in the photo (zbar-tools)
            QStringList scan = ProApps3::buildQrScanCommand(out);
            const QString scanner = scan.takeFirst();
            AsyncProc::run(scanner, scan, this, [this](int found, const QString &code, const QString &) {
                const QString text = code.trimmed().section('\n', 0, 0).left(1000);
                if (found != 0 || text.isEmpty())
                    return;
                m_status->setText("Code gevonden: " + text);
                const QUrl url(text, QUrl::StrictMode);
                const bool web = url.isValid() && (url.scheme() == "https" || url.scheme() == "http");
                QMessageBox box(QMessageBox::Question, "Code gevonden", text, QMessageBox::Close, this);
                box.setTextFormat(Qt::PlainText); // the code comes from outside
                QPushButton *copy = box.addButton("Kopiëren", QMessageBox::ActionRole);
                QPushButton *open = web ? box.addButton("Website openen", QMessageBox::ActionRole) : nullptr;
                box.exec();
                if (box.clickedButton() == copy)
                    QApplication::clipboard()->setText(text);
                else if (open && box.clickedButton() == open)
                    QDesktopServices::openUrl(url);
            }, 8000);
        } else {
            m_status->setText("Opname mislukt (controleer ffmpeg & webcam-rechten).");
        }
    }, 4000);
}

void CameraApp::setRecordingUi(bool recording)
{
    // The mode buttons stay locked while recording, so the selected mode always matches
    // what the shutter does
    m_photoModeBtn->setEnabled(!recording);
    m_videoModeBtn->setEnabled(!recording);
    m_shutter->setProperty("active", recording);
    const QString name = recording ? QStringLiteral("Video stoppen") : QStringLiteral("Video maken");
    m_shutter->setToolTip(name);
    m_shutter->setAccessibleName(name);
    m_shutter->update();
}

void CameraApp::stopVideo()
{
    if (!m_videoProc || m_videoStopping)
        return;
    m_videoStopping = true;
    m_shutter->setEnabled(false);
    m_status->setText("Video wordt opgeslagen...");
    // "q" makes ffmpeg finish and write the MP4 index; signals are the fallback
    m_videoProc->write("q");
    QPointer<QProcess> proc = m_videoProc;
    QTimer::singleShot(4000, this, [proc] {
        if (proc && proc->state() != QProcess::NotRunning) proc->terminate();
    });
    QTimer::singleShot(8000, this, [proc] {
        if (proc && proc->state() != QProcess::NotRunning) proc->kill();
    });
}

namespace {
// Walks the ISO-BMFF boxes in data[begin, end): true when a moov/trak/mdia/hdlr chain with
// handler type "vide" is found
bool mp4BoxesHaveVideo(const QByteArray &data, qint64 begin, qint64 end, int depth)
{
    if (depth > 4)
        return false;
    auto readU32 = [&data](qint64 at) -> quint64 {
        const auto *b = reinterpret_cast<const uchar *>(data.constData() + at);
        return (quint64(b[0]) << 24) | (quint64(b[1]) << 16) | (quint64(b[2]) << 8) | quint64(b[3]);
    };
    qint64 pos = begin;
    while (pos + 8 <= end) {
        quint64 size = readU32(pos);
        const QByteArray type = data.mid(pos + 4, 4);
        qint64 header = 8;
        if (size == 1) {
            if (pos + 16 > end)
                return false;
            size = (readU32(pos + 8) << 32) | readU32(pos + 12);
            header = 16;
        } else if (size == 0) {
            size = quint64(end - pos);
        }
        if (size < quint64(header) || size > quint64(end - pos))
            return false; // truncated or corrupt box
        const qint64 boxEnd = pos + qint64(size);
        if (type == "moov" || type == "trak" || type == "mdia") {
            if (mp4BoxesHaveVideo(data, pos + header, boxEnd, depth + 1))
                return true;
        } else if (type == "hdlr" && depth == 3) {
            // version/flags (4) + pre_defined (4), then the handler type
            if (pos + header + 12 <= boxEnd && data.mid(pos + header + 8, 4) == "vide")
                return true;
        }
        pos = boxEnd;
    }
    return false;
}
} // namespace

bool CameraApp::mp4HasVideoTrack(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    // Find the top-level moov box without reading the (large) media data
    qint64 pos = 0;
    const qint64 fileSize = f.size();
    while (pos + 8 <= fileSize) {
        if (!f.seek(pos))
            return false;
        const QByteArray hdr = f.read(16);
        if (hdr.size() < 8)
            return false;
        const auto *b = reinterpret_cast<const uchar *>(hdr.constData());
        quint64 size = (quint64(b[0]) << 24) | (quint64(b[1]) << 16) | (quint64(b[2]) << 8) | quint64(b[3]);
        if (size == 1) {
            if (hdr.size() < 16)
                return false;
            size = 0;
            for (int i = 8; i < 16; ++i)
                size = (size << 8) | quint64(b[i]);
        } else if (size == 0) {
            size = quint64(fileSize - pos);
        }
        if (size < 8 || size > quint64(fileSize - pos))
            return false;
        if (hdr.mid(4, 4) == "moov") {
            if (size > 64ull * 1024 * 1024)
                return false;
            if (!f.seek(pos))
                return false;
            const QByteArray moov = f.read(qint64(size));
            return moov.size() == qint64(size) && mp4BoxesHaveVideo(moov, 0, moov.size(), 0);
        }
        pos += qint64(size);
    }
    return false;
}

void CameraApp::videoEnded(int exitCode, bool normalExit)
{
    const bool requested = m_videoStopping;
    const QString path = m_videoPath;
    if (m_videoProc) {
        m_videoProc->deleteLater();
        m_videoProc = nullptr;
    }
    m_videoStopping = false;
    m_privacyWatch->stop();
    m_shutter->setEnabled(true);
    setRecordingUi(false);
    // Saved only after a requested stop with a finished, non-empty file.
    // ffmpeg exits with 0 after "q" and with 255 after SIGTERM: that code alone does not
    // prove the MP4 was finalized, so then the file must have a readable video track.
    const QFileInfo fi(path);
    const bool finished = exitCode == 0 || (exitCode == 255 && mp4HasVideoTrack(path));
    const bool saved = requested && normalExit && fi.exists() && fi.size() > 0 && finished;
    if (saved)
        m_status->setText("Video opgeslagen: " + path);
    else if (requested)
        m_status->setText(QString("Video opslaan is mislukt (ffmpeg-code %1).").arg(exitCode));
    else
        m_status->setText("Video-opname is onverwacht gestopt (webcam niet beschikbaar?).");
}

void CameraApp::toggleVideo()
{
    if (m_videoProc) {
        stopVideo();
        return;
    }
    if (!QSettings("Arento", "ArentoOS").value("privacy/camera", true).toBool()) {
        m_status->setText("Cameratoegang is uitgeschakeld in Instellingen > Privacy en beveiliging.");
        return;
    }
    const QString dev = m_devCombo->currentData().toString();
    // Re-check the device: it may have been unplugged since detection
    const QFileInfo devInfo(dev);
    if (!dev.startsWith("/dev/video") || !devInfo.exists() || !devInfo.isReadable()) {
        m_status->setText("Geen actieve webcam gevonden.");
        detectCameras();
        return;
    }
    if (QStandardPaths::findExecutable("ffmpeg").isEmpty()) {
        m_status->setText("Installeer ffmpeg om video's op te nemen.");
        return;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    QDir().mkpath(dir);
    const QString out = QDir(dir).filePath("Camera_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".mp4");
    m_videoPath = out;
    m_videoStopping = false;
    auto *proc = new QProcess(this);
    m_videoProc = proc;
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
        if (proc == m_videoProc)
            videoEnded(code, status == QProcess::NormalExit);
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError error) {
        // finished() is not emitted when ffmpeg cannot start
        if (error == QProcess::FailedToStart && proc == m_videoProc) {
            videoEnded(-1, false);
            m_status->setText("ffmpeg kon niet worden gestart.");
        }
    });
    setRecordingUi(true);
    m_status->setText("Video-opname bezig: " + out);
    m_privacyWatch->start();
    proc->start("ffmpeg", {"-y", "-f", "v4l2", "-i", dev, "-pix_fmt", "yuv420p", out});
}

void CameraApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(QStringLiteral(
                      "CameraApp { background: %1; color: %2; }"
                      "QWidget#camView { background: #000000; }"
                      "QLabel#camPreview { background: #000000; color: #a1a1a1; font-size: 13px; }"
                      "QLabel#camStatus { background: transparent; color: #c5c5c5; font-size: 11px; }"
                      "QComboBox#camDevice { background: rgba(32,32,32,200); color: #ffffff; border: 1px solid rgba(255,255,255,40);"
                      " border-radius: 4px; padding: 4px 8px; }"
                      "QWidget#camControlStrip { background: %3; border-left: 1px solid %4; }"
                      "QToolButton { background: transparent; color: %2; border: none; border-radius: 22px; }"
                      "QToolButton:hover { background: %5; }"
                      "QToolButton:checked { background: %6; }")
                      .arg(dark ? QStringLiteral("#202020") : QStringLiteral("#f3f3f3"),
                           dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a"),
                           dark ? QStringLiteral("#202020") : QStringLiteral("#f3f3f3"),
                           dark ? QStringLiteral("#3a3a3a") : QStringLiteral("#e5e5e5"),
                           dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)"),
                           dark ? QStringLiteral("rgba(255,255,255,24)") : QStringLiteral("rgba(0,0,0,16)")));
    m_shutter->setProperty("dark", dark);
    m_shutter->update();
    FluentFont::retint(this, dark);
}
