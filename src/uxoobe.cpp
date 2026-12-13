#include "uxoobe.h"
#include "accessibility.h"
#include "fluentfont.h"
#include "hardware.h"
#include "theme.h"
#include "useraccount.h"
#include "asyncproc.h"
#include <QAbstractItemModel>
#include <QEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <utility>

namespace UxOobe {

// ============================================================================
// Section 18: UX-Polish
// ============================================================================
QString generateOverlayScrollbarQss(bool dark)
{
    return ArentoTheme::scrollBarQss(dark); // one Windows 11 scroll bar style everywhere
}

QString generateFreedesktopIconThemeIndex()
{
    return "[Icon Theme]\n"
           "Name=Arento Fluent Icons\n"
           "Comment=Eigen open-source SVG-icoonthema (500+ iconen) voor Arento OS\n"
           "Inherits=Papirus,hicolor\n"
           "Directories=scalable/places,scalable/mimetypes,scalable/devices,scalable/actions\n\n"
           "[scalable/places]\nSize=48\nType=Scalable\nMinSize=16\nMaxSize=256\n";
}

QString generateFluentCursorThemeIndex(bool dark)
{
    return QString("[Icon Theme]\nName=Arento Fluent Cursor %1\nComment=HiDPI SVG/Xcursor met vloeiende laad-spinner\n")
        .arg(dark ? "Dark" : "Light");
}

QString formatShortcutTooltip(const QString &label, const QString &shortcut)
{
    return shortcut.isEmpty() ? label : QString("%1 (%2)").arg(label, shortcut);
}

QList<ThemePack> builtinThemePacks()
{
    return {
        {"arento_bloom",    "Arento Bloom (Standaard)", "#0067c0", false, "bloom_light.png",    "bloom_dark.png",    "fluent_soft", "Arento-Light"},
        {"arento_midnight", "Arento Midnight",          "#60cdff", true,  "midnight_light.png", "midnight_dark.png", "fluent_deep", "Arento-Dark"},
        {"arento_emerald",  "Noorderlicht Smaragd",     "#10b981", true,  "aurora_light.png",   "aurora_dark.png",   "fluent_soft", "Arento-Dark"},
        {"arento_sunset",   "Zonsondergang Koper",      "#ea580c", false, "sunset_light.png",   "sunset_dark.png",   "fluent_warm", "Arento-Light"}
    };
}

void applyThemePack(const ThemePack &pack)
{
    QSettings s("Arento", "ArentoOS");
    s.setValue("ui/themePack", pack.id);
    s.setValue("ui/accent", pack.accentHex);
    s.setValue("theme/accent", pack.accentHex);
    s.setValue("theme/dark", pack.darkMode);
    s.setValue("ui/darkMode", pack.darkMode);
    s.setValue("ui/soundSet", pack.soundSet);
    s.setValue("ui/cursorTheme", pack.cursorTheme);
}

QList<DynamicWallpaperItem> builtin4kWallpapers()
{
    return {
        {"wp01", "Arento Bloom 4K",       "bloom_light.png",    "bloom_dark.png"},
        {"wp02", "Noorderlicht 4K",       "aurora_light.png",   "aurora_dark.png"},
        {"wp03", "Alpen Bergtop 4K",      "alps_light.png",     "alps_dark.png"},
        {"wp04", "Noordzee Kust 4K",      "coast_light.png",    "coast_dark.png"},
        {"wp05", "Ardennen Bos 4K",       "forest_light.png",   "forest_dark.png"},
        {"wp06", "Minimal Glass 4K",      "glass_light.png",    "glass_dark.png"},
        {"wp07", "Duinen Goud 4K",        "dunes_light.png",    "dunes_dark.png"},
        {"wp08", "Sterrenhemel 4K",       "cosmos_light.png",   "cosmos_dark.png"},
        {"wp09", "Architectuur Licht 4K", "arch_light.png",     "arch_dark.png"},
        {"wp10", "Abstract Golven 4K",    "waves_light.png",    "waves_dark.png"}
    };
}

QString selectWallpaperForHour(const DynamicWallpaperItem &wp, int currentHour)
{
    const bool isDay = (currentHour >= 7 && currentHour < 20);
    return isDay ? wp.lightPath : wp.darkPath;
}

ShimmerSkeletonWidget::ShimmerSkeletonWidget(int rows, QWidget *parent)
    : QWidget(parent), m_rows(qBound(1, rows, 12))
{
    setMinimumHeight(m_rows * 26 + 12);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        m_phase = (m_phase + 14) % qMax(100, width() + 120);
        update();
    });
    m_timer.start(40);
}

void ShimmerSkeletonWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < m_rows; ++i) {
        const int y = 6 + i * 26;
        const int w = (i == m_rows - 1) ? (width() * 2 / 3) : (width() - 16);
        QLinearGradient grad(m_phase - 80, y, m_phase + 80, y);
        grad.setColorAt(0.0, QColor(148, 163, 184, 45));
        grad.setColorAt(0.5, QColor(226, 232, 240, 110));
        grad.setColorAt(1.0, QColor(148, 163, 184, 45));
        p.setBrush(grad);
        p.drawRoundedRect(8, y, qMax(40, w), 16, 6, 6);
    }
}

FriendlyEmptyStateWidget::FriendlyEmptyStateWidget(const QString &title, const QString &message,
                                                   const QString &recoveryButtonText,
                                                   std::function<void()> onRecover, QWidget *parent)
    : QWidget(parent)
{
    auto *vl = new QVBoxLayout(this);
    vl->setAlignment(Qt::AlignCenter);
    vl->setSpacing(8);
    auto *tLbl = new QLabel(QString("<b style='font-size:15px;'>%1</b>").arg(title.toHtmlEscaped()), this);
    tLbl->setAlignment(Qt::AlignCenter);
    auto *mLbl = new QLabel(message, this);
    mLbl->setWordWrap(true);
    mLbl->setAlignment(Qt::AlignCenter);
    mLbl->setStyleSheet("color: #71717a; font-size: 12px;");
    vl->addWidget(tLbl);
    vl->addWidget(mLbl);
    if (!recoveryButtonText.isEmpty()) {
        auto *btn = new QPushButton(recoveryButtonText, this);
        btn->setObjectName("actionBtn");
        connect(btn, &QPushButton::clicked, this, [fn = std::move(onRecover)] { if (fn) fn(); });
        vl->addWidget(btn, 0, Qt::AlignCenter);
    }
}

