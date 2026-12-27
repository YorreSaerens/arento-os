#include "appextras.h"
#include "uitranslate.h"
#include "apptools.h"
#include "asyncproc.h"
#include "proapps2.h"
#include "proapps3.h"
#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QSlider>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace AppExtras {

// ---------------------------------------------------------------------------
// Rekenmachine: eenheden
// ---------------------------------------------------------------------------
const QList<UnitCategory> &unitCategories()
{
    static const QList<UnitCategory> all{
        {"Lengte", {{"Nanometer", 1e-9}, {"Micrometer", 1e-6}, {"Millimeter", 0.001}, {"Centimeter", 0.01}, {"Meter", 1},
                    {"Kilometer", 1000}, {"Inch", 0.0254}, {"Voet", 0.3048}, {"Yard", 0.9144}, {"Mijl", 1609.344}, {"Zeemijl", 1852}}},
        {"Gewicht en massa", {{"Milligram", 1e-6}, {"Gram", 0.001}, {"Kilogram", 1}, {"Ton", 1000}, {"Karaat", 0.0002},
                              {"Ounce", 0.028349523125}, {"Pond (lb)", 0.45359237}, {"Stone", 6.35029318}}},
        {"Temperatuur", {{"Celsius", 1, 273.15}, {"Fahrenheit", 5.0 / 9.0, 459.67 * 5.0 / 9.0}, {"Kelvin", 1}}},
        {"Volume", {{"Milliliter", 0.001}, {"Centiliter", 0.01}, {"Deciliter", 0.1}, {"Liter", 1}, {"Kubieke meter", 1000},
                    {"Theelepel (metrisch)", 0.005}, {"Eetlepel (metrisch)", 0.015}, {"Vloeibare ounce (VS)", 0.0295735295625},
                    {"Cup (VS)", 0.2365882365}, {"Pint (VS)", 0.473176473}, {"Gallon (VS)", 3.785411784}, {"Gallon (VK)", 4.54609}}},
        {"Oppervlakte", {{"Vierkante millimeter", 1e-6}, {"Vierkante centimeter", 1e-4}, {"Vierkante meter", 1}, {"Are", 100},
                         {"Hectare", 10000}, {"Vierkante kilometer", 1e6}, {"Vierkante voet", 0.09290304}, {"Acre", 4046.8564224},
                         {"Vierkante mijl", 2589988.110336}}},
        {"Snelheid", {{"Meter per seconde", 1}, {"Kilometer per uur", 1 / 3.6}, {"Mijl per uur", 0.44704}, {"Knoop", 1852.0 / 3600.0},
                      {"Voet per seconde", 0.3048}}},
        {"Tijd", {{"Milliseconde", 0.001}, {"Seconde", 1}, {"Minuut", 60}, {"Uur", 3600}, {"Dag", 86400}, {"Week", 604800},
                  {"Jaar (365,25 dagen)", 31557600}}},
        {"Energie", {{"Joule", 1}, {"Kilojoule", 1000}, {"Calorie", 4.184}, {"Kilocalorie", 4184}, {"Wattuur", 3600},
                     {"Kilowattuur", 3.6e6}, {"BTU", 1055.05585262}, {"Elektronvolt", 1.602176634e-19}}},
        {"Vermogen", {{"Watt", 1}, {"Kilowatt", 1000}, {"Megawatt", 1e6}, {"Paardenkracht (pk)", 735.49875}, {"Horsepower (hp)", 745.69987158227}}},
        {"Gegevens", {{"Bit", 0.125}, {"Byte", 1}, {"Kilobyte (1000)", 1e3}, {"Kibibyte (1024)", 1024}, {"Megabyte (1000)", 1e6},
                      {"Mebibyte (1024)", 1048576}, {"Gigabyte (1000)", 1e9}, {"Gibibyte (1024)", 1073741824.0}, {"Terabyte (1000)", 1e12},
                      {"Tebibyte (1024)", 1099511627776.0}}},
        {"Druk", {{"Pascal", 1}, {"Hectopascal", 100}, {"Kilopascal", 1000}, {"Bar", 1e5}, {"Atmosfeer", 101325}, {"PSI", 6894.757293168},
                  {"Millimeter kwik", 133.322387415}}},
        {"Hoek", {{"Graad", 1}, {"Radiaal", 180.0 / M_PI}, {"Gradiaal", 0.9}}}};
    return all;
}

double convertUnit(const Unit &from, const Unit &to, double value)
{
    return (value * from.factor + from.offset - to.offset) / to.factor;
}

static QString number(double value)
{
    return QLocale().toString(value, 'g', 10);
}

