#include "fluentcalendar.h"
#include "uitranslate.h"
#include "fluentfont.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QPushButton>
#include <QWheelEvent>
#include <QAccessible>
#include <QAccessibleWidget>
#include <QPointer>
#include <QHash>

namespace {
constexpr int kHeaderHeight = 40;   // month title + arrows
constexpr int kWeekdayHeight = 32;  // "ma di wo ..."
constexpr int kCell = 40;           // Windows 11 day cell
constexpr int kRows = 6;
constexpr int kCols = 7;

QLocale interfaceLocale() { return UiTranslate::locale(); }
} // namespace

namespace {
QAccessibleInterface *calendarAccessibleFactory(const QString &className, QObject *object);
}

FluentCalendar::FluentCalendar(QWidget *parent)
    : QWidget(parent)
{
    static const bool a11yFactory = [] { QAccessible::installFactory(calendarAccessibleFactory); return true; }();
    Q_UNUSED(a11yFactory);
    setObjectName("fluentCalendar");
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_StyledBackground, false);

    m_title = new QLabel(this);
    m_title->setObjectName("calMonthTitle");
    m_up = new QPushButton(this);
    m_down = new QPushButton(this);
    for (auto *b : {m_up, m_down}) {
        b->setObjectName("calNavBtn");
        b->setFixedSize(32, 32);
        b->setFocusPolicy(Qt::NoFocus);
        b->setCursor(Qt::PointingHandCursor);
    }
    m_up->setToolTip(QStringLiteral("Vorige maand"));
    m_down->setToolTip(QStringLiteral("Volgende maand"));
    m_up->setAccessibleName(m_up->toolTip());
    m_down->setAccessibleName(m_down->toolTip());
    // Fallback glyphs when the Fluent icon font is unavailable
    // Windows 11 uses up/down chevrons next to the month title
    if (!FluentFont::tag(m_up, QStringLiteral("chevron_up"), 16))
        m_up->setText(QStringLiteral("▲"));
    if (!FluentFont::tag(m_down, QStringLiteral("chevron_down"), 16))
        m_down->setText(QStringLiteral("▼"));

    auto *head = new QHBoxLayout;
    head->setContentsMargins(4, 0, 0, 0);
    head->setSpacing(2);
    head->addWidget(m_title, 1);
    head->addWidget(m_up);
    head->addWidget(m_down);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addLayout(head);
    outer->addStretch(1);

    connect(m_up, &QPushButton::clicked, this, &FluentCalendar::showPreviousMonth);
    connect(m_down, &QPushButton::clicked, this, &FluentCalendar::showNextMonth);

    setMinimumSize(sizeHint());
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    m_selected = QDate::currentDate();
    showMonth(m_selected);
    setDarkTheme(false);
}

QSize FluentCalendar::sizeHint() const
{
    return QSize(kCols * kCell, kHeaderHeight + kWeekdayHeight + kRows * kCell);
}

void FluentCalendar::setDarkTheme(bool dark)
{
    m_dark = dark;
    const QString fg = dark ? "#ffffff" : "#1a1a1a";
    const QString hover = dark ? "rgba(255,255,255,15)" : "rgba(0,0,0,10)";
    setStyleSheet(QString(
        "QLabel#calMonthTitle { color: %1; font-size: 14px; font-weight: 600; background: transparent; }"
        "QPushButton#calNavBtn { background: transparent; color: %1; border: none; border-radius: 4px; font-size: 9px; }"
        "QPushButton#calNavBtn:hover { background: %2; }")
        .arg(fg, hover));
    retint();
    update();
}

void FluentCalendar::retint()
{
    FluentFont::retint(this, m_dark);
}

void FluentCalendar::setSelectedDate(const QDate &date)
{
    if (!date.isValid())
        return;
    const bool changed = date != m_selected;
    m_selected = date;
    // Also when the date is unchanged: Home must bring today's month back into view
    if (date.year() != m_month.year() || date.month() != m_month.month())
        showMonth(date);
    update();
    if (changed) {
        notifyAccessibleSelection();
        emit selectedDateChanged(date);
    }
}

void FluentCalendar::showMonth(const QDate &anyDayInMonth)
{
    if (!anyDayInMonth.isValid())
        return;
    const QDate first(anyDayInMonth.year(), anyDayInMonth.month(), 1);
    const bool changed = first != m_month;
    m_month = first;
    m_title->setText(monthTitle());
    update();
    if (changed)
        emit shownMonthChanged(m_month);
}

