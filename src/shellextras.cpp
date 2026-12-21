#include "shellextras.h"
#include "icons.h"
#include "settingsui.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QGuiApplication>
#include <QLocale>
#include <QMap>
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>

namespace ShellExtras {

using namespace SettingsUi;

QList<FooterFolder> footerFolders()
{
    return {{"settings", "Instellingen", "settings"}, {"explorer", "Verkenner", "folder"}, {"documents", "Documenten", "document"},
            {"downloads", "Downloads", "download"}, {"music", "Muziek", "music"}, {"pictures", "Afbeeldingen", "image"},
            {"videos", "Video's", "video"}, {"home", "Persoonlijke map", "home"}};
}

QString footerFolderPath(const QString &id)
{
    static const QMap<QString, QStandardPaths::StandardLocation> places{
        {"documents", QStandardPaths::DocumentsLocation}, {"downloads", QStandardPaths::DownloadLocation},
        {"music", QStandardPaths::MusicLocation}, {"pictures", QStandardPaths::PicturesLocation},
        {"videos", QStandardPaths::MoviesLocation}, {"explorer", QStandardPaths::HomeLocation}, {"home", QStandardPaths::HomeLocation}};
    return places.contains(id) ? QStandardPaths::writableLocation(places.value(id)) : QString();
}

QString appCategory(const QString &categories)
{
    const QStringList c = categories.split(';', Qt::SkipEmptyParts);
    // The first match counts: a game launcher is also "Network"
    static const QList<QPair<QString, QString>> groups{
        {"Game", "Games"}, {"Development", "Ontwikkeling"}, {"Graphics", "Creatief"}, {"AudioVideo", "Muziek en video"},
        {"Audio", "Muziek en video"}, {"Video", "Muziek en video"}, {"Office", "Productiviteit"}, {"Education", "Onderwijs"},
        {"Science", "Onderwijs"}, {"Network", "Internet"}, {"Settings", "Systeem"}, {"System", "Systeem"}, {"Utility", "Hulpprogramma's"}};
    for (const auto &g : groups) {
        if (c.contains(g.first))
            return g.second;
    }
    return QStringLiteral("Overige");
}

bool canHibernate(const QString &powerStates, const QString &swaps)
{
    // /proc/swaps has a line of titles; zram lives in memory and is lost without power
    for (const QString &line : swaps.split('\n', Qt::SkipEmptyParts).mid(1)) {
        if (!line.startsWith(QLatin1String("/dev/zram")))
            return powerStates.split(' ', Qt::SkipEmptyParts).contains(QLatin1String("disk"));
    }
    return false;
}

bool canHibernate()
{
    QFile states("/sys/power/state"), swaps("/proc/swaps");
    if (!states.open(QIODevice::ReadOnly) || !swaps.open(QIODevice::ReadOnly))
        return false;
    return canHibernate(QString::fromUtf8(states.readAll()).simplified(), QString::fromUtf8(swaps.readAll()));
}

QWidget *screenSaverCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const QStringList modes{"", "clock", "bubbles", "black"};
    auto *mode = addCombo(addCard(box, "Schermbeveiliging", "Verdwijnt zodra je de muis of een toets gebruikt"), {"Geen", "Klok", "Bellen", "Zwart scherm"},
                          qMax(0, int(modes.indexOf(settings().value("screensaver/mode").toString()))), "Schermbeveiliging");
    QObject::connect(mode, &QComboBox::currentIndexChanged, box, [modes](int i) { settings().setValue("screensaver/mode", modes.value(i)); });
    const QList<int> minutes{1, 3, 5, 10, 20, 30};
    auto *wait = addCombo(addCard(box, "Schermbeveiliging starten na", "Komt alleen in beeld als het scherm dan nog aan is"),
                          {"1 minuut", "3 minuten", "5 minuten", "10 minuten", "20 minuten", "30 minuten"},
                          qMax(0, int(minutes.indexOf(settings().value("screensaver/minutes", 5).toInt()))), "Schermbeveiliging starten na");
    QObject::connect(wait, &QComboBox::currentIndexChanged, box, [minutes](int i) { settings().setValue("screensaver/minutes", minutes.value(i)); });
    return box;
}

static void addSwitch(QWidget *box, const QString &title, const QString &sub, const QString &key, bool fallback)
{
    auto *cb = addCombo(addCard(box, title, sub), {"Uit", "Aan"}, settings().value(key, fallback).toBool() ? 1 : 0, title);
    QObject::connect(cb, &QComboBox::currentIndexChanged, box, [key](int i) { settings().setValue(key, i == 1); });
}

QWidget *lockScreenCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    addSwitch(box, "Mediabediening op het vergrendelingsscherm", "Titel en knoppen van wat er speelt", "lockscreen/media", true);
    addSwitch(box, "Meldingen op het vergrendelingsscherm", "Alleen van welke app en hoeveel, nooit de tekst", "lockscreen/notifications", true);
    return box;
}

