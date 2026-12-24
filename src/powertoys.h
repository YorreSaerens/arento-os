#pragma once
#include <QWidget>
#include <QDialog>
#include <QString>
#include <QStringList>
#include <QPixmap>
#include <QImage>
#include <QColor>
#include <QList>

class QLabel;

struct ClipboardEntry {
    // Stable identity: copies keep it, so duplicates of the same text stay distinguishable
    quint64 id = nextId();
    static quint64 nextId() { static quint64 n = 0; return ++n; }
    bool isImage = false;
    bool pinned = false;
    QString text;
    QPixmap image;
};

// 1. PowerToys Color Picker (Win + Shift + C)
class ColorPickerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ColorPickerDialog(const QImage &screenShot, bool dark, QWidget *parent = nullptr);
    QString pickedHex() const { return m_hex; }

private:
    void updateColor(const QColor &c);
    void pickFromScreen();

    QImage m_shot;
    bool m_dark = false;
    QString m_hex;
    QWidget *m_swatch = nullptr;
    QLabel *m_hexLbl = nullptr;
    QLabel *m_rgbLbl = nullptr;
    QLabel *m_hslLbl = nullptr;
    QLabel *m_zoomLbl = nullptr;
};

class ColorPickerLens : public QWidget
{
    Q_OBJECT
public:
    explicit ColorPickerLens(const QPixmap &screenShot, QWidget *parent = nullptr);

signals:
    void colorPicked(const QColor &color);
    void cancelled();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    QPixmap m_shot;
    QImage m_img;
    QPoint m_pos;
};

// 2. PowerToys Image Resizer (Explorer context menu)
class ImageResizerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ImageResizerDialog(const QStringList &imagePaths, QWidget *parent = nullptr);

private:
    QStringList m_paths;
};

// 3. PowerToys PowerRename (Batch Rename in Explorer)
class PowerRenameDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PowerRenameDialog(const QStringList &filePaths, QWidget *parent = nullptr);

private:
    QStringList m_paths;
};

// 4. Clipboard History v2 (Win + V — Text + Images + Pinning + Plain Text)
class ClipboardHistoryDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ClipboardHistoryDialog(QList<ClipboardEntry> &entries, bool dark, QWidget *parent = nullptr);

signals:
    void entryChosen(const QString &summary);

private:
    void rebuildList();

    QList<ClipboardEntry> &m_entries;
    bool m_dark = false;
    QWidget *m_listHost = nullptr;
};

namespace PowerToys {

// Strips formatting from current clipboard text and triggers Ctrl+V plain paste
void pastePlainText();

// Toggles Always-on-Top on an external X11 window via wmctrl
bool toggleX11AlwaysOnTop(unsigned long xid);

} // namespace PowerToys