void FluentCalendar::showNextMonth() { showMonth(m_month.addMonths(1)); }
void FluentCalendar::showPreviousMonth() { showMonth(m_month.addMonths(-1)); }

QString FluentCalendar::monthTitle() const
{
    // Windows NL: "december 2026" (lower case month)
    return interfaceLocale().toString(m_month, QStringLiteral("MMMM yyyy"));
}

void FluentCalendar::setToday(const QDate &today)
{
    m_today = today;
    update();
}

QDate FluentCalendar::today() const
{
    return m_today.isValid() ? m_today : QDate::currentDate();
}

// ---------------------------------------------------------------------------
// Accessibility: a table whose 42 cells are the painted days
// ---------------------------------------------------------------------------
namespace {

class CalendarCellAccessible : public QAccessibleInterface
{
public:
    CalendarCellAccessible(FluentCalendar *cal, int index) : m_cal(cal), m_index(index) {}
    bool isValid() const override { return !m_cal.isNull(); }
    QObject *object() const override { return nullptr; }
    QWindow *window() const override { return m_cal ? m_cal->window()->windowHandle() : nullptr; }
    QAccessibleInterface *childAt(int, int) const override { return nullptr; }
    QAccessibleInterface *parent() const override { return QAccessible::queryAccessibleInterface(m_cal.data()); }
    QAccessibleInterface *child(int) const override { return nullptr; }
    int childCount() const override { return 0; }
    int indexOfChild(const QAccessibleInterface *) const override { return -1; }
    QString text(QAccessible::Text t) const override
    {
        if (!m_cal || t != QAccessible::Name)
            return QString();
        const QDate d = m_cal->dateAtIndex(m_index);
        QString name = FluentCalendar::accessibleDateName(d);
        if (d == m_cal->today())
            name += QStringLiteral(", vandaag");
        return name;
    }
    void setText(QAccessible::Text, const QString &) override {}
    QRect rect() const override
    {
        if (!m_cal)
            return QRect();
        const QRect r = m_cal->cellRectAt(m_index);
        return QRect(m_cal->mapToGlobal(r.topLeft()), r.size());
    }
    QAccessible::Role role() const override { return QAccessible::Cell; }
    QAccessible::State state() const override
    {
        QAccessible::State s;
        s.selectable = true;
        s.focusable = true;
        if (!m_cal)
            return s;
        const QDate d = m_cal->dateAtIndex(m_index);
        s.selected = d == m_cal->selectedDate();
        s.focused = s.selected && m_cal->hasFocus();
        s.invisible = !m_cal->isVisible();
        return s;
    }

private:
    QPointer<FluentCalendar> m_cal;
    int m_index;
};

class CalendarAccessible : public QAccessibleWidget
{
public:
    explicit CalendarAccessible(FluentCalendar *cal) : QAccessibleWidget(cal, QAccessible::Table) {}
    ~CalendarAccessible() override
    {
        for (QAccessible::Id id : std::as_const(m_cellIds))
            QAccessible::deleteAccessibleInterface(id);
    }
    FluentCalendar *calendar() const { return static_cast<FluentCalendar *>(widget()); }
    int childCount() const override { return QAccessibleWidget::childCount() + FluentCalendar::kCellCount; }
    QAccessibleInterface *child(int index) const override
    {
        const int base = QAccessibleWidget::childCount();
        if (index < base)
            return QAccessibleWidget::child(index);
        const int cell = index - base;
        if (cell < 0 || cell >= FluentCalendar::kCellCount)
            return nullptr;
        return cellInterface(cell);
    }
    int indexOfChild(const QAccessibleInterface *child) const override
    {
        for (auto it = m_cellIds.cbegin(); it != m_cellIds.cend(); ++it) {
            if (QAccessible::accessibleInterface(it.value()) == child)
                return QAccessibleWidget::childCount() + it.key();
        }
        return QAccessibleWidget::indexOfChild(child);
    }
    QAccessibleInterface *childAt(int x, int y) const override
    {
        if (!calendar()) return nullptr;
        for (int i = 0; i < FluentCalendar::kCellCount; ++i) {
            const QRect r = calendar()->cellRectAt(i);
            if (QRect(calendar()->mapToGlobal(r.topLeft()), r.size()).contains(x, y))
                return cellInterface(i);
        }
        return QAccessibleWidget::childAt(x, y);
    }
    QString text(QAccessible::Text t) const override
    {
        if (!calendar()) return QString();
        if (t == QAccessible::Name)
            return QStringLiteral("Kalender, %1").arg(calendar()->monthTitle());
        if (t == QAccessible::Value && calendar()->selectedDate().isValid())
            return FluentCalendar::accessibleDateName(calendar()->selectedDate());
        return QAccessibleWidget::text(t);
    }
    QAccessibleInterface *cellInterface(int cell) const
    {
        auto it = m_cellIds.constFind(cell);
        if (it != m_cellIds.cend())
            return QAccessible::accessibleInterface(it.value());
        auto *iface = new CalendarCellAccessible(calendar(), cell);
        m_cellIds.insert(cell, QAccessible::registerAccessibleInterface(iface));
        return iface;
    }

private:
    mutable QHash<int, QAccessible::Id> m_cellIds;
};

QAccessibleInterface *calendarAccessibleFactory(const QString &className, QObject *object)
{
    if (className == QLatin1String("FluentCalendar") && object && object->isWidgetType())
        return new CalendarAccessible(static_cast<FluentCalendar *>(object));
    return nullptr;
}

} // namespace