QWidget *startFolderCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    for (const FooterFolder &f : footerFolders()) {
        auto *cb = addCombo(addCard(box, f.name, ""), {"Uit", "Aan"}, settings().value("startmenu/footerFolders").toStringList().contains(f.id) ? 1 : 0, f.name);
        QObject::connect(cb, &QComboBox::currentIndexChanged, box, [id = f.id](int i) {
            QStringList on = settings().value("startmenu/footerFolders").toStringList();
            on.removeAll(id);
            if (i == 1)
                on << id;
            settings().setValue("startmenu/footerFolders", on);
        });
    }
    return box;
}

} // namespace ShellExtras

// ---------------------------------------------------------------------------
// ScreenSaverWindow
// ---------------------------------------------------------------------------
ScreenSaverWindow::ScreenSaverWindow(QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::X11BypassWindowManagerHint)
    , m_timer(new QTimer(this))
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setCursor(Qt::BlankCursor);
    connect(m_timer, &QTimer::timeout, this, &ScreenSaverWindow::step);
}

bool ScreenSaverWindow::isDue(qint64 idleMs, int minutes, bool inhibited, bool locked)
{
    return minutes > 0 && !inhibited && !locked && idleMs >= qint64(minutes) * 60000;
}

void ScreenSaverWindow::update(qint64 idleMs, bool inhibited, bool locked)
{
    const QSettings cfg("Arento", "ArentoOS");
    m_mode = cfg.value("screensaver/mode").toString();
    const bool due = !m_mode.isEmpty() && isDue(idleMs, cfg.value("screensaver/minutes", 5).toInt(), inhibited, locked);
    if (due == isVisible())
        return;
    if (!due) {
        m_timer->stop();
        hide();
        return;
    }
    if (const QScreen *s = QGuiApplication::primaryScreen())
        setGeometry(s->virtualGeometry());
    m_cursor = QCursor::pos();
    m_bubbles.clear();
    auto *random = QRandomGenerator::global();
    for (int i = 0; m_mode == QLatin1String("bubbles") && i < 14; ++i) {
        const double r = 40 + random->bounded(60);
        m_bubbles.append({QPointF(r + random->bounded(qMax(1.0, width() - 2 * r)), r + random->bounded(qMax(1.0, height() - 2 * r))),
                          QPointF(random->bounded(4.0) - 2, random->bounded(4.0) - 2), r, QColor::fromHsv(random->bounded(360), 150, 255, 120)});
    }
    show();
    raise();
    if (m_mode != QLatin1String("black"))
        m_timer->start(m_mode == QLatin1String("clock") ? 1000 : 33);
}

void ScreenSaverWindow::step()
{
    for (Bubble &b : m_bubbles) {
        b.pos += b.speed;
        if (b.pos.x() < b.radius || b.pos.x() > width() - b.radius)
            b.speed.setX(b.pos.x() < b.radius ? qAbs(b.speed.x()) : -qAbs(b.speed.x()));
        if (b.pos.y() < b.radius || b.pos.y() > height() - b.radius)
            b.speed.setY(b.pos.y() < b.radius ? qAbs(b.speed.y()) : -qAbs(b.speed.y()));
    }
    QWidget::update();
}

void ScreenSaverWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Qt::black);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_mode == QLatin1String("clock")) {
        const QDateTime now = QDateTime::currentDateTime();
        // Another place every minute, so nothing burns into the screen
        const int minute = now.time().minute();
        const QRect area(width() / 8 + (minute * 37) % qMax(1, width() / 4), height() / 5 + (minute * 53) % qMax(1, height() / 3), width() / 2, 200);
        QFont f = font();
        f.setPixelSize(120);
        f.setWeight(QFont::Light);
        p.setFont(f);
        p.setPen(QColor(220, 220, 220));
        p.drawText(area, Qt::AlignLeft | Qt::AlignTop, now.toString("HH:mm"));
        f.setPixelSize(26);
        p.setFont(f);
        p.drawText(area, Qt::AlignLeft | Qt::AlignBottom, QLocale().toString(now, "dddd d MMMM"));
    }
    for (const Bubble &b : std::as_const(m_bubbles)) {
        p.setBrush(b.color);
        p.setPen(QPen(b.color.lighter(), 2));
        p.drawEllipse(b.pos, b.radius, b.radius);
    }
}