QWidget *unitConverter(QWidget *parent)
{
    auto *box = new QWidget(parent);
    auto *form = new QFormLayout(box);
    form->setContentsMargins(0, 0, 0, 0);
    auto *category = new QComboBox(box);
    category->setAccessibleName("Soort");
    auto units = std::make_shared<QList<UnitCategory>>(unitCategories());
    for (const UnitCategory &c : std::as_const(*units))
        category->addItem(c.name);
    category->addItem("Valuta"); // filled in when it is chosen: the rates come from the internet
    auto *value = new QDoubleSpinBox(box);
    value->setDecimals(6);
    value->setRange(-1e12, 1e12);
    value->setValue(1);
    value->setAccessibleName("Waarde");
    auto *from = new QComboBox(box);
    auto *to = new QComboBox(box);
    from->setAccessibleName("Van");
    to->setAccessibleName("Naar");
    auto *swap = new QPushButton("Omwisselen", box);
    auto *result = new QLabel(box);
    result->setObjectName("unitResult");
    result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    result->setStyleSheet("font-size: 20px; font-weight: 600;");
    auto *note = new QLabel(box);
    note->setWordWrap(true);
    form->addRow("Soort", category);
    form->addRow("Waarde", value);
    form->addRow("Van", from);
    form->addRow("Naar", to);
    form->addRow(swap);
    form->addRow(result);
    form->addRow(note);

    auto recalc = [=] {
        const int c = category->currentIndex();
        if (c < 0 || c >= units->size() || from->currentIndex() < 0 || to->currentIndex() < 0
            || from->currentIndex() >= units->at(c).units.size() || to->currentIndex() >= units->at(c).units.size()) {
            result->clear();
            return;
        }
        const auto &list = units->at(c).units;
        const Unit &target = list.at(to->currentIndex());
        result->setText("= " + number(convertUnit(list.at(from->currentIndex()), target, value->value())) + " " + target.name);
    };
    auto fill = [=] {
        const int c = category->currentIndex();
        from->clear();
        to->clear();
        if (c >= 0 && c < units->size()) {
            for (const Unit &u : units->at(c).units) {
                from->addItem(u.name);
                to->addItem(u.name);
            }
            to->setCurrentIndex(qMin(1, to->count() - 1));
        }
        recalc();
    };
    QObject::connect(category, &QComboBox::currentIndexChanged, box, [=](int c) {
        note->clear();
        fill();
        if (c < units->size())
            return;
        note->setText("Koersen ophalen bij de Europese Centrale Bank...");
        AsyncProc::run("curl", {"-fsSL", "--max-time", "10", "https://www.ecb.europa.eu/stats/eurofxref/eurofxref-daily.xml"}, box,
                       [=](int code, const QString &out, const QString &) {
            const QMap<QString, double> rates = ProApps2::parseEcbCurrencyXml(out.toUtf8());
            if (code != 0 || rates.size() < 2) {
                note->setText("De koersen konden niet worden opgehaald. Controleer je internetverbinding.");
                return;
            }
            UnitCategory money{"Valuta", {}};
            for (auto it = rates.cbegin(); it != rates.cend(); ++it) {
                if (it.value() > 0)
                    money.units << Unit{it.key(), 1.0 / it.value(), 0.0};
            }
            if (units->size() == unitCategories().size()) // chosen twice: loaded only once
                units->append(money);
            if (category->currentIndex() != c)
                return;
            fill();
            from->setCurrentIndex(from->findText("EUR"));
            to->setCurrentIndex(to->findText("USD"));
            note->setText("Dagkoers van de Europese Centrale Bank.");
        }, 15000);
    });
    QObject::connect(from, &QComboBox::currentIndexChanged, box, recalc);
    QObject::connect(to, &QComboBox::currentIndexChanged, box, recalc);
    QObject::connect(value, &QDoubleSpinBox::valueChanged, box, recalc);
    QObject::connect(swap, &QPushButton::clicked, box, [from, to] {
        const int f = from->currentIndex();
        from->setCurrentIndex(to->currentIndex());
        to->setCurrentIndex(f);
    });
    fill();
    return box;
}

// ---------------------------------------------------------------------------
// Rekenmachine: grafieken
// ---------------------------------------------------------------------------
namespace {
const std::array<QColor, 4> kGraphColors{QColor("#0067c0"), QColor("#c42b1c"), QColor("#0f7b0f"), QColor("#8764b8")};

class GraphView : public QWidget
{
public:
    explicit GraphView(QWidget *parent) : QWidget(parent)
    {
        setMinimumHeight(260);
        setCursor(Qt::OpenHandCursor);
        setAccessibleName("Grafiek");
    }
    void setFormulas(const QStringList &formulas) { m_formulas = formulas; update(); }
    void reset() { m_center = {}; m_scale = 40; update(); }
    double leftEdge() const { return m_center.x() - width() / 2.0 / m_scale; }
    double rightEdge() const { return m_center.x() + width() / 2.0 / m_scale; }
    void zoom(double factor) { m_scale = qBound(0.5, m_scale * factor, 5000.0); update(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), palette().color(QPalette::Base));
        const QColor text = palette().color(QPalette::Text);
        QColor faint = text;
        faint.setAlpha(35);
        const double w = width(), h = height();
        const auto px = [&](double x) { return w / 2 + (x - m_center.x()) * m_scale; };
        const auto py = [&](double y) { return h / 2 - (y - m_center.y()) * m_scale; };
        // Grid lines at 1, 2 or 5 times a power of ten, about 60 pixels apart
        const double raw = 60 / m_scale;
        const double power = std::pow(10.0, std::floor(std::log10(raw)));
        const double step = power * (raw / power < 2 ? 2 : raw / power < 5 ? 5 : 10);
        QFont small = font();
        small.setPointSizeF(8);
        p.setFont(small);
        const double left = m_center.x() - w / 2 / m_scale, bottom = m_center.y() - h / 2 / m_scale;
        for (double x = std::ceil(left / step) * step; px(x) < w; x += step) {
            p.setPen(faint);
            p.drawLine(QPointF(px(x), 0), QPointF(px(x), h));
            p.setPen(text);
            p.drawText(QPointF(px(x) + 3, qBound(12.0, py(0) + 12, h - 3)), number(std::abs(x) < step / 2 ? 0 : x));
        }
        for (double y = std::ceil(bottom / step) * step; py(y) > 0; y += step) {
            p.setPen(faint);
            p.drawLine(QPointF(0, py(y)), QPointF(w, py(y)));
            p.setPen(text);
            if (std::abs(y) >= step / 2)
                p.drawText(QPointF(qBound(3.0, px(0) + 3, w - 40), py(y) - 3), number(y));
        }
        p.setPen(QPen(text, 1.2));
        p.drawLine(QPointF(0, py(0)), QPointF(w, py(0)));
        p.drawLine(QPointF(px(0), 0), QPointF(px(0), h));

