#pragma once
#include <QWidget>
#include <QIcon>
#include <QPixmap>
#include <QList>
#include <QPointer>
#include <functional>

class QTimer;
class QLabel;
class QScrollArea;

// One open window as shown by Alt+Tab and Task View.
struct SwitchItem
{
    QString key;     // "i:<winId>" (built-in window) or "x:<xid>" (X11 app window)
    QString title;
    QIcon icon;
    QPixmap thumb;   // live preview; empty = show the app icon instead (e.g. minimized, never seen)
    QSize aspect;    // window size, only used for the preview's aspect ratio
};

// Windows 11-style window card: app icon + title on top, live preview below,
// a close button on hover/selection and a rounded selection outline.
class WindowThumbCard : public QWidget
{
    Q_OBJECT
public:
    WindowThumbCard(const SwitchItem &item, int thumbHeight, bool dark, QWidget *parent = nullptr);

    QString key() const { return m_item.key; }
    QString title() const { return m_item.title; }
    bool isSelected() const { return m_selected; }
    void setSelected(bool on);
    bool hasThumb() const { return !m_item.thumb.isNull(); }
    void setThumb(const QPixmap &pm);
    QRect closeRect() const;
    QRect thumbRect() const;
    QSize sizeHint() const override;

    // Card size for a window of the given size at the given preview height (no widget needed).
    static QSize cardSizeFor(const QSize &aspect, int thumbHeight);
    static QSize thumbSizeFor(const QSize &aspect, int thumbHeight);

signals:
    void activated(const QString &key);
    void closeRequested(const QString &key);
    void contextMenuRequested(const QString &key, const QPoint &globalPos);

protected:
    void contextMenuEvent(QContextMenuEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    SwitchItem m_item;
    int m_thumbH;
    bool m_dark;
    bool m_selected = false;
    bool m_hover = false;
    bool m_hoverClose = false;
    bool m_pressed = false;
    QPoint m_pressPos;
};

// Blurred copy of what is on screen in globalRect (acrylic backdrop that works without
// compositor blur). Empty when the screen cannot be grabbed.
QPixmap blurredScreenBackdrop(const QRect &globalRect);

// Rounded acrylic surface: blurred backdrop + theme tint + hairline border (Alt+Tab panel).
class AcrylicPanel : public QWidget
{
public:
    explicit AcrylicPanel(bool dark, QWidget *parent = nullptr);
    void setBackdrop(const QPixmap &pm) { m_backdrop = pm; update(); }
    bool hasBackdrop() const { return !m_backdrop.isNull(); }

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    QPixmap m_backdrop;
    bool m_dark;
};

// Centered rows of cards, wrapped at maxWidth. Returns one rect per size, relative to area.
// When the rows are taller than the area they start at its top (the caller scrolls).
QList<QRect> layoutThumbCards(const QList<QSize> &sizes, const QRect &area, int spacing);

// Largest preview height (multiple of 10, minH..maxH) whose card layout fits the area;
// minH when even that does not fit (the caller then scrolls).
int fitThumbHeightIn(const QList<QSize> &aspects, const QRect &area, int spacing, int maxH, int minH);
bool thumbLayoutFits(const QList<QSize> &aspects, const QRect &area, int spacing, int thumbH);

// Full-screen Task View (Win+Tab): every open window as a live card above all apps,
// with the virtual-desktop strip at the bottom.
class TaskViewOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit TaskViewOverlay(QWidget *parent = nullptr);

    void setItems(const QList<SwitchItem> &items, bool dark);
    void setBottomWidget(QWidget *w); // reparented into the overlay, kept at the bottom
    QWidget *bottomWidget() const { return m_bottom; }
    void open(const QRect &area);
    void dismiss();

    QList<WindowThumbCard *> cards() const { return m_cards; }
    int selectedIndex() const { return m_sel; }
    void setSelectedIndex(int idx);
    int thumbHeight() const { return m_thumbH; }
    QRect cardsArea() const;
    // True when the cards do not fit even at the smallest preview size: the grid scrolls.
    bool isScrollable() const;
    QScrollArea *scrollArea() const { return m_scroll; }

    // Supplies fresh previews while the overlay is open (key, max size).
    std::function<QPixmap(const QString &, const QSize &)> thumbProvider;

    // Largest preview height (multiple of 10, 110..260) whose layout fits the area.
    static int fitThumbHeight(const QList<QSize> &aspects, const QRect &area, int spacing);

signals:
    void activateRequested(const QString &key);
    void closeRequested(const QString &key);
    void contextMenuRequested(const QString &key, const QPoint &globalPos);
    void dismissed();

protected:
    void paintEvent(QPaintEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    void rebuildCards();
    void relayout();
    void refreshThumbs();

    QList<SwitchItem> m_items;
    QList<WindowThumbCard *> m_cards;
    QPointer<QWidget> m_bottom;
    QPixmap m_backdrop;
    QLabel *m_empty = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_content = nullptr;
    QTimer *m_refresh = nullptr;
    int m_sel = -1;
    int m_thumbH = 200;
    bool m_dark = true;
};
