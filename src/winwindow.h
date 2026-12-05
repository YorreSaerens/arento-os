#pragma once
#include <QWidget>
#include <QPoint>
#include <QRect>

class QLabel;
class QPushButton;

class WinWindow : public QWidget
{
    Q_OBJECT
public:
    explicit WinWindow(int id, const QString &title, QWidget *content, QWidget *parent = nullptr);

    int id() const { return m_id; }
    QString title() const;
    void setTitle(const QString &title);
    void setActive(bool active);
    bool isMaximizedState() const { return m_maximized; }
    void toggleMaximize();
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
    void applyStyle();
    bool isInResizeCorner(const QPoint &localPos) const;

    int m_id;
    QWidget *m_titleBar;
    QLabel *m_titleLabel;
    QPushButton *m_minBtn;
    QPushButton *m_maxBtn;
    QPushButton *m_closeBtn;
    QWidget *m_content;

    bool m_active = true;
    bool m_maximized = false;
    bool m_dragging = false;
    bool m_resizing = false;
    QPoint m_dragOffset;
    QPoint m_resizeStartGlobal;
    QSize m_resizeStartSize;
    QRect m_normalGeometry;
    QRect m_workArea;
};