QString FluentCalendar::accessibleDateName(const QDate &date)
{
    return UiTranslate::locale().toString(date, QStringLiteral("dddd d MMMM yyyy"));
}

int FluentCalendar::indexOfDate(const QDate &date) const
{
    if (!date.isValid()) return -1;
    const int i = int(dateAt(0, 0).daysTo(date));
    return (i >= 0 && i < kCellCount) ? i : -1;
}

void FluentCalendar::notifyAccessibleSelection()
{
    if (!QAccessible::isActive())
        return;
    const int idx = indexOfDate(m_selected);
    auto *iface = QAccessible::queryAccessibleInterface(this);
    if (idx < 0 || !iface)
        return;
    QAccessibleInterface *cell = iface->child(iface->childCount() - kCellCount + idx);
    if (!cell)
        return;
    QAccessibleEvent sel(cell, QAccessible::Selection);
    QAccessible::updateAccessibility(&sel);
    if (hasFocus()) {
        QAccessibleEvent focus(cell, QAccessible::Focus);
        QAccessible::updateAccessibility(&focus);
    }
}

QDate FluentCalendar::dateAt(int row, int col) const
{
    // Monday-first grid; the month starts in the first row
    const int lead = m_month.dayOfWeek() - 1; // 0 = Monday
    return m_month.addDays(row * kCols + col - lead);
}

QRect FluentCalendar::gridRect() const
{
    const int w = kCols * kCell;
    const int x = qMax(0, (width() - w) / 2);
    return QRect(x, kHeaderHeight + kWeekdayHeight, w, kRows * kCell);
}

QRect FluentCalendar::cellRect(int row, int col) const
{
    const QRect g = gridRect();
    return QRect(g.x() + col * kCell, g.y() + row * kCell, kCell, kCell);
}

bool FluentCalendar::cellAt(const QPoint &pos, int *row, int *col) const
{
    const QRect g = gridRect();
    if (!g.contains(pos))
        return false;
    *col = qBound(0, (pos.x() - g.x()) / kCell, kCols - 1);
    *row = qBound(0, (pos.y() - g.y()) / kCell, kRows - 1);
    return true;
}

void FluentCalendar::setWeekNumbers(bool on)
{
    m_weekNumbers = on;
    update();
}

void FluentCalendar::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    setWeekNumbers(QSettings("Arento", "ArentoOS").value("calendar/weekNumbers", false).toBool());
}