        for (int f = 0; f < m_formulas.size(); ++f) {
            if (m_formulas.at(f).isEmpty())
                continue;
            QPainterPath path;
            bool pen = false;
            double before = 0;
            for (int i = 0; i <= width(); ++i) {
                bool ok = false;
                const double y = ProApps2::ProMathParser::evaluate(m_formulas.at(f), left + i / m_scale, &ok);
                const double sy = py(y);
                // Outside the picture, or a jump such as in tan(x): no line in between
                if (!ok || !std::isfinite(sy) || sy < -h || sy > 2 * h || (pen && std::abs(sy - before) > h)) {
                    pen = false;
                    continue;
                }
                if (pen)
                    path.lineTo(i, sy);
                else
                    path.moveTo(i, sy);
                pen = true;
                before = sy;
            }
            p.setPen(QPen(kGraphColors[size_t(f) % kGraphColors.size()], 2));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
    }
    void wheelEvent(QWheelEvent *e) override { zoom(e->angleDelta().y() > 0 ? 1.2 : 1 / 1.2); e->accept(); }
    void mousePressEvent(QMouseEvent *e) override { m_drag = e->position(); }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!(e->buttons() & Qt::LeftButton))
            return;
        const QPointF d = e->position() - m_drag;
        m_drag = e->position();
        m_center += QPointF(-d.x() / m_scale, d.y() / m_scale);
        update();
    }

private:
    QStringList m_formulas;
    QPointF m_center;
    QPointF m_drag;
    double m_scale = 40; // pixels for each unit
};
} // namespace

QWidget *graphCalculator(QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *vl = new QVBoxLayout(page);
    auto *view = new GraphView(page);
    QList<QLineEdit *> edits;
    for (int i = 0; i < int(kGraphColors.size()); ++i) {
        auto *row = new QHBoxLayout;
        auto *name = new QLabel(QString("y%1 =").arg(i + 1), page);
        name->setStyleSheet(QString("color: %1; font-weight: 600;").arg(kGraphColors[size_t(i)].name()));
        auto *edit = new QLineEdit(page);
        edit->setObjectName(QString("graphFormula%1").arg(i + 1));
        edit->setAccessibleName(QString("Formule %1").arg(i + 1));
        edit->setPlaceholderText(i == 0 ? "bijvoorbeeld sin(x) of x^2 - 3" : "nog een formule");
        row->addWidget(name);
        row->addWidget(edit);
        vl->addLayout(row);
        edits << edit;
    }
    auto *info = new QLabel(page);
    info->setObjectName("graphInfo");
    info->setWordWrap(true);
    auto *tools = new QHBoxLayout;
    auto *in = new QPushButton("+", page);
    auto *out = new QPushButton(QStringLiteral("−"), page);
    auto *home = new QPushButton("Beginstand", page);
    in->setAccessibleName("Inzoomen");
    out->setAccessibleName("Uitzoomen");
    auto *analyse = new QPushButton("Analyseren", page);
    analyse->setObjectName("graphAnalyse");
    analyse->setToolTip("Nulpunten, toppen en het snijpunt met de y-as in het deel dat je ziet");
    auto *save = new QPushButton("Opslaan", page);
    save->setToolTip("De grafiek als afbeelding opslaan");
    tools->addWidget(info, 1);
    tools->addWidget(analyse);
    tools->addWidget(save);
    tools->addWidget(out);
    tools->addWidget(in);
    tools->addWidget(home);
    // A slider for each letter in the formulas, such as the a in a*x^2
    auto *sliders = new QWidget(page);
    sliders->setObjectName("graphVariables");
    auto *sliderRows = new QVBoxLayout(sliders);
    sliderRows->setContentsMargins(0, 0, 0, 0);
    sliderRows->setSpacing(2);
    auto values = std::make_shared<QHash<QString, double>>();
    auto shownLetters = std::make_shared<QStringList>();
    auto drawn = std::make_shared<QStringList>();
    auto *analysis = new QLabel(page);
    analysis->setObjectName("graphAnalysis");
    analysis->setWordWrap(true);
    analysis->setTextInteractionFlags(Qt::TextSelectableByMouse);
    analysis->hide();
    vl->addWidget(sliders);
    vl->addWidget(view, 1);
    vl->addWidget(analysis);
    vl->addLayout(tools);
    QObject::connect(save, &QPushButton::clicked, page, [page, view, info] {
        const QString start = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/Grafiek.png";
        const QString path = QFileDialog::getSaveFileName(page, "Grafiek opslaan", start, "PNG-afbeelding (*.png)");
        if (!path.isEmpty())
            info->setText(view->grab().save(path) ? "Opgeslagen: " + path : QString("De grafiek kan daar niet worden opgeslagen."));
    });
    QObject::connect(analyse, &QPushButton::clicked, page, [view, analysis, drawn] {
        const auto number = [](double v) { return QLocale().toString(std::round(v * 1000) / 1000, 'g', 6); };
        QStringList lines;
        for (int i = 0; i < drawn->size(); ++i) {
            const QString &f = drawn->at(i);
            if (f.isEmpty())
                continue;
            QStringList cross, tops;
            for (double x : AppTools::zeros(f, view->leftEdge(), view->rightEdge()).mid(0, 8))
                cross << number(x);
            for (const QPointF &p : AppTools::extremes(f, view->leftEdge(), view->rightEdge()).mid(0, 8))
                tops << QString("(%1; %2)").arg(number(p.x()), number(p.y()));
            bool ok = false;
            const double start = ProApps2::ProMathParser::evaluate(f, 0, &ok);
            lines << QString("<b>y%1</b>  Nulpunten: %2.  Toppen en dalen: %3.  Bij x = 0: %4.")
                         .arg(i + 1)
                         .arg(cross.isEmpty() ? QString("geen") : cross.join(" en "), tops.isEmpty() ? QString("geen") : tops.join(", "),
                              ok && std::isfinite(start) ? number(start) : QString("geen waarde"));
        }
        analysis->setText(lines.isEmpty() ? QString("Typ eerst een formule.") : lines.join("<br>"));
        analysis->show();
    });
    QObject::connect(in, &QPushButton::clicked, view, [view] { view->zoom(1.5); });
    QObject::connect(out, &QPushButton::clicked, view, [view] { view->zoom(1 / 1.5); });
    QObject::connect(home, &QPushButton::clicked, view, [view] { view->reset(); });
    auto refresh = std::make_shared<std::function<void()>>();
    *refresh = [=, again = std::weak_ptr<std::function<void()>>(refresh)] {
        QStringList formulas;
        QStringList wrong;
        QStringList solved;
        QStringList letters;
        for (const QLineEdit *edit : edits)
            letters << AppTools::formulaVariables(AppTools::tidyFormula(edit->text()));
        letters.removeDuplicates();
        letters.sort();
        if (letters != *shownLetters) {
            *shownLetters = letters;
            qDeleteAll(sliders->findChildren<QWidget *>(Qt::FindDirectChildrenOnly));
            for (const QString &letter : std::as_const(letters)) {
                auto *box = new QWidget(sliders);
                auto *row = new QHBoxLayout(box);
                row->setContentsMargins(0, 0, 0, 0);
                auto *slider = new QSlider(Qt::Horizontal, box);
                slider->setObjectName("graphSlider_" + letter);
                slider->setAccessibleName("Waarde van " + letter);
                slider->setRange(-100, 100);
                slider->setValue(qRound(values->value(letter, 1.0) * 10));
                auto *label = new QLabel(QString("%1 = %2").arg(letter, QLocale().toString(slider->value() / 10.0)), box);
                label->setMinimumWidth(64);
                row->addWidget(label);
                row->addWidget(slider, 1);
                sliderRows->addWidget(box);
                QObject::connect(slider, &QSlider::valueChanged, page, [=](int v) {
                    values->insert(letter, v / 10.0);
                    label->setText(QString("%1 = %2").arg(letter, QLocale().toString(v / 10.0)));
                    if (const auto redraw = again.lock())
                        (*redraw)();
                });
            }
        }
        analysis->hide();
        for (int i = 0; i < edits.size(); ++i) {
            QString f = AppTools::fillVariables(AppTools::tidyFormula(edits.at(i)->text()), *values);
            if (f.contains('=')) { // an equation: the answer is a number, not a line
                bool isEquation = false;
                QStringList answers;
                for (double x : AppTools::solveEquation(f, -100, 100, &isEquation).mid(0, 10))
                    answers << "x = " + QLocale().toString(x, 'g', 6);
                if (isEquation) {
                    solved << (answers.isEmpty() ? QString("Geen oplossing tussen -100 en 100.") : "Oplossing: " + answers.join(" of "));
                    formulas << QString();
                    continue;
                }
            }
            // A formula is fine when it has a value somewhere: ln(x) has none at 0
            bool ok = f.isEmpty();
            for (double x : {0.0, 1.0, -1.0, 0.5, 2.0, 10.0}) {
                bool here = false;
                if (!ok)
                    ProApps2::ProMathParser::evaluate(f, x, &here);
                ok = ok || here;
            }
            if (!ok)
                wrong << QString("y%1").arg(i + 1);
            formulas << (ok ? f : QString());
        }
        view->setFormulas(formulas);
        *drawn = formulas;
        QString text = solved.join(" ");
        if (!wrong.isEmpty()) {
            text = "Deze formule begrijp ik niet: " + wrong.join(", ") + ". Gebruik x, + - * / ^ en sin, cos, tan, sqrt, abs, ln of log.";
        } else if (!formulas.at(0).isEmpty() && !formulas.at(1).isEmpty()) {
            QStringList points;
            for (const QPointF &pt : ProApps2::ProMathParser::findIntersections(formulas.at(0), formulas.at(1), -20, 20, 2000).mid(0, 6))
                points << QString("(%1; %2)").arg(QLocale().toString(pt.x(), 'f', 3), QLocale().toString(pt.y(), 'f', 3));
            text = points.isEmpty() ? QString("y1 en y2 snijden elkaar niet tussen -20 en 20.") : "Snijpunten van y1 en y2: " + points.join(", ");
        }
        info->setText(text);
    };
    for (QLineEdit *edit : std::as_const(edits))
        QObject::connect(edit, &QLineEdit::textChanged, page, [refresh] { (*refresh)(); });
    edits.first()->setText("sin(x)");
    return page;
}