// ============================================================================
// Section 19: Installatie, Boot & OOBE
// ============================================================================
QString generateCalamaresBrandingDesc()
{
    return "componentName: arento-os\n"
           "welcomeStyleCalamares: false\n"
           "strings:\n"
           "  productName: Arento OS\n"
           "  shortProductName: Arento\n"
           "  version: 2026 (Debian 13 Trixie)\n"
           "images:\n"
           "  productLogo: arento-logo.svg\n"
           "  productIcon: arento-icon.svg\n"
           "slideshowAPI: 2\n"
           "qmlSearch: both\n";
}

QStringList windows11BitLockerDualBootChecklist()
{
    return {
        "1. Schakel BitLocker tijdelijk uit of noteer de 48-cijferige BitLocker-herstelsleutel in Windows 11.",
        "2. Schakel Snel opstarten (Fast Startup) uit in Windows Energiebeheer zodat NTFS schoon wordt afgesloten.",
        "3. Maak via Schijfbeheer vrije schijfruimte vrij en laat de gedeelde UEFI EFI-partitie (ESP) intact.",
        "4. Arento OS installeert GRUB op UEFI en detecteert Windows Boot Manager automatisch (os-prober)."
    };
}

QStringList oemOobeRequiredSteps()
{
    return {"Taal", "Toetsenbord", "Wi-Fi", "Gebruikersaccount", "PIN & Vingerafdruk",
            "Thema (Licht/Donker)", "Privacykeuzes", "LUKS2-herstelsleutel"};
}

QString generateFlickerFreeGrubPlymouthConfig()
{
    return "GRUB_TIMEOUT=0\n"
           "GRUB_TIMEOUT_STYLE=hidden\n"
           "GRUB_CMDLINE_LINUX_DEFAULT=\"quiet splash loglevel=3 rd.udev.log_level=3 vt.global_cursor_default=0\"\n"
           "GRUB_GFXPAYLOAD_LINUX=keep\n";
}

LiveIsoBuildProfile debian13LiveIsoProfile(const QString &arch)
{
    return {"trixie", (arch == "arm64" || arch == "aarch64") ? "arm64" : "amd64",
            "6.12+", "25", "1.4", "6.8+", "10"};
}

QStringList supportedArm64Targets()
{
    return {"Raspberry Pi 5 (aarch64)", "Apple Silicon (Asahi Linux ARM64)", "Qualcomm Snapdragon X Laptops (ARM64)"};
}

// ============================================================================
// Windows 11-style setup wizard (OOBE)
// ============================================================================
namespace {

constexpr int kTitleRole = Qt::DisplayRole;
constexpr int kDetailRole = Qt::UserRole + 1; // optional second line
constexpr int kValueRole = Qt::UserRole + 2;  // payload (language, xkb code, ssid...)

QColor withAlpha(QColor c, int a)
{
    c.setAlpha(a);
    return c;
}

} // namespace

// Rounded Fluent list row: hover/selected fill, accent selection pill, or a
// Fluent checkbox for checkable rows; optional secondary line.
class OobeRowDelegate : public QStyledItemDelegate
{
public:
    explicit OobeRowDelegate(const SetupWizard *owner, QObject *parent)
        : QStyledItemDelegate(parent), m_owner(owner) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const bool twoLines = !index.data(kDetailRole).toString().isEmpty();
        return QSize(option.rect.width(), twoLines ? 58 : 42);
    }

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const bool dark = m_owner->isDarkTheme();
        const QColor accent = m_owner->accentColor();
        const QColor ink = dark ? QColor("#ffffff") : QColor("#1a1a1a");
        const QColor sub = dark ? QColor("#c5c5c5") : QColor("#5f5f68");
        const Qt::ItemFlags flags = index.flags();
        const bool enabled = flags.testFlag(Qt::ItemIsEnabled);
        const bool checkable = flags.testFlag(Qt::ItemIsUserCheckable);
        const bool selected = option.state.testFlag(QStyle::State_Selected) && !checkable;
        const bool hover = option.state.testFlag(QStyle::State_MouseOver) && enabled;

        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        if (!enabled)
            p->setOpacity(0.55);
        const QRectF r = QRectF(option.rect).adjusted(2, 2, -2, -2);

        QColor fill = Qt::transparent;
        if (selected)
            fill = dark ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 15);
        else if (hover)
            fill = dark ? QColor(255, 255, 255, 14) : QColor(0, 0, 0, 9);
        else if (checkable)
            fill = dark ? QColor(255, 255, 255, 9) : QColor(255, 255, 255, 200);
        if (checkable)
            p->setPen(QPen(dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 16), 1));
        else
            p->setPen(Qt::NoPen);
        p->setBrush(fill);
        p->drawRoundedRect(r, 5, 5);

        qreal textLeft = r.left() + 16;
        if (selected) {
            p->setPen(Qt::NoPen);
            p->setBrush(accent);
            p->drawRoundedRect(QRectF(r.left() + 1, r.center().y() - 8, 3, 16), 1.5, 1.5);
        }
        if (checkable) {
            const bool on = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
            const QRectF box(r.left() + 14, r.center().y() - 10, 20, 20);
            if (on) {
                p->setPen(Qt::NoPen);
                p->setBrush(accent);
                p->drawRoundedRect(box, 4, 4);
                QPen tick(accent.lightnessF() > 0.55 ? QColor("#000000") : QColor("#ffffff"), 1.8);
                tick.setCapStyle(Qt::RoundCap);
                tick.setJoinStyle(Qt::RoundJoin);
                p->setPen(tick);
                p->setBrush(Qt::NoBrush);
                QPainterPath check;
                check.moveTo(box.left() + 5, box.center().y() + 0.5);
                check.lineTo(box.left() + 8.5, box.center().y() + 4);
                check.lineTo(box.right() - 5, box.top() + 6);
                p->drawPath(check);
            } else {
                p->setPen(QPen(dark ? QColor("#9a9a9a") : QColor("#8a8a8a"), 1));
                p->setBrush(dark ? QColor(0, 0, 0, 40) : QColor(0, 0, 0, 6));
                p->drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
            }
            textLeft = box.right() + 12;
        }

        const QString title = index.data(kTitleRole).toString();
        const QString detail = index.data(kDetailRole).toString();
        QFont f = option.font;
        f.setPixelSize(14);
        p->setFont(f);
        p->setPen(ink);
        const QRectF textRect(textLeft, r.top(), r.right() - textLeft - 10, r.height());
        if (detail.isEmpty()) {
            p->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                        QFontMetrics(f).elidedText(title, Qt::ElideRight, int(textRect.width())));
        } else {
            const QRectF top(textRect.left(), r.top() + 9, textRect.width(), 20);
            p->drawText(top, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                        QFontMetrics(f).elidedText(title, Qt::ElideRight, int(top.width())));
            QFont sf = option.font;
            sf.setPixelSize(12);
            p->setFont(sf);
            p->setPen(sub);
            const QRectF bottom(textRect.left(), r.top() + 29, textRect.width(), 18);
            p->drawText(bottom, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                        QFontMetrics(sf).elidedText(detail, Qt::ElideRight, int(bottom.width())));
        }
        p->restore();
    }

    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                     const QModelIndex &index) override
    {
        const Qt::ItemFlags flags = index.flags();
        if (!flags.testFlag(Qt::ItemIsUserCheckable) || !flags.testFlag(Qt::ItemIsEnabled))
            return false;
        if (event->type() == QEvent::MouseButtonRelease) {
            const bool on = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
            return model->setData(index, QVariant(static_cast<int>(on ? Qt::Unchecked : Qt::Checked)),
                                  Qt::CheckStateRole);
        }
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick)
            return true;
        return QStyledItemDelegate::editorEvent(event, model, option, index);
    }

