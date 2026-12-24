#include "toaststack.h"
#include "acrylic.h"
#include "displaybackend.h"
#include "popups.h"
#include "theme.h"
#include <QEnterEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

ToastCard::ToastCard(const ToastInfo &info, bool dark, QWidget *parent) : QWidget(parent)
{
    setFixedWidth(364);
    setCursor(Qt::ArrowCursor);
    setInfo(info, dark);
}

void ToastCard::setInfo(const ToastInfo &info, bool dark)
{
    m_info = info;
    m_dark = dark;
    if (layout()) {
        const auto old = findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
        for (QWidget *w : old) {
            w->hide();
            w->deleteLater();
        }
        delete layout();
    }
    const ArentoTheme::Tokens t = ArentoTheme::tokens(dark);
    const QString text = t.textPrimary.name(), muted = t.textSecondary.name();
    // Apps choose these texts: never read them as HTML
    auto label = [this](const QString &s, const QString &css) {
        auto *l = new QLabel(this);
        l->setTextFormat(Qt::PlainText);
        l->setText(s);
        l->setStyleSheet("background: transparent; border: none; " + css);
        l->setAttribute(Qt::WA_TransparentForMouseEvents);
        return l;
    };
    auto *col = new QVBoxLayout(this);
    col->setContentsMargins(16, 10, 10, 14);
    col->setSpacing(6);

    auto *head = new QHBoxLayout;
    head->setSpacing(8);
    const QString app = info.app.isEmpty() ? QStringLiteral("Arento OS") : info.app;
    auto *icon = label(QString(), QString());
    icon->setFixedSize(16, 16);
    QPixmap pm = info.icon.pixmap(QSize(16, 16), devicePixelRatioF());
    if (pm.isNull()) {
        pm = QPixmap(QSize(16, 16) * devicePixelRatioF());
        pm.setDevicePixelRatio(devicePixelRatioF());
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(t.accent);
        p.drawRoundedRect(QRectF(0, 0, 16, 16), 4, 4);
        QFont f = font();
        f.setPixelSize(10);
        f.setBold(true);
        p.setFont(f);
        p.setPen(dark ? Qt::black : Qt::white);
        p.drawText(QRectF(0, 0, 16, 16), Qt::AlignCenter, app.left(1).toUpper());
    }
    icon->setPixmap(pm);
    head->addWidget(icon);
    head->addWidget(label(app, "font-size: 12px; color: " + text + ";"), 1);
    auto *close = new QToolButton(this);
    close->setText(QStringLiteral("\u2715"));
    close->setFixedSize(28, 26);
    close->setAccessibleName(QStringLiteral("Melding sluiten"));
    close->setStyleSheet(QString("QToolButton { border: none; border-radius: 4px; background: transparent; color: %1; font-size: 11px; }"
                                 "QToolButton:hover { background: rgba(128,128,128,48); }").arg(text));
    connect(close, &QToolButton::clicked, this, [this] { emit closeClicked(m_info.id); });
    head->addWidget(close);
    col->addLayout(head);

    auto *title = label(info.title, "font-size: 14px; font-weight: 600; color: " + text + ";");
    title->setWordWrap(true);
    col->addWidget(title);
    if (!info.body.isEmpty()) {
        QString shown = info.body.trimmed();
        if (shown.size() > 240)
            shown = shown.left(239) + QChar(0x2026);
        auto *body = label(shown, "font-size: 13px; color: " + muted + ";");
        body->setWordWrap(true);
        col->addWidget(body);
    }
    if (!info.buttons.isEmpty()) {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 6, 6, 0);
        row->setSpacing(8);
        for (const auto &b : info.buttons) {
            auto *btn = new QPushButton(QString(b.second).replace('&', "&&"), this);
            btn->setMinimumHeight(32);
            btn->setStyleSheet(QString("QPushButton { border: 1px solid rgba(128,128,128,70); border-radius: 4px; padding: 5px 8px;"
                                       " font-size: 13px; background: rgba(128,128,128,28); color: %1; }"
                                       "QPushButton:hover { background: rgba(128,128,128,56); }").arg(text));
            connect(btn, &QPushButton::clicked, this, [this, key = b.first] { emit buttonClicked(m_info.id, key); });
            row->addWidget(btn, 1);
        }
        col->addLayout(row);
    }
    setAccessibleName(app + ": " + info.title);
    setAccessibleDescription(info.body);
    // A wrapped label only knows its height for a given width
    setFixedHeight(col->hasHeightForWidth() ? col->heightForWidth(width()) : col->sizeHint().height());
    update();
}

void ToastCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const ArentoTheme::Tokens t = ArentoTheme::tokens(m_dark);
    p.setPen(QPen(t.borderSubtle, 1));
    p.setBrush(m_dark ? QColor(0x2c, 0x2c, 0x2c) : QColor(0xf9, 0xf9, 0xf9));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
}

void ToastCard::enterEvent(QEnterEvent *e)
{
    emit hoverChanged(true);
    QWidget::enterEvent(e);
}

void ToastCard::leaveEvent(QEvent *e)
{
    emit hoverChanged(false);
    QWidget::leaveEvent(e);
}

void ToastCard::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && rect().contains(e->position().toPoint()))
        emit bodyClicked(m_info.id, m_info.app);
}

ToastStack::ToastStack(QWidget *desktop) : QObject(desktop), m_desktop(desktop) {}

int ToastStack::count() const
{
    return int(cards().size());
}

QList<ToastCard *> ToastStack::cards() const
{
    QList<ToastCard *> out;
    for (const Entry &e : m_entries) {
        if (e.card)
            out << e.card;
    }
    return out;
}

void ToastStack::add(const ToastInfo &info)
{
    if (info.id != 0) { // the same notification with a new text
        for (const Entry &e : std::as_const(m_entries)) {
            if (e.card && e.card->id() == info.id) {
                e.card->setInfo(info, m_dark);
                e.timer->start();
                relayout();
                return;
            }
        }
    }
    while (count() >= kMaxVisible)
        drop(cards().first());

    auto *card = new ToastCard(info, m_dark, m_desktop);
    if (DisplayBackend::isX11() || DisplayBackend::isWayland())
        PopupHost::makeFloating(card, this, PopupHost::Options{true, false, false});
    auto *timer = new QTimer(card);
    timer->setSingleShot(true);
    timer->setInterval(kShowMs);
    connect(timer, &QTimer::timeout, card, [this, card] { drop(card); });
    // Like Windows: it stays as long as the pointer is on it
    connect(card, &ToastCard::hoverChanged, timer, [timer](bool inside) { inside ? timer->stop() : timer->start(); });
    connect(card, &ToastCard::closeClicked, this, [this, card](uint id) {
        drop(card);
        if (id != 0)
            emit dismissed(id);
    });
    connect(card, &ToastCard::buttonClicked, this, [this, card](uint id, const QString &key) {
        drop(card);
        emit actionInvoked(id, key);
    });
    connect(card, &ToastCard::bodyClicked, this, [this, card](uint id, const QString &app) {
        drop(card);
        if (id != 0)
            emit activated(id, app);
    });
    m_entries.append({card, timer});
    relayout();
    timer->start();
}

void ToastStack::remove(uint id)
{
    const auto all = cards();
    for (ToastCard *c : all) {
        if (id != 0 && c->id() == id)
            drop(c);
    }
}

void ToastStack::clear()
{
    const auto all = cards();
    for (ToastCard *c : all)
        drop(c);
}

void ToastStack::drop(ToastCard *card)
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).card == card) {
            m_entries.removeAt(i);
            break;
        }
    }
    card->hide();
    card->deleteLater();
    relayout();
}

void ToastStack::relayout()
{
    const QRect box = area ? area() : m_desktop->rect();
    int bottom = box.bottom() - 11;
    for (int i = int(m_entries.size()) - 1; i >= 0; --i) {
        ToastCard *card = m_entries.at(i).card;
        if (!card)
            continue;
        const QPoint local(box.right() - card->width() - 11, bottom - card->height());
        if (local.y() < box.top() && i < m_entries.size() - 1) { // no room for the older ones
            drop(card);
            return;
        }
        card->move(card->isWindow() ? m_desktop->mapToGlobal(local) : local);
        if (!card->isVisible()) {
            if (card->isWindow())
                PopupHost::present(card);
            else
                card->show();
        } else {
            PopupHost::syncPlacement(card);
        }
        card->raise();
        bottom = local.y() - 8;
    }
}