// ---------------------------------------------------------------------------
// Foto's
// ---------------------------------------------------------------------------
QImage straighten(const QImage &image, double degrees)
{
    if (image.isNull() || std::abs(degrees) < 0.01)
        return image;
    const double a = qDegreesToRadians(std::abs(degrees));
    const double w = image.width(), h = image.height();
    // Largest rectangle with the same shape that fits inside the rotated picture
    const double scale = 1.0 / qMax(std::cos(a) + h / w * std::sin(a), std::cos(a) + w / h * std::sin(a));
    const QImage turned = image.transformed(QTransform().rotate(degrees), Qt::SmoothTransformation);
    const QSize size(qMax(1, int(w * scale)), qMax(1, int(h * scale)));
    return turned.copy(QRect(QPoint((turned.width() - size.width()) / 2, (turned.height() - size.height()) / 2), size));
}

namespace {
// The picture with a crop frame that is dragged by its corners, edges or middle
class CropView : public QWidget
{
public:
    explicit CropView(QWidget *parent) : QWidget(parent)
    {
        setMinimumSize(520, 380);
        setMouseTracking(true);
        setAccessibleName("Voorbeeld met bijsnijkader");
    }
    void setImage(const QImage &img) { m_image = QPixmap::fromImage(img); update(); }
    void setAspect(double aspect) // width / height in pixels, 0 = free
    {
        m_aspect = aspect;
        if (aspect > 0 && !m_image.isNull()) {
            const double rel = aspect * m_image.height() / m_image.width();
            m_crop = rel >= 1 ? QRectF(0, 0.5 - 0.5 / rel, 1, 1 / rel) : QRectF(0.5 - rel / 2, 0, rel, 1);
        }
        update();
    }
    void reset() { m_crop = QRectF(0, 0, 1, 1); update(); }
    QRectF crop() const { return m_crop; } // 0..1 of the picture

protected:
    QRectF area() const
    {
        const QSizeF s = QSizeF(m_image.size()).scaled(size() - QSize(24, 24), Qt::KeepAspectRatio);
        return QRectF(QPointF((width() - s.width()) / 2, (height() - s.height()) / 2), s);
    }
    QRectF frame() const
    {
        const QRectF a = area();
        return QRectF(a.x() + m_crop.x() * a.width(), a.y() + m_crop.y() * a.height(), m_crop.width() * a.width(), m_crop.height() * a.height());
    }
    int edgesAt(const QPointF &pos) const
    {
        const QRectF f = frame();
        if (!f.adjusted(-10, -10, 10, 10).contains(pos))
            return 0;
        int e = 0;
        if (std::abs(pos.x() - f.left()) < 12) e |= Qt::LeftEdge;
        else if (std::abs(pos.x() - f.right()) < 12) e |= Qt::RightEdge;
        if (std::abs(pos.y() - f.top()) < 12) e |= Qt::TopEdge;
        else if (std::abs(pos.y() - f.bottom()) < 12) e |= Qt::BottomEdge;
        return e == 0 ? kMove : e;
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor("#1b1b1b"));
        if (m_image.isNull())
            return;
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawPixmap(area(), m_image, QRectF(m_image.rect()));
        const QRectF f = frame();
        QPainterPath shade;
        shade.addRect(area());
        shade.addRect(f);
        p.fillPath(shade, QColor(0, 0, 0, 130));
        p.setPen(QPen(Qt::white, 1.5));
        p.drawRect(f);
        p.setPen(QPen(QColor(255, 255, 255, 110), 1));
        for (int i = 1; i < 3; ++i) {
            p.drawLine(QPointF(f.left() + f.width() * i / 3, f.top()), QPointF(f.left() + f.width() * i / 3, f.bottom()));
            p.drawLine(QPointF(f.left(), f.top() + f.height() * i / 3), QPointF(f.right(), f.top() + f.height() * i / 3));
        }
        p.setBrush(Qt::white);
        for (const QPointF &c : {f.topLeft(), f.topRight(), f.bottomLeft(), f.bottomRight()})
            p.drawEllipse(c, 5, 5);
    }
    void mousePressEvent(QMouseEvent *e) override { m_edges = edgesAt(e->position()); m_from = e->position(); m_start = m_crop; }
    void mouseReleaseEvent(QMouseEvent *) override { m_edges = 0; }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!(e->buttons() & Qt::LeftButton) || m_edges == 0) {
            const int at = edgesAt(e->position());
            setCursor(at == 0 ? Qt::ArrowCursor : at == kMove ? Qt::SizeAllCursor
                      : (at == int(Qt::LeftEdge | Qt::TopEdge) || at == int(Qt::RightEdge | Qt::BottomEdge)) ? Qt::SizeFDiagCursor
                      : (at == int(Qt::RightEdge | Qt::TopEdge) || at == int(Qt::LeftEdge | Qt::BottomEdge)) ? Qt::SizeBDiagCursor
                      : (at & (Qt::LeftEdge | Qt::RightEdge)) ? Qt::SizeHorCursor : Qt::SizeVerCursor);
            return;
        }
        const QRectF a = area();
        const double dx = (e->position().x() - m_from.x()) / a.width(), dy = (e->position().y() - m_from.y()) / a.height();
        constexpr double kMin = 0.04;
        QRectF r = m_start;
        if (m_edges == kMove) {
            r.moveTopLeft(QPointF(qBound(0.0, r.x() + dx, 1 - r.width()), qBound(0.0, r.y() + dy, 1 - r.height())));
        } else {
            if (m_edges & Qt::LeftEdge) r.setLeft(qBound(0.0, r.left() + dx, r.right() - kMin));
            if (m_edges & Qt::RightEdge) r.setRight(qBound(r.left() + kMin, r.right() + dx, 1.0));
            if (m_edges & Qt::TopEdge) r.setTop(qBound(0.0, r.top() + dy, r.bottom() - kMin));
            if (m_edges & Qt::BottomEdge) r.setBottom(qBound(r.top() + kMin, r.bottom() + dy, 1.0));
            if (m_aspect > 0) {
                // Height follows width, or width follows height when that does not fit
                const double rel = m_aspect * m_image.height() / m_image.width();
                double height = r.width() / rel;
                const bool up = m_edges & Qt::TopEdge;
                const double room = up ? r.bottom() : 1 - r.top();
                if (height > room) {
                    height = room;
                    if (m_edges & Qt::LeftEdge) r.setLeft(r.right() - height * rel);
                    else r.setWidth(height * rel);
                }
                if (up) r.setTop(r.bottom() - height);
                else r.setHeight(height);
            }
        }
        m_crop = r;
        update();
    }