private:
    const SetupWizard *m_owner;
};

// Left-hand illustration: simple Fluent-style artwork drawn with QPainter
// (own drawings, one per step), tinted with the accent colour.
class OobeIllustration : public QWidget
{
public:
    explicit OobeIllustration(QWidget *parent) : QWidget(parent)
    {
        setMinimumWidth(220);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

    void setPage(int page) { m_page = page; update(); }
    void setColors(bool dark, const QColor &accent) { m_dark = dark; m_accent = accent; update(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const qreal s = qMin(width(), height()) * 0.62 / 200.0;
        p.translate(width() / 2.0, height() / 2.0);
        p.scale(s, s);

        const QColor accent = m_accent.isValid() ? m_accent : QColor("#0067c0");
        const QColor surface = m_dark ? QColor("#3a3a3a") : QColor("#ffffff");
        const QPen edge(m_dark ? QColor(255, 255, 255, 34) : QColor(0, 0, 0, 26), 1.5);
        QLinearGradient grad(-70, -70, 70, 70);
        grad.setColorAt(0.0, accent.lighter(145));
        grad.setColorAt(1.0, accent.darker(120));
        QPen white(QColor(255, 255, 255, 235), 6);
        white.setCapStyle(Qt::RoundCap);
        white.setJoinStyle(Qt::RoundJoin);

        // Soft halo behind every drawing
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(accent, m_dark ? 40 : 26));
        p.drawEllipse(QPointF(0, 0), 100, 100);

        switch (m_page) {
        case SetupWizard::RegionPage: { // globe
            p.setBrush(grad);
            p.drawEllipse(QPointF(0, 0), 62, 62);
            p.setBrush(Qt::NoBrush);
            QPen line = white;
            line.setWidthF(4);
            p.setPen(line);
            p.drawEllipse(QPointF(0, 0), 26, 62);
            p.drawLine(QPointF(-62, 0), QPointF(62, 0));
            p.drawLine(QPointF(-53, -32), QPointF(53, -32));
            p.drawLine(QPointF(-53, 32), QPointF(53, 32));
            p.drawLine(QPointF(0, -62), QPointF(0, 62));
            break;
        }
        case SetupWizard::KeyboardPage: { // keyboard
            p.setPen(edge);
            p.setBrush(surface);
            p.drawRoundedRect(QRectF(-80, -46, 160, 92), 12, 12);
            p.setPen(Qt::NoPen);
            p.setBrush(grad);
            for (int row = 0; row < 3; ++row) {
                for (int col = 0; col < 7; ++col)
                    p.drawRoundedRect(QRectF(-68 + col * 20, -34 + row * 20, 16, 16), 3, 3);
            }
            p.drawRoundedRect(QRectF(-40, 26, 80, 12), 3, 3);
            break;
        }
        case SetupWizard::NetworkPage: { // wifi
            QPen arc(QBrush(grad), 13);
            arc.setCapStyle(Qt::RoundCap);
            p.setPen(arc);
            p.setBrush(Qt::NoBrush);
            for (int i = 1; i <= 3; ++i) {
                const qreal rr = 30.0 * i;
                p.drawArc(QRectF(-rr, 40 - rr, 2 * rr, 2 * rr), 45 * 16, 90 * 16);
            }
            p.setPen(Qt::NoPen);
            p.setBrush(grad);
            p.drawEllipse(QPointF(0, 40), 10, 10);
            break;
        }
        case SetupWizard::SetupTypePage: { // laptop
            p.setPen(Qt::NoPen);
            p.setBrush(grad);
            p.drawRoundedRect(QRectF(-72, -56, 144, 96), 9, 9);
            p.setBrush(withAlpha(QColor("#ffffff"), 60));
            p.drawRoundedRect(QRectF(-64, -48, 128, 80), 5, 5);
            p.setPen(edge);
            p.setBrush(surface);
            p.drawRoundedRect(QRectF(-38, -30, 76, 46), 5, 5);
            QPainterPath base;
            base.moveTo(-90, 44);
            base.lineTo(90, 44);
            base.lineTo(80, 58);
            base.lineTo(-80, 58);
            base.closeSubpath();
            p.drawPath(base);
            break;
        }
        case SetupWizard::UserPage: { // person
            p.setPen(Qt::NoPen);
            p.setBrush(grad);
            p.drawEllipse(QPointF(0, -30), 32, 32);
            p.drawRoundedRect(QRectF(-60, 12, 120, 62), 30, 30);
            break;
        }
        case SetupWizard::PersonalizePage: { // light + dark window
            p.setPen(edge);
            p.setBrush(QColor("#fafafa"));
            p.drawRoundedRect(QRectF(-84, -54, 112, 82), 8, 8);
            p.setBrush(QColor("#202020"));
            p.drawRoundedRect(QRectF(-28, -22, 112, 82), 8, 8);
            p.setPen(Qt::NoPen);
            p.setBrush(grad);
            p.drawRoundedRect(QRectF(-74, -42, 40, 8), 4, 4);
            p.drawRoundedRect(QRectF(-18, -10, 40, 8), 4, 4);
            p.drawEllipse(QPointF(56, 36), 12, 12);
            break;
        }
        case SetupWizard::ExperiencePage: { // app tiles
            const QList<QPointF> tiles = {QPointF(-62, -62), QPointF(6, -62), QPointF(-62, 6), QPointF(6, 6)};
            for (int i = 0; i < tiles.size(); ++i) {
                const QRectF tile(tiles[i], QSizeF(56, 56));
                if (i == 1 || i == 2) {
                    p.setPen(edge);
                    p.setBrush(surface);
                    p.drawRoundedRect(tile, 12, 12);
                    p.setPen(Qt::NoPen);
                    p.setBrush(grad);
                    p.drawEllipse(tile.center(), 13, 13);
                } else {
                    p.setPen(Qt::NoPen);
                    p.setBrush(grad);
                    p.drawRoundedRect(tile, 12, 12);
                }
            }
            break;
        }
        case SetupWizard::PrivacyPage: { // shield with check
            QPainterPath shield;
            shield.moveTo(0, -72);
            shield.cubicTo(24, -56, 46, -52, 62, -52);
            shield.lineTo(62, 0);
            shield.cubicTo(62, 40, 32, 62, 0, 74);
            shield.cubicTo(-32, 62, -62, 40, -62, 0);
            shield.lineTo(-62, -52);
            shield.cubicTo(-46, -52, -24, -56, 0, -72);
            p.setPen(Qt::NoPen);
            p.setBrush(grad);
            p.drawPath(shield);
            QPen tick = white;
            tick.setWidthF(10);
            p.setPen(tick);
            p.setBrush(Qt::NoBrush);
            p.drawPolyline(QPolygonF(QList<QPointF>{QPointF(-24, 2), QPointF(-6, 20), QPointF(28, -16)}));
            break;
        }
        default: { // done: check in a circle
            p.setPen(Qt::NoPen);
            p.setBrush(grad);
            p.drawEllipse(QPointF(0, 0), 64, 64);
            QPen tick = white;
            tick.setWidthF(10);
            p.setPen(tick);
            p.setBrush(Qt::NoBrush);
            p.drawPolyline(QPolygonF(QList<QPointF>{QPointF(-28, 2), QPointF(-8, 22), QPointF(30, -18)}));
            break;
        }
        }
    }

private:
    int m_page = 0;
    bool m_dark = false;
    QColor m_accent;
};

namespace {

struct PageText {
    QString title;
    QString subtitle;
    QString primary;
    QString skip;
};

QList<PageText> pageTexts()
{
    return {
        {"Is dit het juiste land of de juiste regio?", QString(), "Ja", QString()},
        {"Is dit de juiste toetsenbordindeling?",
         "U kunt de indeling hieronder uitproberen.", "Ja", QString()},
        {"Laten we verbinding maken met een netwerk",
         "Met een internetverbinding krijgt u apps en de nieuwste updates.", "Volgende", "Ik heb geen internet"},
        {"Hoe wilt u dit apparaat instellen?", QString(), "Volgende", QString()},
        {"Wie gaat dit apparaat gebruiken?", "Welke naam wilt u gebruiken?", "Volgende", QString()},
        {"Kies uw modus",
         "Kies de kleuren en de taakbalkindeling van Arento OS. U kunt dit later wijzigen in Instellingen.",
         "Volgende", QString()},
        {"Laten we uw ervaring aanpassen",
         "Selecteer hoe u dit apparaat wilt gebruiken. Arento OS installeert daarvoor de juiste apps.",
         "Accepteren", "Overslaan"},
        {"Kies privacyinstellingen voor uw apparaat",
         "Arento OS verzamelt geen diagnostische gegevens en toont geen advertenties. "
         "Kies welke beveiligingsfuncties u wilt gebruiken.", "Accepteren", QString()},
        {"Alles staat klaar", "Uw apparaat is ingesteld met deze keuzes.", "Aan de slag", QString()}
    };
}

QListWidgetItem *addRow(QListWidget *list, const QString &title, const QString &detail = QString(),
                        const QVariant &value = QVariant())
{
    auto *it = new QListWidgetItem(title, list);
    if (!detail.isEmpty())
        it->setData(kDetailRole, detail);
    if (value.isValid())
        it->setData(kValueRole, value);
    return it;
}

QListWidgetItem *addCheckRow(QListWidget *list, const QString &title, const QString &detail, bool on)
{
    auto *it = addRow(list, title, detail);
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
    it->setCheckState(on ? Qt::Checked : Qt::Unchecked);
    return it;
}

// Fixed height so short lists don't scroll and long ones scroll inside the panel.
void fitList(QListWidget *list, int maxRows = 6)
{
    int h = 4;
    for (int i = 0; i < list->count() && i < maxRows; ++i)
        h += list->sizeHintForRow(i) + 2 * list->spacing();
    list->setFixedHeight(h);
}

} // namespace

QStringList SetupWizard::pageTitles()
{
    QStringList titles;
    for (const PageText &t : pageTexts())
        titles << t.title;
    return titles;
}

SetupWizard::SetupWizard(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Welkom bij Arento OS");
    setObjectName("oobeSetupWizard");
    resize(780, 560);
    const QSettings cfg("Arento", "ArentoOS");
    m_dark = cfg.value("theme/dark", false).toBool();
    m_centered = cfg.value("taskbar/centered", true).toBool();
    m_accent = ArentoTheme::tokens(m_dark).accent;

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(28, 24, 28, 24);

    auto *card = new QFrame(this);
    card->setObjectName("oobeCard");
    auto *cardLayout = new QHBoxLayout(card);
    cardLayout->setContentsMargins(8, 8, 32, 24);
    cardLayout->setSpacing(16);
    outer->addWidget(card, 1);

    m_art = new OobeIllustration(card);
    cardLayout->addWidget(m_art, 5);

    auto *right = new QWidget(card);
    auto *rl = new QVBoxLayout(right);
    rl->setContentsMargins(0, 8, 0, 0);
    rl->setSpacing(10);
    cardLayout->addWidget(right, 6);

    m_back = new QPushButton(right);
    m_back->setObjectName("oobeBackButton");
    m_back->setFixedSize(32, 32);
    m_back->setToolTip("Vorige");
    m_back->setAccessibleName("Vorige");
    m_back->setCursor(Qt::PointingHandCursor);
    connect(m_back, &QPushButton::clicked, this, &SetupWizard::goBack);
    rl->addWidget(m_back, 0, Qt::AlignLeft);
    rl->addSpacing(14);

    m_title = new QLabel(right);
    m_title->setObjectName("oobeTitle");
    m_title->setWordWrap(true);
    rl->addWidget(m_title);

    m_subtitle = new QLabel(right);
    m_subtitle->setObjectName("oobeSubtitle");
    m_subtitle->setWordWrap(true);
    rl->addWidget(m_subtitle);
    rl->addSpacing(6);

    m_stack = new QStackedWidget(right);
    m_stack->addWidget(buildRegionPage());
    m_stack->addWidget(buildKeyboardPage());
    m_stack->addWidget(buildNetworkPage());
    m_stack->addWidget(buildSetupTypePage());
    m_stack->addWidget(buildUserPage());
    m_stack->addWidget(buildPersonalizePage());
    m_stack->addWidget(buildExperiencePage());
    m_stack->addWidget(buildPrivacyPage());
    m_stack->addWidget(buildDonePage());
    rl->addWidget(m_stack, 1);

    auto *buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    buttons->addStretch();
    m_skip = new QPushButton(right);
    m_skip->setObjectName("oobeSecondaryButton");
    m_skip->setCursor(Qt::PointingHandCursor);
    m_primary = new QPushButton(right);
    m_primary->setObjectName("oobePrimaryButton");
    m_primary->setDefault(true);
    m_primary->setCursor(Qt::PointingHandCursor);
    buttons->addWidget(m_skip);
    buttons->addWidget(m_primary);
    rl->addLayout(buttons);

    connect(m_primary, &QPushButton::clicked, this, &SetupWizard::goNext);
    connect(m_skip, &QPushButton::clicked, this, [this] {
        if (m_page == ExperiencePage) {
            for (int i = 0; i < m_appList->count(); ++i)
                m_appList->item(i)->setCheckState(Qt::Unchecked);
        }
        goNext();
    });

    applyStyle();
    setCurrentPage(RegionPage);
}

QListWidget *SetupWizard::makeList(QWidget *parent)
{
    auto *list = new QListWidget(parent);
    list->setFrameShape(QFrame::NoFrame);
    list->setItemDelegate(new OobeRowDelegate(this, list));
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setMouseTracking(true);
    list->setSpacing(1);
    return list;
}

QWidget *SetupWizard::buildRegionPage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    auto *list = makeList(page);
    addRow(list, "België", QString(), QString("Nederlands (België)"));
    addRow(list, "Nederland", QString(), QString("Nederlands (Nederland)"));
    addRow(list, "Verenigde Staten", QString(), QString("English (United States)"));
    addRow(list, "België (Franstalig)", QString(), QString("Français (Belgique)"));
    const QString current = Accessibility::currentSystemLanguage();
    int row = 0;
    for (int i = 0; i < list->count(); ++i) {
        if (list->item(i)->data(kValueRole).toString() == current)
            row = i;
    }
    list->setCurrentRow(row);
    m_language = list->item(row)->data(kValueRole).toString();
    connect(list, &QListWidget::currentRowChanged, this, [this, list](int r) {
        if (r < 0) return;
        m_language = list->item(r)->data(kValueRole).toString();
        Accessibility::setSystemLanguage(m_language);
    });
    fitList(list);
    l->addWidget(list);
    l->addStretch();
    return page;
}

