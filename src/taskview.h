#pragma once
#include <QWidget>
#include <QIcon>
#include <QColor>
#include <QPixmap>
#include <QList>
#include <QPointer>
#include <functional>

class QTimer;
class QLabel;
class QLineEdit;
class QScrollArea;

// Duration of the Windows 11 overlay show/hide motion (fade + scale, OutCubic):
// 0 when "Visuele effecten" (ui/animations) is switched off.
int overlayAnimationMs();

// One open window as shown by Alt+Tab and Task View.
struct SwitchItem
{
    QString key;     // "i:<winId>" (built-in window) or "x:<xid>" (X11 app window)
    QString title;
    QIcon icon;
    QPixmap thumb;   // live preview; empty = show the app icon instead (e.g. minimized, never seen)
    QSize aspect;    // window size, only used for the preview's aspect ratio
};

// Windows 11-style window card: app icon + title on top, live preview below (8 px corners),
// a subtle card background and close button on hover, and a 2 px accent ring when selected.
class WindowThumbCard : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(int selectionRingWidth READ selectionRingWidth)
    Q_PROPERTY(bool closeButtonVisible READ closeButtonVisible)
public:
    static constexpr int kThumbRadius = 8;
    static constexpr int kRingWidth = 2;

    WindowThumbCard(const SwitchItem &item, int thumbHeight, bool dark, QWidget *parent = nullptr);

    QString key() const { return m_item.key; }
    QString title() const { return m_item.title; }
    bool isSelected() const { return m_selected; }
    void setSelected(bool on);
    int selectionRingWidth() const { return m_selected ? kRingWidth : 0; }
    bool closeButtonVisible() const { return m_closable && (m_selected || m_hover); }
    void setClosable(bool on) { m_closable = on; update(); } // Snap Assist cards have no close button
    QColor ringColor() const;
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
    bool m_closable = true;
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
    // Fades the panel's top-level window in (Alt+Tab first appearance); instant without animations.
    void animateIn();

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
    // Small picture of the desktop, for a screen that cannot be read (Wayland)
    void setFallbackBackdrop(const QPixmap &pm) { m_fallback = pm; }
    void dismiss();

    QList<WindowThumbCard *> cards() const { return m_cards; }
    int selectedIndex() const { return m_sel; }
    // Desktop card of the mounted strip that has the keyboard (-1 = the window cards)
    int focusedDesktopCard() const { return m_deskFocus; }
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
    // Tab / Shift+Tab are handled in keyPressEvent: they cycle the window cards and move on
    // into the cards of a mounted VirtualDesktopStrip
    bool focusNextPrevChild(bool next) override;

private:
    void rebuildCards();
    void relayout();
    void refreshThumbs();
    void animateOpen();

    QList<SwitchItem> m_items;
    QList<WindowThumbCard *> m_cards;
    QPointer<QWidget> m_bottom;
    QPixmap m_backdrop;
    QPixmap m_fallback;
    QLabel *m_empty = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_content = nullptr;
    QTimer *m_refresh = nullptr;
    int m_sel = -1;
    int m_deskFocus = -1;
    int m_thumbH = 200;
    bool m_dark = true;
    // A key handed to the rename editor that it ignores bubbles back up to this overlay
    bool m_forwardingKey = false;
};

// ---------------------------------------------------------------------------
// Virtual desktops strip (bottom of Task View)
// ---------------------------------------------------------------------------

struct DesktopInfo
{
    QString name;     // "Bureaublad 1" or the user's own name
    QPixmap preview;  // wallpaper / desktop snapshot; empty = neutral placeholder
    bool current = false;
};

// One desktop in the Task View strip: name above a small 16:9 preview. Hover shows a card
// background; clicking the name on hover renames it inline. The last card of the strip is the
// "Nieuw bureaublad" card (index -1): a "+" instead of a preview.
class DesktopStripCard : public QWidget
{
    Q_OBJECT
public:
    DesktopStripCard(int index, const DesktopInfo &info, bool dark, QWidget *parent = nullptr);

    int index() const { return m_index; }
    bool isNewDesktopCard() const { return m_index < 0; }
    QString text() const { return m_info.name; }
    bool isCurrent() const { return m_info.current; }
    QRect nameRect() const;
    QRect previewRect() const;
    bool isRenaming() const;
    void beginRename();
    void cancelRename();
    QLineEdit *renameEdit() const { return m_edit; }

    static QSize cardSize() { return QSize(176, 132); }

signals:
    void activated(int index);
    void renamed(int index, const QString &name);
    void windowDropped(int winId, int index);
    void contextMenuRequested(int index, const QPoint &globalPos);

protected:
    void paintEvent(QPaintEvent *e) override;
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    // Keyboard: Enter/Space activates the card, F2 renames it
    void keyPressEvent(QKeyEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    // Enter in the rename editor ends the rename without also activating the card
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void finishRename(bool commit);

    int m_index;
    DesktopInfo m_info;
    bool m_dark;
    bool m_hover = false;
    bool m_hoverName = false;
    bool m_dropTarget = false;
    bool m_pressed = false;
    bool m_renaming = false;
    QLineEdit *m_edit = nullptr;
};

// The Windows 11 virtual-desktop strip: centred desktop cards plus "Nieuw bureaublad".
// Meant for TaskViewOverlay::setBottomWidget().
class VirtualDesktopStrip : public QWidget
{
    Q_OBJECT
public:
    explicit VirtualDesktopStrip(QWidget *parent = nullptr);
    void setDesktops(const QList<DesktopInfo> &desktops, bool dark);
    QList<DesktopStripCard *> cards() const { return m_cards; }
    DesktopStripCard *newDesktopCard() const { return m_newCard; }
    QSize sizeHint() const override;

signals:
    void desktopActivated(int index);
    void newDesktopRequested();
    void desktopRenamed(int index, const QString &name);
    void windowDropped(int winId, int desktopIndex);
    void contextMenuRequested(int index, const QPoint &globalPos);

protected:
    void resizeEvent(QResizeEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    // A card that gets keyboard focus is scrolled into view
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void relayout();

    // Cards scroll horizontally when they are wider than the strip (many desktops)
    QScrollArea *m_scroll = nullptr;
    QWidget *m_content = nullptr;
    QList<DesktopStripCard *> m_cards;
    DesktopStripCard *m_newCard = nullptr;
    bool m_dark = true;
};