private:
    static constexpr int kMove = 0x100;
    QPixmap m_image;
    QRectF m_crop{0, 0, 1, 1};
    QRectF m_start;
    QPointF m_from;
    double m_aspect = 0;
    int m_edges = 0;
};
} // namespace

QImage editPhoto(const QImage &image, QWidget *parent)
{
    if (image.isNull())
        return {};
    QDialog dlg(parent);
    dlg.setWindowTitle("Afbeelding bewerken");
    auto *hl = new QHBoxLayout(&dlg);
    auto *view = new CropView(&dlg);
    hl->addWidget(view, 1);
    auto *side = new QWidget(&dlg);
    side->setFixedWidth(260);
    auto *form = new QVBoxLayout(side);
    hl->addWidget(side);
    // The sliders work on a small copy; the full picture is only calculated once, at the end
    const QImage small = image.width() > 1000 || image.height() > 1000 ? image.scaled(1000, 1000, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;

    form->addWidget(new QLabel("Verhouding", side));
    auto *aspect = new QComboBox(side);
    aspect->setAccessibleName("Verhouding");
    aspect->addItem("Vrij", 0.0);
    aspect->addItem("Origineel", double(image.width()) / image.height());
    aspect->addItem("Vierkant", 1.0);
    aspect->addItem("16:9", 16.0 / 9);
    aspect->addItem("9:16", 9.0 / 16);
    aspect->addItem("4:3", 4.0 / 3);
    aspect->addItem("3:2", 3.0 / 2);
    form->addWidget(aspect);
    struct Row { const char *name; int low; int high; };
    const Row rows[] = {{"Rechtzetten", -150, 150}, {"Helderheid", -100, 100}, {"Contrast", -100, 100},
                        {"Verzadiging", -100, 100}, {"Warmte", -100, 100}, {"Vignet", 0, 100}};
    QList<QSlider *> sliders;
    for (const Row &r : rows) {
        form->addWidget(new QLabel(r.name, side));
        auto *s = new QSlider(Qt::Horizontal, side);
        s->setRange(r.low, r.high);
        s->setAccessibleName(r.name);
        form->addWidget(s);
        sliders << s;
    }
    const auto process = [&sliders](const QImage &src) {
        ProApps2::PhotoAdjustments adj;
        adj.exposure = sliders.at(1)->value() / 100.0;
        adj.contrast = sliders.at(2)->value() / 100.0;
        adj.saturation = sliders.at(3)->value() / 100.0;
        adj.warmth = sliders.at(4)->value() / 100.0;
        adj.vignette = sliders.at(5)->value() / 100.0;
        const QImage straight = straighten(src, sliders.at(0)->value() / 10.0);
        const bool same = std::all_of(sliders.cbegin() + 1, sliders.cend(), [](const QSlider *s) { return s->value() == 0; });
        return same ? straight : ProApps2::applyPhotoAdjustments(straight, adj);
    };
    auto *redraw = new QTimer(&dlg);
    redraw->setSingleShot(true);
    redraw->setInterval(25);
    QObject::connect(redraw, &QTimer::timeout, &dlg, [&] { view->setImage(process(small)); });
    for (QSlider *s : std::as_const(sliders))
        QObject::connect(s, &QSlider::valueChanged, redraw, qOverload<>(&QTimer::start));
    QObject::connect(aspect, &QComboBox::currentIndexChanged, &dlg, [&] { view->setAspect(aspect->currentData().toDouble()); });
    auto *reset = new QPushButton("Alles herstellen", side);
    QObject::connect(reset, &QPushButton::clicked, &dlg, [&] {
        for (QSlider *s : std::as_const(sliders))
            s->setValue(0);
        aspect->setCurrentIndex(0);
        view->reset();
    });
    form->addStretch();
    form->addWidget(reset);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, side);
    buttons->button(QDialogButtonBox::Ok)->setText("Toepassen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Annuleren");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addWidget(buttons);
    view->setImage(small);
    if (dlg.exec() != QDialog::Accepted)
        return {};
    const QImage full = process(image);
    const QRectF c = view->crop();
    const QRect cut(qRound(c.x() * full.width()), qRound(c.y() * full.height()), qMax(1, qRound(c.width() * full.width())),
                    qMax(1, qRound(c.height() * full.height())));
    return full.copy(cut.intersected(full.rect()));
}