QWidget *SetupWizard::buildKeyboardPage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(12);
    auto *list = makeList(page);
    addRow(list, "Belgisch (punt)", QString(), QString("be"));
    addRow(list, "Nederlands", QString(), QString("nl"));
    addRow(list, "Verenigde Staten (internationaal)", QString(), QString("us"));
    const QString saved = QSettings("Arento", "ArentoOS").value("input/keyboard", "be").toString();
    int row = 0;
    for (int i = 0; i < list->count(); ++i) {
        if (list->item(i)->data(kValueRole).toString() == saved)
            row = i;
    }
    list->setCurrentRow(row);
    m_keyboard = list->item(row)->text();
    m_keyboardCode = list->item(row)->data(kValueRole).toString();
    connect(list, &QListWidget::currentRowChanged, this, [this, list](int r) {
        if (r < 0) return;
        m_keyboard = list->item(r)->text();
        applyKeyboardLayout(list->item(r)->data(kValueRole).toString());
    });
    fitList(list);
    l->addWidget(list);
    auto *test = new QLineEdit(page);
    test->setPlaceholderText("Typ hier om de indeling te testen");
    l->addWidget(test);
    l->addStretch();
    return page;
}

void SetupWizard::applyKeyboardLayout(const QString &code)
{
    if (code.isEmpty())
        return;
    m_keyboardCode = code;
    QSettings("Arento", "ArentoOS").setValue("input/keyboard", code);
    // No display server to apply it to on the offscreen platform (tests)
    if (QGuiApplication::platformName() != QLatin1String("offscreen"))
        QProcess::startDetached("setxkbmap", {code});
}

