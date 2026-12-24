#include "uitranslate.h"
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QGroupBox>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QRegularExpression>
#include <QStyleOption>
#include <QStylePainter>
#include <QTabBar>
#include <typeinfo>

namespace UiTranslate {
namespace {
bool s_active = false;
QLocale s_locale;

void collect(const QString &text)
{
    static const QString path = qEnvironmentVariable("ARENTO_I18N_LOG");
    static QSet<QString> seen;
    static const QRegularExpression letters("\\p{L}{2}");
    if (path.isEmpty() || seen.contains(text) || !letters.match(text).hasMatch())
        return;
    seen.insert(text);
    QFile f(path);
    if (f.open(QIODevice::Append))
        f.write(QString(text).replace('\n', "\\n").toUtf8() + '\n');
}

// One piece without markup; empty when the catalogue does not have it
QString lookUp(const QString &shown)
{
    // "&Bewerken" and "Sluiten && opslaan": the catalogue has neither the access key nor the doubled &
    static const QRegularExpression accessKey("(?<!&)&(?=[A-Za-z])(?!amp;|lt;|gt;|quot;|nbsp;)");
    const bool doubled = shown.contains(QLatin1String("&&"));
    if (doubled || accessKey.match(shown).hasMatch()) {
        QString plain = shown;
        plain.replace(QLatin1String("&&"), QString(QChar(1))).remove(accessKey).replace(QChar(1), '&');
        return lookUp(plain).replace('&', QLatin1String("&&"));
    }
    const QString &source = shown;
    const QByteArray key = source.toUtf8();
    const QString direct = QCoreApplication::translate("ArentoShell", key.constData());
    if (direct != source)
        return direct;
    static const QRegularExpression number("\\d+(?:[.,:]\\d+)*");
    QStringList numbers;
    QString pattern;
    qsizetype at = 0;
    auto it = number.globalMatch(source);
    while (it.hasNext()) {
        const auto m = it.next();
        numbers << m.captured();
        pattern += source.mid(at, m.capturedStart() - at) + '%' + QString::number(numbers.size());
        at = m.capturedEnd();
    }
    if (numbers.isEmpty() || numbers.size() > 9)
        return {};
    pattern += source.mid(at);
    QString out = QCoreApplication::translate("ArentoShell", pattern.toUtf8().constData());
    if (out == pattern) {
        collect(pattern);
        return {};
    }
    for (qsizetype i = 0; i < numbers.size(); ++i)
        out.replace('%' + QString::number(i + 1), numbers.at(i));
    return out;
}

QString piece(const QString &source)
{
    const QString core = source.trimmed();
    if (core.isEmpty())
        return source;
    // What someone typed stays as it is
    static const QRegularExpression quoted("^([^\"]+)\"(.+)\"$");
    if (const auto m = quoted.match(core); m.hasMatch()) {
        const QString found = lookUp(m.captured(1) + QLatin1String("\"…\""));
        if (!found.isEmpty())
            return QString(source).replace(core, QString(found).replace(QChar(0x2026), m.captured(2)));
    }
    const QString found = lookUp(core);
    if (!found.isEmpty())
        return QString(source).replace(core, found);
    for (const QString &separator : {QStringLiteral("\n"), QStringLiteral("•"), QStringLiteral(" — ")}) {
        if (!core.contains(separator))
            continue;
        QStringList parts = source.split(separator);
        for (QString &part : parts)
            part = piece(part);
        return parts.join(separator);
    }
    static const QRegularExpression number("\\d");
    if (!core.contains(number)) // with numbers: collected as a pattern
        collect(core);
    return source;
}
} // namespace

bool active() { return s_active; }

QLocale locale() { return s_active ? s_locale : QLocale(QLocale::Dutch, QLocale::Netherlands); }

QString text(const QString &dutch)
{
    if (!s_active || dutch.isEmpty() || dutch.size() > 2000)
        return dutch;
    static QHash<QString, QString> cache;
    const auto known = cache.constFind(dutch);
    if (known != cache.constEnd())
        return *known;
    QString out;
    if (dutch.contains('<') && Qt::mightBeRichText(dutch)) {
        static const QRegularExpression tag("<[^>]*>");
        qsizetype at = 0;
        auto it = tag.globalMatch(dutch);
        while (it.hasNext()) {
            const auto m = it.next();
            out += piece(dutch.mid(at, m.capturedStart() - at)) + m.captured();
            at = m.capturedEnd();
        }
        out += piece(dutch.mid(at));
    } else {
        out = piece(QString(dutch));
    }
    if (cache.size() > 5000) // texts with file names and sizes
        cache.clear();
    cache.insert(dutch, out);
    return out;
}

QString Delegate::displayText(const QVariant &value, const QLocale &locale) const
{
    return text(QStyledItemDelegate::displayText(value, locale));
}

void Style::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    if (element == CE_HeaderLabel) {
        if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option)) {
            QStyleOptionHeader copy(*header);
            copy.text = text(copy.text);
            return QProxyStyle::drawControl(element, &copy, painter, widget);
        }
    }
    QProxyStyle::drawControl(element, option, painter, widget);
}

