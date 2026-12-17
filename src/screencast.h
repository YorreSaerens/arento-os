#pragma once
#include <QDialog>
#include <QWidget>
#include <QList>
#include <QMargins>
#include <QPixmap>
#include <QRect>
#include <QString>

class QPushButton;
class QLabel;

struct ScreenCastSource {
    enum class Kind { Screen, InternalWindow, ExternalWindow };
    Kind kind = Kind::Screen;
    QString id;
    QString title;
    QRect geometry;
    QPixmap thumbnail;
    int internalWinId = -1;
    unsigned long externalXid = 0;
};

// Visual screen & window picker dialog for xdg-desktop-portal-wlr / PipeWire screencasts
class ScreenCastPickerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ScreenCastPickerDialog(const QList<ScreenCastSource> &sources, bool dark, QWidget *parent = nullptr);
    ScreenCastSource selectedSource() const { return m_selected; }
    bool hasSelection() const { return m_hasSelection; }

private:
    ScreenCastSource m_selected;
    bool m_hasSelection = false;
};

// Refreshes an internal-window source from its window (nullptr when it no longer exists).
// Returns false if that window is gone; screens and external windows are left unchanged.
bool revalidateShareSource(ScreenCastSource &src, const QWidget *window);

// Click-through 3px crimson-red border & floating "Stoppen" pill around the actively shared screen/window
class ScreenShareBorderOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit ScreenShareBorderOverlay(QWidget *parent = nullptr);
    void startSharing(const ScreenCastSource &src);
    void updateTargetGeometry(const QRect &rect);
    void stopSharing();
    bool isSharing() const { return m_sharing; }
    ScreenCastSource activeSource() const { return m_source; }

signals:
    void stopRequested();

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    ScreenCastSource m_source;
    bool m_sharing = false;
    QWidget *m_banner = nullptr;
    QLabel *m_bannerLbl = nullptr;
    QPushButton *m_stopBtn = nullptr;
};

namespace ScreenCastPortal {
// Generates and writes ~/.config/xdg-desktop-portal-wlr/config pointing to Arento's visual picker
// Top/left layer-shell margins that put a top-left anchored surface at a global rectangle
QMargins layerMarginsFor(const QRect &global, const QRect &screenGeom);
QString generatePortalWlrConfig();
bool ensurePortalWlrConfigured();
} // namespace ScreenCastPortal