QWidget *SetupWizard::buildNetworkPage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(10);
    m_netStatus = new QLabel("Netwerken zoeken...", page);
    m_netStatus->setObjectName("oobeHint");
    m_netStatus->setWordWrap(true);
    l->addWidget(m_netStatus);
    m_wifiList = makeList(page);
    m_wifiList->setMinimumHeight(120);
    l->addWidget(m_wifiList, 1);

    auto *row = new QHBoxLayout();
    row->setSpacing(8);
    m_wifiPass = new QLineEdit(page);
    m_wifiPass->setEchoMode(QLineEdit::Password);
    m_wifiPass->setPlaceholderText("Netwerkbeveiligingssleutel");
    auto *connectBtn = new QPushButton("Verbinding maken", page);
    connectBtn->setObjectName("oobeSecondaryButton");
    auto *refreshBtn = new QPushButton(page);
    refreshBtn->setObjectName("oobeIconButton");
    refreshBtn->setFixedSize(32, 32);
    refreshBtn->setToolTip("Vernieuwen");
    refreshBtn->setAccessibleName("Vernieuwen");
    row->addWidget(m_wifiPass, 1);
    row->addWidget(connectBtn);
    row->addWidget(refreshBtn);
    l->addLayout(row);

    connect(refreshBtn, &QPushButton::clicked, this, &SetupWizard::scanNetworks);
    connect(connectBtn, &QPushButton::clicked, this, [this] {
        auto *cur = m_wifiList->currentItem();
        if (!cur) return;
        const QString ssid = cur->data(kValueRole).toString();
        if (ssid.isEmpty()) return;
        m_netStatus->setText(QString("Verbinding maken met %1...").arg(ssid));
        QStringList args = {"dev", "wifi", "connect", ssid};
        if (!m_wifiPass->text().isEmpty())
            args << "password" << m_wifiPass->text();
        QProcess::startDetached("nmcli", args);
    });
    return page;
}

