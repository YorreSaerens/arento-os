#pragma once
#include "vtscreen.h"
#include <QAbstractScrollArea>
#include <QPixmap>
#include <QPoint>
#include <QStringList>

class QSocketNotifier;
class QTimer;

// A real terminal: a program on a pseudo terminal (PTY), shown through VtScreen.
// Colours and shortcuts follow Windows Terminal (Campbell scheme).
class TerminalView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit TerminalView(QWidget *parent = nullptr);
    ~TerminalView() override;

    // Starts command (program + arguments) in dir. Returns false when it cannot run.
    bool start(const QStringList &command, const QString &dir);
    bool isRunning() const { return m_pid > 0; }
    void send(const QByteArray &bytes);
    void paste(const QString &text);
    QString selectedText() const;
    void copySelection();
    QString currentDirectory() const; // of the shell; empty when it cannot be read
    // Selects the next match before or after the selection and scrolls to it; goes round once
    bool find(const QString &text, bool backward);
    const VtScreen &screen() const { return m_screen; }

    // Colour scheme of every terminal; kept in the settings
    static QStringList colorSchemes();
    static QString colorScheme();
    static void setColorScheme(const QString &name);
    // Picture behind the text of every terminal; empty for none. Kept in the settings.
    static void setBackgroundPicture(const QString &path);

    // Bytes xterm sends for a key press; empty when the key produces nothing
    static QByteArray keySequence(int key, Qt::KeyboardModifiers mods, const QString &text, bool appCursor);

signals:
    void titleChanged(const QString &title);
    void typed(const QByteArray &bytes); // by the user, not answers of the terminal itself
    void finished(int exitCode);

protected:
    bool event(QEvent *e) override;
    bool viewportEvent(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void inputMethodEvent(QInputMethodEvent *e) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    void readPty();
    void flushWrites();
    void processOutput(const QByteArray &data);
    void closePty();
    void checkChild();
    void updateMetrics();
    void updateGeometryForSize();
    void updateScrollBar(bool stickToBottom);
    void setPointSize(int size);
    QPoint cellAt(const QPoint &pos) const; // x = column, y = absolute line
    bool isSelected(int column, int line) const;
    void clearSelection();
    void type(const QByteArray &bytes);

    VtScreen m_screen;
    int m_master = -1;
    qint64 m_pid = -1;
    QSocketNotifier *m_reader = nullptr;
    QSocketNotifier *m_writer = nullptr;
    QTimer *m_reaper = nullptr;
    QByteArray m_pending;
    QString m_title;
    double m_cellW = 8;
    int m_cellH = 16;
    int m_ascent = 12;
    bool m_hasSelection = false;
    QPoint m_selAnchor, m_selEnd;
    QPixmap m_backdrop; // the picture at the size of this terminal
    int m_backdropVersion = -1;
};
