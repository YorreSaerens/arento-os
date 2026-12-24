#pragma once
#include <QIcon>
#include <QList>
#include <QPair>
#include <QPointer>
#include <QWidget>
#include <functional>

class QTimer;

struct ToastInfo {
    uint id = 0;      // D-Bus notification id; 0 for a message of the shell itself
    QString app;
    QString title;
    QString body;
    QIcon icon;       // empty: the first letter of the app
    QList<QPair<QString, QString>> buttons; // key and label
};

// One notification at the bottom right of the screen
class ToastCard : public QWidget
{
    Q_OBJECT
public:
    ToastCard(const ToastInfo &info, bool dark, QWidget *parent = nullptr);
    uint id() const { return m_info.id; }
    void setInfo(const ToastInfo &info, bool dark);

signals:
    void bodyClicked(uint id, const QString &app);
    void buttonClicked(uint id, const QString &key);
    void closeClicked(uint id);
    void hoverChanged(bool inside);

protected:
    void paintEvent(QPaintEvent *e) override;
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    ToastInfo m_info;
    bool m_dark = false;
};

// The cards that are on screen, newest at the bottom. At most kMaxVisible at a time, and never
// more than fit; the oldest make room and stay in the notification centre.
class ToastStack : public QObject
{
    Q_OBJECT
public:
    static constexpr int kMaxVisible = 3;
    static constexpr int kShowMs = 5000;

    explicit ToastStack(QWidget *desktop);
    void setDarkTheme(bool dark) { m_dark = dark; }
    // Bottom right corner of the area above the taskbar, and the height of that area, both in the
    // coordinates of the desktop widget
    std::function<QRect()> area;
    void add(const ToastInfo &info);
    void remove(uint id);
    void clear();
    int count() const;
    QList<ToastCard *> cards() const;

signals:
    void activated(uint id, const QString &app);
    void actionInvoked(uint id, const QString &key);
    void dismissed(uint id);

private:
    struct Entry {
        QPointer<ToastCard> card;
        QTimer *timer = nullptr;
    };
    void drop(ToastCard *card);
    void relayout();

    QWidget *m_desktop;
    QList<Entry> m_entries;
    bool m_dark = false;
};