void SetupWizard::scanNetworks()
{
    // Both nmcli calls run asynchronously: the wizard keeps responding while they run
    m_networkScanned = true;
    const int scan = ++m_scanGeneration;
    m_wifiList->clear();
    m_netStatus->setText("Netwerken zoeken...");
    AsyncProc::run("nmcli", {"-t", "-f", "TYPE,STATE,CONNECTION", "dev"}, this,
                   [this, scan](int code, const QString &out, const QString &) {
        if (scan != m_scanGeneration)
            return; // "Vernieuwen" started a newer scan
        bool connected = false;
        QString activeName;
        if (code == 0) {
            const QStringList lines = out.split('\n', Qt::SkipEmptyParts);
            for (const QString &ln : lines) {
                const QStringList parts = ln.split(':');
                if (parts.size() >= 3 && parts[1] == "connected") {
                    connected = true;
                    activeName = parts[2];
                }
            }
        }
        m_netStatus->setText(connected
            ? QString("Verbonden met %1").arg(activeName)
            : QString("Kies een netwerk om verbinding te maken."));

        AsyncProc::run("nmcli", {"-t", "-f", "SSID,SIGNAL,SECURITY", "dev", "wifi", "list"}, this,
                       [this, scan, connected](int wifiCode, const QString &wifiOut, const QString &) {
            if (scan != m_scanGeneration)
                return;
            m_wifiList->clear();
            if (wifiCode == 0) {
                const QStringList lines = wifiOut.split('\n', Qt::SkipEmptyParts);
                for (const QString &ln : lines) {
                    const QStringList parts = ln.split(':');
                    if (parts.size() >= 2 && !parts[0].trimmed().isEmpty()) {
                        const bool secured = parts.size() >= 3 && !parts[2].isEmpty() && parts[2] != "--";
                        addRow(m_wifiList, parts[0],
                               QString("%1  •  %2%").arg(secured ? QString("Beveiligd") : QString("Open"), parts[1]),
                               parts[0]);
                    }
                }
            }
            if (m_wifiList->count() == 0) {
                auto *it = addRow(m_wifiList,
                                  connected ? QString("Bekabelde verbinding actief") : QString("Geen netwerken gevonden"),
                                  connected ? QString("U hebt geen Wi-Fi nodig om verder te gaan.")
                                            : QString("U kunt deze stap overslaan en later verbinding maken."));
                it->setFlags(Qt::ItemIsEnabled);
            }
        });
    });
}

QWidget *SetupWizard::buildSetupTypePage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    auto *list = makeList(page);
    addRow(list, "Instellen voor persoonlijk gebruik",
           "Voor thuis: u beheert het apparaat zelf.", QString("personal"));
    addRow(list, "Instellen voor werk of school",
           "Voor apparaten die door een organisatie worden beheerd.", QString("work"));
    list->setCurrentRow(0);
    connect(list, &QListWidget::currentRowChanged, this, [this, list](int r) {
        if (r >= 0) m_usage = list->item(r)->data(kValueRole).toString();
    });
    fitList(list);
    l->addWidget(list);
    l->addStretch();
    return page;
}

QWidget *SetupWizard::buildUserPage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    m_nameEdit = new QLineEdit(page);
    m_nameEdit->setObjectName("oobeNameEdit");
    m_nameEdit->setPlaceholderText("Naam");
    m_nameEdit->setMaxLength(64);
    m_nameEdit->setText(UserAccount::displayName());
    // Why the chosen name could not be saved for the account (see finish())
    m_nameError = new QLabel(page);
    m_nameError->setObjectName("oobeHint");
    m_nameError->setWordWrap(true);
    m_nameError->hide();
    connect(m_nameEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
        if (m_page == UserPage) m_primary->setEnabled(!t.trimmed().isEmpty());
        m_nameError->hide();
    });
    l->addWidget(m_nameEdit);
    l->addWidget(m_nameError);
    l->addStretch();
    return page;
}

QWidget *SetupWizard::buildPersonalizePage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);

    auto *mode = makeList(page);
    addRow(mode, "Licht");
    addRow(mode, "Donker");
    mode->setCurrentRow(m_dark ? 1 : 0);
    connect(mode, &QListWidget::currentRowChanged, this, [this](int r) {
        if (r < 0) return;
        const bool dark = r == 1;
        QSettings("Arento", "ArentoOS").setValue("theme/dark", dark);
        setDarkTheme(dark);
        emit themeSelected(dark);
    });
    fitList(mode);
    l->addWidget(mode);

    auto *alignLbl = new QLabel("Taakbalkuitlijning", page);
    alignLbl->setObjectName("oobeSection");
    l->addWidget(alignLbl);
    auto *align = makeList(page);
    addRow(align, "Gecentreerd");
    addRow(align, "Links");
    align->setCurrentRow(m_centered ? 0 : 1);
    connect(align, &QListWidget::currentRowChanged, this, [this](int r) {
        if (r < 0) return;
        m_centered = r == 0;
        QSettings("Arento", "ArentoOS").setValue("taskbar/centered", m_centered);
        emit alignmentSelected(m_centered);
    });
    fitList(align);
    l->addWidget(align);

    auto *accLbl = new QLabel("Accentkleur", page);
    accLbl->setObjectName("oobeSection");
    l->addWidget(accLbl);
    auto *swRow = new QHBoxLayout();
    swRow->setSpacing(10);
    const QList<QPair<QString, QString>> accents = {
        {"Blauw", "#0067c0"}, {"Smaragd", "#059669"}, {"Paars", "#7c3aed"}, {"Koraal", "#e11d48"}
    };
    for (const auto &ac : accents) {
        auto *sw = new QPushButton(page);
        sw->setObjectName("oobeSwatch");
        sw->setCheckable(true);
        sw->setFixedSize(32, 32);
        sw->setToolTip(ac.first);
        sw->setAccessibleName(ac.first);
        sw->setProperty("swatchColor", ac.second);
        sw->setCursor(Qt::PointingHandCursor);
        const QString hex = ac.second;
        connect(sw, &QPushButton::clicked, this, [this, hex] {
            QSettings st("Arento", "ArentoOS");
            st.setValue("theme/accent", hex);
            st.setValue("ui/accent", hex);
            applyStyle();
        });
        m_swatches << sw;
        swRow->addWidget(sw);
    }
    swRow->addStretch();
    l->addLayout(swRow);
    l->addStretch();
    return page;
}

