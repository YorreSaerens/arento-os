#pragma once
#include <QWidget>
#include <QPoint>
#include <QRect>

class QLabel;
class QPushButton;
class QTimer;

class WinWindow : public QWidget
{
    Q_OBJECT
public:
    enum SnapZone {
        SnapNone,
        SnapLeft,
        SnapRight,
        SnapLeftTwoThirds,
        SnapRightOneThird,
        SnapTopLeft,
        SnapTopRight,
        SnapBottomLeft,
        SnapBottomRight
    };

    explicit WinWindow(int id, const QString &title, QWidget *content, QWidget *parent = nullptr);
    ~WinWindow() override;

    int id() const { return m_id; }
    QString title() const;
    QWidget *contentWidget() const { return m_content; }
    void setTitleBarContent(QWidget *customWidget);
    void setTitle(const QString &title);
    void setActive(bool active);
    void setDarkTheme(bool dark);
    bool isMaximizedState() const { return m_maximized; }
    void toggleMaximize();
    void snapTo(SnapZone zone);
    void updateWorkArea(const QRect &workArea);

signals:
    void activated(int id);
    void minimizeRequested(int id);
    void closeRequested(int id);
    void titleChanged(int id, const QString &title);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private:
    enum ResizeEdge {
        EdgeNone   = 0,
        EdgeLeft   = 1,
        EdgeRight  = 2,
        EdgeTop    = 4,
        EdgeBottom = 8
    };

    void applyStyle();
    int hitTestEdges(const QPoint &localPos) const;
    void updateCursorForEdges(int edges);
    void showSnapFlyout();
    void hideSnapFlyout();

    int m_id;
    QWidget *m_titleBar;
    QLabel *m_titleLabel;
    QPushButton *m_minBtn;
    QPushButton *m_maxBtn;
    QPushButton *m_closeBtn;
    QWidget *m_content;
    QWidget *m_snapFlyout = nullptr;
    QTimer *m_snapHideTimer = nullptr;

    bool m_active = true;
    bool m_dark = false;
    bool m_maximized = false;
    bool m_dragging = false;
    int m_resizeEdges = EdgeNone;
    QPoint m_dragOffset;
    QPoint m_resizeStartGlobal;
    QRect m_resizeStartGeom;
    QRect m_normalGeometry;
    QRect m_workArea;
};
