#pragma once
#include <QLocale>
#include <QObject>
#include <QProxyStyle>
#include <QStyledItemDelegate>
#include <QSet>
#include <QString>

// The interface is written in Dutch. With another language chosen, this replaces every text the
// moment a widget shows it, from the catalogues in translations/ (context "ArentoShell"). Lists,
// table headers and combo boxes are translated while they are drawn, so the code behind them keeps
// working with the original text. Run with ARENTO_I18N_LOG=<file> to collect what is still missing.
namespace UiTranslate {

// The text in the chosen language, or the text itself. Numbers may differ: "12 items" uses the
// entry "%1 items". Text between HTML tags and parts divided by " • " are looked up separately.
QString text(const QString &dutch);

// Only when the chosen language is not Dutch
void install(const QString &language);
bool active();

// For the names of days and months
QLocale locale();

class Style : public QProxyStyle
{
public:
    using QProxyStyle::QProxyStyle;
    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override;
};

// The delegate of a list whose items have fixed Dutch names
class Delegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QString displayText(const QVariant &value, const QLocale &locale) const override;
};

class Filter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
};

} // namespace UiTranslate