QWidget *SetupWizard::buildExperiencePage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    m_appList = makeList(page);
    m_appList->setSelectionMode(QAbstractItemView::NoSelection);
    addCheckRow(m_appList, "Internet en communicatie", "Firefox, Discord en Thunderbird", true);
    addCheckRow(m_appList, "Kantoor en documenten", "LibreOffice (Writer, Calc en Impress)", true);
    addCheckRow(m_appList, "Gaming", "Steam, Bottles en Wine voor Windows-apps", false);
    addCheckRow(m_appList, "Creativiteit en media", "VLC, GIMP en OBS Studio", false);
    fitList(m_appList);
    l->addWidget(m_appList);
    l->addStretch();
    return page;
}

QWidget *SetupWizard::buildPrivacyPage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    m_privacyList = makeList(page);
    m_privacyList->setSelectionMode(QAbstractItemView::NoSelection);
    addCheckRow(m_privacyList, "Herstelpunten",
                "Automatisch een Timeshift-herstelpunt maken vóór grote updates", true);
    addCheckRow(m_privacyList, "Accubescherming", "Laadlimiet van 80% voor laptops", false);
    auto *hotkeys = addCheckRow(m_privacyList, "Windows-sneltoetsen",
                                "Win+E, Win+I, Win+L, Win+G en Win+Shift+S zijn altijd actief", true);
    hotkeys->setFlags(Qt::ItemIsUserCheckable); // shown, but not changeable
    fitList(m_privacyList);
    l->addWidget(m_privacyList);
    l->addStretch();
    return page;
}

QWidget *SetupWizard::buildDonePage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    m_summary = new QLabel(page);
    m_summary->setObjectName("oobeSummary");
    m_summary->setWordWrap(true);
    m_summary->setTextFormat(Qt::RichText);
    l->addWidget(m_summary);
    l->addStretch();
    return page;
}

void SetupWizard::updateSummary()
{
    QStringList packs;
    for (int i = 0; i < m_appList->count(); ++i) {
        if (m_appList->item(i)->checkState() == Qt::Checked)
            packs << m_appList->item(i)->text();
    }
    const bool snapshots = m_privacyList->item(0)->checkState() == Qt::Checked;
    const QString line("<p style='margin:0 0 8px 0;'><b>%1</b><br>%2</p>");
    const QString look = QString("%1 modus, taakbalk %2")
                             .arg(m_dark ? QString("Donkere") : QString("Lichte"),
                                  m_centered ? QString("gecentreerd") : QString("links"));
    const QString apps = packs.isEmpty() ? QString("Geen extra apps") : packs.join(", ").toHtmlEscaped();
    m_summary->setText(
        line.arg(QString("Land of regio en taal"), m_language.toHtmlEscaped()) +
        line.arg(QString("Toetsenbordindeling"), m_keyboard.toHtmlEscaped()) +
        line.arg(QString("Naam"), m_nameEdit->text().trimmed().toHtmlEscaped()) +
        line.arg(QString("Weergave"), look) +
        line.arg(QString("Apps"), apps) +
        line.arg(QString("Herstelpunt vóór updates"), snapshots ? QString("Aan") : QString("Uit")));
}

QString SetupWizard::currentTitle() const
{
    return m_title->text();
}

void SetupWizard::setCurrentPage(int page)
{
    m_page = qBound(0, page, PageCount - 1);
    const PageText t = pageTexts().value(m_page);
    m_stack->setCurrentIndex(m_page);
    m_title->setText(t.title);
    m_subtitle->setText(t.subtitle);
    m_subtitle->setVisible(!t.subtitle.isEmpty());
    m_primary->setText(t.primary);
    m_skip->setText(t.skip);
    m_skip->setVisible(!t.skip.isEmpty());
    m_back->setVisible(m_page > 0);
    m_primary->setEnabled(m_page != UserPage || !m_nameEdit->text().trimmed().isEmpty());
    m_art->setPage(m_page);
    if (m_page == NetworkPage && !m_networkScanned)
        scanNetworks();
    if (m_page == DonePage)
        updateSummary();
}

void SetupWizard::goNext()
{
    if (m_page >= DonePage) {
        finish();
        return;
    }
    // "Ja" confirms the selected layout, also when the user never changed the row
    if (m_page == KeyboardPage)
        applyKeyboardLayout(m_keyboardCode);
    setCurrentPage(m_page + 1);
}

void SetupWizard::goBack()
{
    if (m_page > 0)
        setCurrentPage(m_page - 1);
}

void SetupWizard::setDarkTheme(bool dark)
{
    if (m_dark == dark) return;
    m_dark = dark;
    applyStyle();
}

