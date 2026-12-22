#pragma once
#include <QDate>
#include <QWidget>

class QLabel;
class QPushButton;

// Windows 11 calendar flyout month view (notification centre):
// "december 2026" with up/down month buttons, two-letter weekday header
// starting on Monday, today as a filled accent circle, selection as an accent
// ring, days of adjacent months dimmed, no coloured weekends. The mouse wheel
// and the arrow buttons change month.
class FluentCalendar : public QWidget
{
    Q_OBJECT
public:
    explicit FluentCalendar(QWidget *parent = nullptr);

    void setDarkTheme(bool dark);
    bool darkTheme() const { return m_dark; }

    QDate selectedDate() const { return m_selected; }
    void setSelectedDate(const QDate &date);

    // First day of the month currently shown.
    QDate shownMonth() const { return m_month; }
    void showMonth(const QDate &anyDayInMonth);
    void showNextMonth();
    void showPreviousMonth();

    // Test hooks: the date drawn in a grid cell (row 0..5, col 0..6) and the
    // "today" used for highlighting (defaults to QDate::currentDate()).
    QDate dateAt(int row, int col) const;
    void setToday(const QDate &today);
    QDate today() const;
    QString monthTitle() const;
    void setWeekNumbers(bool on);
    static int weekOfRow(const QDate &monday) { return monday.weekNumber(); } // ISO 8601, as in Belgium and the Netherlands

    QSize sizeHint() const override;

    // Accessibility: the painted day cells are exposed as 42 table cells.
    static constexpr int kCellCount = 42;
    QRect cellRectAt(int index) const { return cellRect(index / 7, index % 7); }
    QDate dateAtIndex(int index) const { return dateAt(index / 7, index % 7); }
    int indexOfDate(const QDate &date) const; // -1 when not in the visible grid
    static QString accessibleDateName(const QDate &date);

signals:
    void selectedDateChanged(const QDate &date);
    void shownMonthChanged(const QDate &firstOfMonth);

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QRect gridRect() const;
    QRect cellRect(int row, int col) const;
    bool cellAt(const QPoint &pos, int *row, int *col) const;
    void retint();
    void notifyAccessibleSelection();

    QLabel *m_title = nullptr;
    QPushButton *m_up = nullptr;
    QPushButton *m_down = nullptr;
    QDate m_month;
    QDate m_selected;
    QDate m_today;
    int m_hoverRow = -1;
    int m_hoverCol = -1;
    bool m_dark = false;
    bool m_weekNumbers = false;
};