// ---------------------------------------------------------------------------
// Kaarten
// ---------------------------------------------------------------------------
QPointF worldPixel(double lat, double lon, int zoom)
{
    const double n = 256.0 * (1 << zoom);
    const double rad = qDegreesToRadians(qBound(-85.0511, lat, 85.0511));
    return {(lon + 180) / 360 * n, (1 - std::asinh(std::tan(rad)) / M_PI) / 2 * n};
}

QPointF latLonAt(const QPointF &px, int zoom)
{
    const double n = 256.0 * (1 << zoom);
    return {px.x() / n * 360 - 180, qRadiansToDegrees(std::atan(std::sinh(M_PI * (1 - 2 * px.y() / n))))};
}

Route parseOsrmRoute(const QByteArray &json)
{
    Route r;
    const QJsonObject o = QJsonDocument::fromJson(json).object().value("routes").toArray().first().toObject();
    r.meters = o.value("distance").toDouble();
    r.seconds = o.value("duration").toDouble();
    for (const QJsonValue &v : o.value("geometry").toObject().value("coordinates").toArray())
        r.points << QPointF(v.toArray().at(0).toDouble(), v.toArray().at(1).toDouble());
    return r;
}

// ---------------------------------------------------------------------------
// Mediaspeler
// ---------------------------------------------------------------------------
static QList<double> savedEqualizer()
{
    QList<double> out;
    for (const QVariant &v : QSettings("Arento", "ArentoOS").value("mediaplayer/equalizer").toList())
        out << qBound(-12.0, v.toDouble(), 12.0);
    while (out.size() < 10)
        out << 0.0;
    return out.mid(0, 10);
}

QString savedEqualizerFilter()
{
    const QList<double> eq = savedEqualizer();
    const bool flat = std::all_of(eq.cbegin(), eq.cend(), [](double v) { return std::abs(v) < 0.05; });
    return flat ? QString() : ProApps3::buildMpvEqualizerFilter(eq);
}