bool ScreenSaverWindow::event(QEvent *e)
{
    // Showing the window sends a movement at the same place: that is not the user
    const bool moved = e->type() == QEvent::MouseMove && (static_cast<QMouseEvent *>(e)->globalPosition().toPoint() - m_cursor).manhattanLength() > 6;
    if (moved || e->type() == QEvent::MouseButtonPress || e->type() == QEvent::KeyPress || e->type() == QEvent::Wheel || e->type() == QEvent::TouchBegin) {
        m_timer->stop();
        hide();
        return true;
    }
    return QWidget::event(e);
}

// ---------------------------------------------------------------------------
// LockInfoPanel
// ---------------------------------------------------------------------------
LockInfoPanel::LockInfoPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(10);
    setStyleSheet("QLabel { color: white; font-size: 14px; background: transparent; }"
                  "QToolButton { background: transparent; border: none; border-radius: 4px; }"
                  "QToolButton:hover { background: rgba(255,255,255,40); }"
                  "QWidget#lockMedia { background: rgba(0,0,0,90); border-radius: 8px; }");
    m_media = new QWidget(this);
    m_media->setObjectName("lockMedia");
    m_media->setAttribute(Qt::WA_StyledBackground);
    auto *row = new QHBoxLayout(m_media);
    row->setContentsMargins(16, 8, 8, 8);
    m_track = new QLabel(m_media);
    m_track->setTextFormat(Qt::PlainText); // the player chose this text
    m_track->setMaximumWidth(360);
    row->addWidget(m_track, 1);
    const QList<QPair<QString, QString>> buttons{{"Previous", "\u23EE"}, {"PlayPause", "\u23EF"}, {"Next", "\u23ED"}};
    for (const auto &b : buttons) {
        auto *btn = new QToolButton(m_media);
        btn->setText(b.second);
        btn->setStyleSheet("color: white; font-size: 16px;");
        btn->setFixedSize(36, 36);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setAccessibleName(b.first == "Previous" ? "Vorige" : b.first == "Next" ? "Volgende" : "Afspelen of pauzeren");
        connect(btn, &QToolButton::clicked, this, [this, method = b.first] {
            if (m_service.isEmpty())
                return;
            QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(m_service, "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", method));
            QTimer::singleShot(400, this, &LockInfoPanel::refresh);
        });
        row->addWidget(btn);
    }
    m_media->hide();
    m_notifications = new QLabel(this);
    m_notifications->setTextFormat(Qt::PlainText);
    m_notifications->setAlignment(Qt::AlignCenter);
    m_notifications->hide();
    vl->addWidget(m_media, 0, Qt::AlignHCenter);
    vl->addWidget(m_notifications);
}

QString LockInfoPanel::notificationText(const QStringList &apps)
{
    QMap<QString, int> count;
    for (const QString &app : apps)
        ++count[app.isEmpty() ? QStringLiteral("Overige") : app];
    QStringList parts;
    for (auto it = count.cbegin(); it != count.cend(); ++it)
        parts << QStringLiteral("%1 (%2)").arg(it.key().left(40)).arg(it.value());
    const int more = int(parts.size()) - 4;
    return parts.mid(0, 4).join(QStringLiteral("   ")) + (more > 0 ? QStringLiteral("   en %1 meer").arg(more) : QString());
}

void LockInfoPanel::setNotifications(const QStringList &apps)
{
    const bool show = !apps.isEmpty() && QSettings("Arento", "ArentoOS").value("lockscreen/notifications", true).toBool();
    m_notifications->setText(show ? notificationText(apps) : QString());
    m_notifications->setVisible(show);
}

void LockInfoPanel::refresh()
{
    if (!QSettings("Arento", "ArentoOS").value("lockscreen/media", true).toBool()) {
        m_media->hide();
        return;
    }
    const QDBusMessage ask = QDBusMessage::createMethodCall("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "ListNames");
    auto *names = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(ask, 2000), this);
    connect(names, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QStringList> reply = *w;
        const QStringList players = reply.isError() ? QStringList() : reply.value().filter(QStringLiteral("org.mpris.MediaPlayer2."));
        if (!players.contains(m_service))
            m_service = players.value(0);
        if (m_service.isEmpty())
            m_media->hide();
        else
            showMedia(m_service);
    });
}

void LockInfoPanel::showMedia(const QString &service)
{
    QDBusMessage get = QDBusMessage::createMethodCall(service, "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "Get");
    get << "org.mpris.MediaPlayer2.Player" << "Metadata";
    auto *meta = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get, 2000), this);
    connect(meta, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *w;
        const QVariantMap map = reply.isError() ? QVariantMap() : qdbus_cast<QVariantMap>(reply.value().variant());
        const QString title = map.value("xesam:title").toString();
        const QString artist = map.value("xesam:artist").toStringList().join(", ");
        m_track->setText(m_track->fontMetrics().elidedText(artist.isEmpty() ? title : title + "\n" + artist, Qt::ElideRight, 700));
        m_media->setVisible(!title.isEmpty());
    });
}
