#pragma once
#include <QWidget>
#include <QList>
#include <QRect>
#include <QPixmap>
#include "winwindow.h"

struct SnapAssistCandidate {
    int winId;
    QString title;
    QPixmap thumbnail;
};

// Translucent blue Fluent glass preview showing where a dragged window will snap
class SnapPreviewOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit SnapPreviewOverlay(QWidget *parent = nullptr);
    void showAt(const QRect &targetRect);
    void hidePreview();

protected:
    void paintEvent(QPaintEvent *e) override;
};

// Windows 11 Top-of-Screen 5-layout Snap Bar (slides down when dragging near top edge)
class SnapBarOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit SnapBarOverlay(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void showAnimated(int desktopWidth);
    void showInteractive(int desktopWidth);
    void hideAnimated();
    WinWindow::SnapZone hitTest(const QPoint &desktopPos);
    WinWindow::SnapZone hoveredZone() const { return m_hoveredZone; }

signals:
    void zoneClicked(WinWindow::SnapZone zone);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;

private:
    struct ZoneTile {
        QRect rect;
        WinWindow::SnapZone zone;
    };
    void rebuildTiles();

    QList<ZoneTile> m_tiles;
    WinWindow::SnapZone m_hoveredZone = WinWindow::SnapNone;
    bool m_dark = false;
    bool m_visibleState = false;
};

// Windows 11 Snap Assist: thumbnail picker in the remaining screen zone after snapping
class SnapAssistOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit SnapAssistOverlay(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void present(const QRect &zoneRect, WinWindow::SnapZone targetZone,
                 const QList<SnapAssistCandidate> &candidates);

signals:
    void candidateChosen(int winId, WinWindow::SnapZone targetZone);
    void dismissed();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    WinWindow::SnapZone m_targetZone = WinWindow::SnapNone;
    bool m_dark = false;
};

// Sleek Virtual Desktop indicator HUD pill during horizontal desktop transitions
class DesktopSwitchHud : public QWidget
{
    Q_OBJECT
public:
    explicit DesktopSwitchHud(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void showDesktopIndex(int current, int total, const QSize &desktopSize);

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    int m_current = 0;
    int m_total = 2;
    bool m_dark = false;
    QTimer *m_hideTimer = nullptr;
};