void FluentCalendar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const QColor text = m_dark ? QColor("#ffffff") : QColor("#1a1a1a");
    const QColor dim = m_dark ? QColor(255, 255, 255, 110) : QColor(0, 0, 0, 110);
    const QColor accent = m_dark ? QColor("#60cdff") : QColor("#005fb8");
    const QColor onAccent = m_dark ? QColor("#000000") : QColor("#ffffff");
    const QColor hover = m_dark ? QColor(255, 255, 255, 15) : QColor(0, 0, 0, 10);

    // Weekday header: ma di wo do vr za zo (no weekend colouring, like Windows)
    QFont wf = font();
    wf.setPixelSize(12);
    p.setFont(wf);
    p.setPen(text);
    const QRect g = gridRect();
    for (int c = 0; c < kCols; ++c) {
        const QString name = interfaceLocale().dayName(c + 1, QLocale::ShortFormat).left(2);
        p.drawText(QRect(g.x() + c * kCell, kHeaderHeight, kCell, kWeekdayHeight), Qt::AlignCenter, name);
    }

    if (m_weekNumbers && g.x() >= 20) { // in the margin next to the grid
        p.setPen(dim);
        for (int r = 0; r < kRows; ++r)
            p.drawText(QRect(0, g.y() + r * kCell, g.x(), kCell), Qt::AlignCenter, QString::number(weekOfRow(dateAt(r, 0))));
    }

    QFont df = font();
    df.setPixelSize(13);
    const QDate now = today();
    for (int r = 0; r < kRows; ++r) {
        for (int c = 0; c < kCols; ++c) {
            const QDate d = dateAt(r, c);
            const QRectF cell = QRectF(cellRect(r, c));
            const QRectF circle = cell.adjusted(3, 3, -3, -3);
            const bool inMonth = d.month() == m_month.month();
            const bool isToday = d == now;
            const bool isSelected = d == m_selected;
            const bool isHover = r == m_hoverRow && c == m_hoverCol;

            if (isToday) {
                p.setPen(Qt::NoPen);
                p.setBrush(isHover ? accent.lighter(m_dark ? 112 : 118) : accent);
                p.drawEllipse(circle);
                if (isSelected) {
                    // Windows draws an inner ring when today is also selected
                    p.setPen(QPen(onAccent, 1.5));
                    p.setBrush(Qt::NoBrush);
                    p.drawEllipse(circle.adjusted(2.5, 2.5, -2.5, -2.5));
                }
            } else {
                if (isHover) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(hover);
                    p.drawEllipse(circle);
                }
                if (isSelected) {
                    p.setPen(QPen(accent, 1.5));
                    p.setBrush(Qt::NoBrush);
                    p.drawEllipse(circle.adjusted(0.75, 0.75, -0.75, -0.75));
                }
            }

            QFont f = df;
            f.setWeight(isToday ? QFont::DemiBold : QFont::Normal);
            p.setFont(f);
            p.setPen(isToday ? onAccent : (inMonth ? text : dim));
            p.drawText(cell, Qt::AlignCenter, QString::number(d.day()));
        }
    }
}

void FluentCalendar::mousePressEvent(QMouseEvent *event)
{
    int r = 0, c = 0;
    if (event->button() == Qt::LeftButton && cellAt(event->position().toPoint(), &r, &c)) {
        setSelectedDate(dateAt(r, c));
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void FluentCalendar::mouseMoveEvent(QMouseEvent *event)
{
    int r = -1, c = -1;
    if (!cellAt(event->position().toPoint(), &r, &c))
        r = c = -1;
    if (r != m_hoverRow || c != m_hoverCol) {
        m_hoverRow = r;
        m_hoverCol = c;
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void FluentCalendar::leaveEvent(QEvent *event)
{
    m_hoverRow = m_hoverCol = -1;
    update();
    QWidget::leaveEvent(event);
}

void FluentCalendar::wheelEvent(QWheelEvent *event)
{
    const int dy = event->angleDelta().y();
    if (dy > 0)
        showPreviousMonth();
    else if (dy < 0)
        showNextMonth();
    event->accept();
}

void FluentCalendar::keyPressEvent(QKeyEvent *event)
{
    QDate d = m_selected.isValid() ? m_selected : today();
    switch (event->key()) {
    case Qt::Key_Left: d = d.addDays(-1); break;
    case Qt::Key_Right: d = d.addDays(1); break;
    case Qt::Key_Up: d = d.addDays(-7); break;
    case Qt::Key_Down: d = d.addDays(7); break;
    case Qt::Key_PageUp: d = d.addMonths(-1); break;
    case Qt::Key_PageDown: d = d.addMonths(1); break;
    case Qt::Key_Home: d = today(); break;
    default: QWidget::keyPressEvent(event); return;
    }
    setSelectedDate(d);
    event->accept();
}