void showEqualizer(QWidget *parent, const std::function<void(const QString &)> &onChange)
{
    auto *dlg = new QDialog(parent);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle("Equalizer");
    auto *vl = new QVBoxLayout(dlg);
    auto *presets = new QComboBox(dlg);
    presets->setAccessibleName("Voorinstelling");
    const QList<QPair<QString, QList<int>>> known{{"Vlak", {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
                                                  {"Meer bas", {7, 6, 5, 3, 1, 0, 0, 0, 0, 0}},
                                                  {"Meer hoge tonen", {0, 0, 0, 0, 0, 1, 3, 5, 6, 7}},
                                                  {"Spraak", {-4, -3, -1, 1, 3, 4, 4, 2, 0, -2}},
                                                  {"Pop", {-1, 1, 3, 4, 3, 0, -1, -1, 1, 2}},
                                                  {"Rock", {5, 4, 2, 0, -1, 0, 2, 4, 5, 5}}};
    presets->addItem("Eigen");
    for (const auto &k : known)
        presets->addItem(k.first);
    vl->addWidget(presets);
    auto *row = new QHBoxLayout;
    vl->addLayout(row);
    static const char *const names[] = {"31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"};
    const QList<double> now = savedEqualizer();
    QList<QSlider *> sliders;
    for (int i = 0; i < 10; ++i) {
        auto *col = new QVBoxLayout;
        auto *s = new QSlider(Qt::Vertical, dlg);
        s->setRange(-12, 12);
        s->setValue(qRound(now.at(i)));
        s->setMinimumHeight(150);
        s->setAccessibleName(QString("%1 hertz").arg(names[i]));
        col->addWidget(s, 1, Qt::AlignHCenter);
        col->addWidget(new QLabel(names[i], dlg), 0, Qt::AlignHCenter);
        row->addLayout(col);
        sliders << s;
    }
    auto *apply = new QTimer(dlg); // a drag gives many values
    apply->setSingleShot(true);
    apply->setInterval(120);
    QObject::connect(apply, &QTimer::timeout, dlg, [sliders, onChange] {
        QVariantList values;
        for (const QSlider *s : sliders)
            values << s->value();
        QSettings("Arento", "ArentoOS").setValue("mediaplayer/equalizer", values);
        onChange(savedEqualizerFilter());
    });
    for (QSlider *s : std::as_const(sliders))
        QObject::connect(s, &QSlider::valueChanged, apply, qOverload<>(&QTimer::start));
    QObject::connect(presets, &QComboBox::activated, dlg, [sliders, known](int i) {
        for (int b = 0; i > 0 && b < sliders.size(); ++b)
            sliders.at(b)->setValue(known.at(i - 1).second.at(b));
    });
    dlg->ensurePolished(); // the title bar and round corners come before the window
    dlg->show();
}

// ---------------------------------------------------------------------------
// Verkenner
// ---------------------------------------------------------------------------
QStringList thumbnailCommand(const QString &path, const QString &outPng, int size)
{
    static const QStringList videos{"mp4", "mkv", "webm", "mov", "avi", "m4v", "mpg", "mpeg", "wmv", "ogv"};
    const QString ext = QFileInfo(path).suffix().toLower();
    const QString px = QString::number(size);
    if (videos.contains(ext)) // one frame after a second; the file: prefix keeps a strange name a file name
        return {"ffmpeg", "-v", "error", "-nostdin", "-ss", "1", "-i", "file:" + path, "-frames:v", "1",
                "-vf", QString("scale=%1:%1:force_original_aspect_ratio=decrease").arg(px), "-y", "file:" + outPng};
    if (ext == "heic" || ext == "heif" || ext == "avif")
        return {"heif-thumbnailer", "-s", px, path, outPng};
    return {};
}

} // namespace AppExtras

// ---------------------------------------------------------------------------
// SlippyMap
// ---------------------------------------------------------------------------
SlippyMap::SlippyMap(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(320, 240);
    setCursor(Qt::OpenHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName("Kaart");
}

void SlippyMap::setCenter(double lat, double lon, int zoom)
{
    m_lat = qBound(-85.0, lat, 85.0);
    m_lon = lon;
    m_zoom = qBound(2, zoom, 19);
    m_queue.clear(); // tiles of the old place are not needed any more
    update();
}

void SlippyMap::setMarkers(const QList<QPointF> &lonLat) { m_markers = lonLat; update(); }

void SlippyMap::setRoute(const QList<QPointF> &lonLat)
{
    m_route = lonLat;
    if (lonLat.size() >= 2) {
        double west = 180, east = -180, south = 90, north = -90;
        for (const QPointF &p : lonLat) {
            west = qMin(west, p.x());
            east = qMax(east, p.x());
            south = qMin(south, p.y());
            north = qMax(north, p.y());
        }
        int z = 17;
        for (; z > 2; --z) {
            const QPointF size = AppExtras::worldPixel(south, east, z) - AppExtras::worldPixel(north, west, z);
            if (size.x() < width() * 0.9 && size.y() < height() * 0.9)
                break;
        }
        setCenter((south + north) / 2, (west + east) / 2, z);
    }
    update();
}

QPixmap SlippyMap::tile(int x, int y)
{
    const QString key = QString("%1/%2/%3").arg(m_zoom).arg(x).arg(y);
    const auto known = m_tiles.constFind(key);
    if (known != m_tiles.constEnd())
        return *known;
    const QString file = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/arento/tiles/" + key + ".png";
    const QFileInfo info(file);
    if (info.exists() && info.lastModified().daysTo(QDateTime::currentDateTime()) < 30) {
        const QPixmap pm(file);
        if (!pm.isNull()) {
            if (m_tiles.size() > 400)
                m_tiles.clear();
            m_tiles.insert(key, pm);
            return pm;
        }
    }
    if (!m_queue.contains(key) && !m_busy.contains(key) && !m_failed.contains(key))
        m_queue << key;
    return {};
}

void SlippyMap::fetchNext()
{
    while (m_busy.size() < 2 && !m_queue.isEmpty()) { // the usage policy of OpenStreetMap asks for at most two
        const QString key = m_queue.takeLast();
        const QString file = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/arento/tiles/" + key + ".png";
        QDir().mkpath(QFileInfo(file).path());
        m_busy.insert(key);
        const QString part = file + ".part";
        AsyncProc::run("curl", {"-fsSL", "--max-time", "15", "-A", "ArentoOS-Maps/1.0", "-o", part, "https://tile.openstreetmap.org/" + key + ".png"}, this,
                       [this, key, file, part](int code, const QString &, const QString &) {
            m_busy.remove(key);
            QFile::remove(file);
            if (code != 0 || !QFile::rename(part, file)) {
                QFile::remove(part);
                m_failed.insert(key); // not again and again; a new search tries again
            }
            update();
            fetchNext();
        }, 20000);
    }
}

void SlippyMap::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor("#e5e3df"));
    const QPointF topLeft = AppExtras::worldPixel(m_lat, m_lon, m_zoom) - QPointF(width() / 2.0, height() / 2.0);
    const int count = 1 << m_zoom;
    for (int ty = qFloor(topLeft.y() / 256); ty * 256 < topLeft.y() + height(); ++ty) {
        for (int tx = qFloor(topLeft.x() / 256); tx * 256 < topLeft.x() + width(); ++tx) {
            if (ty < 0 || ty >= count)
                continue;
            const QPixmap pm = tile(((tx % count) + count) % count, ty); // the world goes round
            if (!pm.isNull())
                p.drawPixmap(QPointF(tx * 256 - topLeft.x(), ty * 256 - topLeft.y()), pm);
        }
    }
    const auto at = [&](const QPointF &lonLat) { return AppExtras::worldPixel(lonLat.y(), lonLat.x(), m_zoom) - topLeft; };
    if (m_route.size() >= 2) {
        QPolygonF line;
        for (const QPointF &pt : std::as_const(m_route))
            line << at(pt);
        p.setPen(QPen(QColor(0, 103, 192, 200), 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(line);
    }
    for (const QPointF &m : std::as_const(m_markers)) {
        const QPointF c = at(m);
        QPainterPath pin;
        pin.moveTo(c);
        pin.cubicTo(c + QPointF(-3, -12), c + QPointF(-11, -14), c + QPointF(-11, -23));
        pin.arcTo(QRectF(c.x() - 11, c.y() - 34, 22, 22), 180, -180);
        pin.cubicTo(c + QPointF(11, -14), c + QPointF(3, -12), c);
        p.setPen(QPen(Qt::white, 1.5));
        p.setBrush(QColor("#c42b1c"));
        p.drawPath(pin);
        p.setBrush(Qt::white);
        p.drawEllipse(c + QPointF(0, -23), 3.5, 3.5);
    }
    if (!m_failed.isEmpty() && m_tiles.isEmpty()) {
        p.setPen(QColor("#5f5f5f"));
        p.drawText(rect(), Qt::AlignCenter, UiTranslate::text("De kaart kan niet worden geladen.\nControleer je internetverbinding."));
    }
    const QString credit = QStringLiteral("© OpenStreetMap-bijdragers");
    const QRectF box(width() - fontMetrics().horizontalAdvance(credit) - 12, height() - 20, fontMetrics().horizontalAdvance(credit) + 12, 20);
    p.fillRect(box, QColor(255, 255, 255, 200));
    p.setPen(Qt::black);
    p.drawText(box, Qt::AlignCenter, credit);
    fetchNext();
}

void SlippyMap::zoomBy(int steps, const QPointF &around)
{
    const int next = qBound(2, m_zoom + steps, 19);
    if (next == m_zoom)
        return;
    // The place under the mouse stays where it is
    const QPointF offset = around - QPointF(width() / 2.0, height() / 2.0);
    const QPointF place = AppExtras::latLonAt(AppExtras::worldPixel(m_lat, m_lon, m_zoom) + offset, m_zoom);
    const QPointF center = AppExtras::latLonAt(AppExtras::worldPixel(place.y(), place.x(), next) - offset, next);
    setCenter(center.y(), center.x(), next);
}

void SlippyMap::wheelEvent(QWheelEvent *e)
{
    if (e->angleDelta().y() != 0)
        zoomBy(e->angleDelta().y() > 0 ? 1 : -1, e->position());
    e->accept();
}

void SlippyMap::mousePressEvent(QMouseEvent *e)
{
    m_drag = e->position();
    setCursor(Qt::ClosedHandCursor);
}

void SlippyMap::mouseReleaseEvent(QMouseEvent *) { setCursor(Qt::OpenHandCursor); }

void SlippyMap::mouseMoveEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton))
        return;
    const QPointF center = AppExtras::latLonAt(AppExtras::worldPixel(m_lat, m_lon, m_zoom) - (e->position() - m_drag), m_zoom);
    m_drag = e->position();
    setCenter(center.y(), center.x(), m_zoom);
}