bool Filter::eventFilter(QObject *object, QEvent *event)
{
    const QEvent::Type type = event->type();
    if (type != QEvent::Paint && type != QEvent::Show && type != QEvent::ToolTip)
        return false;
    auto *w = qobject_cast<QWidget *>(object);
    if (!w)
        return false;
    if (type == QEvent::ToolTip) {
        if (const QString tip = text(w->toolTip()); tip != w->toolTip())
            w->setToolTip(tip);
        return false;
    }
    if (type == QEvent::Show) {
        if (const QString name = text(w->accessibleName()); name != w->accessibleName())
            w->setAccessibleName(name);
        if (w->isWindow())
            if (const QString title = text(w->windowTitle()); title != w->windowTitle())
                w->setWindowTitle(title);
    }
    if (auto *label = qobject_cast<QLabel *>(w)) {
        if (const QString t = text(label->text()); t != label->text())
            label->setText(t);
    } else if (auto *button = qobject_cast<QAbstractButton *>(w)) {
        if (const QString t = text(button->text()); t != button->text())
            button->setText(t);
    } else if (auto *edit = qobject_cast<QLineEdit *>(w)) {
        if (const QString t = text(edit->placeholderText()); t != edit->placeholderText())
            edit->setPlaceholderText(t);
    } else if (auto *box = qobject_cast<QGroupBox *>(w)) {
        if (const QString t = text(box->title()); t != box->title())
            box->setTitle(t);
    } else if (auto *tabs = qobject_cast<QTabBar *>(w)) {
        for (int i = 0; i < tabs->count(); ++i)
            if (const QString t = text(tabs->tabText(i)); t != tabs->tabText(i))
                tabs->setTabText(i, t);
    } else if (auto *view = qobject_cast<QAbstractItemView *>(w)) {
        // Only the delegate of Qt itself: one of our own knows what is a file name and what is not
        if (type == QEvent::Show && view->itemDelegate()) {
            const QByteArray name = typeid(*view->itemDelegate()).name();
            if (name == typeid(QStyledItemDelegate).name() || name.contains("QComboBoxDelegate"))
                view->setItemDelegate(new Delegate(view));
        }
    } else if (w->metaObject() == &QComboBox::staticMetaObject && type == QEvent::Paint) {
        struct Box : QComboBox { using QComboBox::initStyleOption; };
        auto *combo = static_cast<Box *>(w);
        const QString shown = text(combo->currentText());
        if (combo->isEditable() || shown == combo->currentText())
            return false;
        QStylePainter painter(combo);
        QStyleOptionComboBox option;
        combo->initStyleOption(&option);
        option.currentText = shown;
        painter.drawComplexControl(QStyle::CC_ComboBox, option);
        painter.drawControl(QStyle::CE_ComboBoxLabel, option);
        return true;
    } else if (qobject_cast<QMenu *>(w) || qobject_cast<QMenuBar *>(w)) {
        const auto actions = w->actions();
        for (QAction *a : actions) {
            // "Openen\tCtrl+O": the shortcut stays
            const QString before = a->text(), shortcut = before.section('\t', 1);
            const QString after = text(before.section('\t', 0, 0)) + (shortcut.isEmpty() ? QString() : '\t' + shortcut);
            if (after != before)
                a->setText(after);
        }
    }
    return false;
}

void install(const QString &language)
{
    s_active = !language.isEmpty() && !language.startsWith(QLatin1String("nl")) && language != QLatin1String("C");
    if (!s_active)
        return;
    s_locale = QLocale(language);
    QLocale::setDefault(s_locale);
    qApp->setStyle(new Style(qApp->style()->name()));
    qApp->installEventFilter(new Filter(qApp));
}

} // namespace UiTranslate