void SetupWizard::applyStyle()
{
    const ArentoTheme::Tokens t = ArentoTheme::tokens(m_dark);
    m_accent = t.accent;
    const QString onAccent = m_accent.lightnessF() > 0.55 ? QString("#000000") : QString("#ffffff");
    const QString text = m_dark ? QString("#ffffff") : QString("#1a1a1a");
    const QString sub = m_dark ? QString("#c5c5c5") : QString("#5f5f68");

    QString qss = QString(
        "QFrame#oobeCard { background:%1; border:1px solid %2; border-radius:8px; }"
        "QLabel { color:%3; background:transparent; }"
        "QLabel#oobeTitle { font-size:28px; font-weight:600; }"
        "QLabel#oobeSubtitle, QLabel#oobeHint, QLabel#oobeSummary { color:%4; font-size:14px; }"
        "QLabel#oobeSection { font-size:14px; font-weight:600; padding-top:6px; }")
        .arg(m_dark ? QString("#2b2b2b") : QString("#fbfbfb"),
             m_dark ? QString("rgba(255,255,255,0.08)") : QString("rgba(0,0,0,0.07)"), text, sub);
    qss += QString(
        "QListWidget { background:transparent; border:none; outline:0; }"
        "QLineEdit { background:%1; color:%2; border:1px solid %3; border-bottom:1px solid %4;"
        " border-radius:4px; padding:6px 10px; font-size:14px; min-height:20px;"
        " selection-background-color:%5; }"
        "QLineEdit:focus { border-bottom:2px solid %5; }")
        .arg(m_dark ? QString("#2d2d2d") : QString("#ffffff"), text,
             m_dark ? QString("#3d3d3d") : QString("#e5e5e5"),
             m_dark ? QString("#9a9a9a") : QString("#8a8a8a"), m_accent.name());
    qss += QString(
        "QPushButton#oobeSecondaryButton { background:%1; color:%2; border:1px solid %3;"
        " border-radius:4px; padding:0 20px; min-width:96px; min-height:32px; font-size:14px; }"
        "QPushButton#oobeSecondaryButton:hover { background:%4; }"
        "QPushButton#oobeBackButton, QPushButton#oobeIconButton { background:transparent; border:none;"
        " border-radius:4px; }"
        "QPushButton#oobeBackButton:hover, QPushButton#oobeIconButton:hover { background:%5; }")
        .arg(m_dark ? QString("#373737") : QString("#fbfbfb"), text,
             m_dark ? QString("#454545") : QString("#d1d1d1"),
             m_dark ? QString("#3d3d3d") : QString("#f3f3f3"),
             m_dark ? QString("rgba(255,255,255,0.08)") : QString("rgba(0,0,0,0.05)"));
    qss += ArentoTheme::scrollBarQss(m_dark);
    setStyleSheet(qss);

    m_primary->setStyleSheet(QString(
        "QPushButton { background:%1; color:%2; border:1px solid %1; border-radius:4px;"
        " padding:0 20px; min-width:96px; min-height:32px; font-size:14px; }"
        "QPushButton:hover { background:%3; border-color:%3; }"
        "QPushButton:disabled { background:%4; color:%5; border-color:%4; }")
        .arg(m_accent.name(), onAccent, t.accentHover.name(),
             m_dark ? QString("#434343") : QString("#bfbfbf"),
             m_dark ? QString("#a0a0a0") : QString("#ffffff")));

    const QColor ink(text);
    m_back->setIcon(FluentFont::icon("back", 16, ink));
    m_back->setIconSize(QSize(16, 16));
    const auto iconButtons = findChildren<QPushButton *>("oobeIconButton");
    for (auto *b : iconButtons) {
        b->setIcon(FluentFont::icon("refresh", 16, ink));
        b->setIconSize(QSize(16, 16));
    }
    for (auto *sw : std::as_const(m_swatches)) {
        const QString hex = sw->property("swatchColor").toString();
        sw->setChecked(QColor(hex) == m_accent);
        sw->setStyleSheet(QString(
            "QPushButton { background:%1; border:2px solid %2; border-radius:16px; }"
            "QPushButton:checked { border:2px solid %3; }")
            .arg(hex, m_dark ? QString("#2b2b2b") : QString("#fbfbfb"), text));
    }
    m_art->setColors(m_dark, m_accent);
    const auto lists = findChildren<QListWidget *>();
    for (auto *list : lists)
        list->viewport()->update();
    update();
}

void SetupWizard::paintEvent(QPaintEvent *)
{
    // Soft Windows 11 setup backdrop behind the card
    QPainter p(this);
    QLinearGradient g(0, 0, width(), height());
    if (m_dark) {
        g.setColorAt(0.0, QColor("#14243a"));
        g.setColorAt(1.0, QColor("#1c1c1c"));
    } else {
        g.setColorAt(0.0, QColor("#d6e6f5"));
        g.setColorAt(1.0, QColor("#f1f4f9"));
    }
    p.fillRect(rect(), g);
}

void SetupWizard::finish()
{
    // The name is the account's own full name (AccountsService RealName), which Start, the
    // lock screen and a new wizard read through UserAccount::displayName(). Not saved: stay
    // on the name page with the reason instead of reporting the setup as complete.
    QString nameError;
    if (!UserAccount::setDisplayName(m_nameEdit->text(), &nameError)) {
        setCurrentPage(UserPage);
        m_nameError->setText(nameError);
        m_nameError->show();
        return;
    }
    QSettings st("Arento", "ArentoOS");
    st.setValue("oobe/completed", true);
    st.setValue("oobe/usage", m_usage);
    st.setValue("update/autoSnapshot", m_privacyList->item(0)->checkState() == Qt::Checked);
    const bool bat80 = (m_privacyList->item(1)->checkState() == Qt::Checked);
    st.setValue("power/chargeLimit80", bat80);
    st.setValue("power/hwChargeLimit", bat80 ? 80 : 100);
    st.setValue("power/battery80", bat80);
    if (Hardware::hasBatteryChargeLimit())
        Hardware::setBatteryChargeLimit(bat80 ? 80 : 100);

    const QList<QStringList> packApps = {
        {"org.mozilla.firefox", "com.discordapp.Discord", "org.mozilla.Thunderbird"},
        {"org.libreoffice.LibreOffice"},
        {"com.valvesoftware.Steam", "com.usebottles.bottles"},
        {"org.videolan.VLC", "org.gimp.GIMP", "com.obsproject.Studio"}
    };
    QStringList flatpaks;
    for (int i = 0; i < m_appList->count() && i < packApps.size(); ++i) {
        if (m_appList->item(i)->checkState() == Qt::Checked)
            flatpaks << packApps[i];
    }
    if (!flatpaks.isEmpty()) {
        QProcess::startDetached("sh", {"-c",
            "flatpak remote-add --user --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo && "
            "flatpak install -y --user --noninteractive flathub " + flatpaks.join(' ')});
    }
    emit finishedWizard();
}

} // namespace UxOobe