void SlippyMap::keyPressEvent(QKeyEvent *e)
{
    const QPointF middle(width() / 2.0, height() / 2.0);
    QPointF move;
    switch (e->key()) {
    case Qt::Key_Plus: zoomBy(1, middle); return;
    case Qt::Key_Minus: zoomBy(-1, middle); return;
    case Qt::Key_Left: move.setX(-80); break;
    case Qt::Key_Right: move.setX(80); break;
    case Qt::Key_Up: move.setY(-80); break;
    case Qt::Key_Down: move.setY(80); break;
    default: QWidget::keyPressEvent(e); return;
    }
    const QPointF center = AppExtras::latLonAt(AppExtras::worldPixel(m_lat, m_lon, m_zoom) + move, m_zoom);
    setCenter(center.y(), center.x(), m_zoom);
}

// ---------------------------------------------------------------------------
// FileTileDelegate
// ---------------------------------------------------------------------------
void FileTileDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QString name = opt.text;
    const QIcon icon = opt.icon;
    opt.text.clear();
    opt.icon = QIcon();
    const QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget); // background, selection and check box
    painter->save();
    const int size = opt.decorationSize.height();
    const QRect box = opt.rect.adjusted(8, 4, -6, -4);
    const QRect iconRect(box.left(), box.center().y() - size / 2, size, size);
    icon.paint(painter, iconRect);
    const QStringList lines = details ? details(index) : QStringList();
    const QFontMetrics fm(opt.font);
    const int left = iconRect.right() + 10;
    int y = box.center().y() - fm.height() * int(lines.size() + 1) / 2;
    painter->setFont(opt.font);
    QColor color = opt.palette.color(QPalette::Text);
    for (int i = -1; i < lines.size(); ++i) {
        const QString text = i < 0 ? name : lines.at(i);
        painter->setPen(color);
        painter->drawText(QRect(left, y, box.right() - left, fm.height()), Qt::AlignVCenter | Qt::AlignLeft,
                          fm.elidedText(text, Qt::ElideRight, box.right() - left));
        y += fm.height();
        color.setAlpha(165);
    }
    painter->restore();
}
