#include "fluentcalendar.h"
#include "fluentfont.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QWheelEvent>

namespace {
constexpr int kHeaderHeight = 40;   // month title + arrows
constexpr int kWeekdayHeight = 32;  // "ma di wo ..."
constexpr int kCell = 40;           // Windows 11 day cell
constexpr int kRows = 6;
constexpr int kCols = 7;

QLocale dutch() { return QLocale(QLocale::Dutch, QLocale::Netherlands); }
} // namespace

FluentCalendar::FluentCalendar(QWidget *parent)
    : QWidget(parent)
{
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
    if (!FluentFont::tag(m_up, QStringLiteral("caret_up"), 16))
        m_up->setText(QStringLiteral("▲"));
    if (!FluentFont::tag(m_down, QStringLiteral("caret_down"), 16))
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
    if (!date.isValid() || date == m_selected)
        return;
    m_selected = date;
    if (date.year() != m_month.year() || date.month() != m_month.month())
        showMonth(date);
    update();
    emit selectedDateChanged(date);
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
    return dutch().toString(m_month, QStringLiteral("MMMM yyyy"));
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
        const QString name = dutch().dayName(c + 1, QLocale::ShortFormat).left(2);
        p.drawText(QRect(g.x() + c * kCell, kHeaderHeight, kCell, kWeekdayHeight), Qt::AlignCenter, name);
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
