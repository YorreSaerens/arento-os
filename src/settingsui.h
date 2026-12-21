#pragma once
#include "asyncproc.h"
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <functional>

// Building blocks for the pages of Instellingen outside settings.cpp. The object names are
// the style names of SettingsApp.
namespace SettingsUi {

inline QSettings settings() { return QSettings(QStringLiteral("Arento"), QStringLiteral("ArentoOS")); }

inline QVBoxLayout *stack(QWidget *box)
{
    auto *vl = new QVBoxLayout(box);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);
    return vl;
}

// Card with a title, a line of text and room for controls on the right
inline QHBoxLayout *addCard(QWidget *box, const QString &title, const QString &sub, QLabel **subLabel = nullptr)
{
    auto *card = new QWidget(box);
    card->setObjectName("card");
    card->setMinimumHeight(68);
    auto *hl = new QHBoxLayout(card);
    hl->setContentsMargins(16, 12, 16, 12);
    hl->setSpacing(10);
    auto *text = new QVBoxLayout;
    text->setSpacing(1);
    auto *t = new QLabel(card);
    t->setObjectName("cardTitle");
    t->setTextFormat(Qt::PlainText); // names of networks and devices come from outside
    t->setText(title);
    auto *s = new QLabel(card);
    s->setObjectName("cardMuted");
    s->setTextFormat(Qt::PlainText);
    s->setText(sub);
    s->setWordWrap(true);
    text->addWidget(t);
    text->addWidget(s);
    hl->addLayout(text, 1);
    static_cast<QVBoxLayout *>(box->layout())->addWidget(card);
    if (subLabel)
        *subLabel = s;
    return hl;
}

inline QPushButton *addButton(QHBoxLayout *row, const QString &text, const QString &style = QStringLiteral("secondaryBtn"))
{
    auto *btn = new QPushButton(text, row->parentWidget());
    btn->setObjectName(style);
    row->addWidget(btn);
    return btn;
}

inline QComboBox *addCombo(QHBoxLayout *row, const QStringList &items, int current, const QString &name)
{
    auto *cb = new QComboBox(row->parentWidget());
    cb->addItems(items);
    cb->setCurrentIndex(qBound(0, current, int(items.size()) - 1));
    cb->setMinimumWidth(170);
    cb->setFixedHeight(32);
    cb->setAccessibleName(name);
    row->addWidget(cb);
    return cb;
}

inline void clearLayout(QLayout *layout)
{
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (item->widget()) {
            item->widget()->hide();
            item->widget()->deleteLater();
        }
        delete item;
    }
}

inline void warn(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox box(QMessageBox::Warning, title, text, QMessageBox::Ok, parent);
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

inline QString firstLine(const QString &text, const QString &fallback)
{
    const QString line = text.trimmed().section('\n', -1).left(300);
    return line.isEmpty() ? fallback : line;
}

// Writes a file of the system as administrator and then runs a command (a constant of ours)
inline void writeSystemFile(QWidget *context, const QString &path, const QString &content, const QString &after,
                            const std::function<void(bool, const QString &)> &done)
{
    const QString script = QStringLiteral("umask 022; mkdir -p \"$(dirname \"$1\")\" && cat > \"$1\" && ") + after;
    AsyncProc::run(QStringLiteral("pkexec"), {QStringLiteral("sh"), QStringLiteral("-c"), script, QStringLiteral("sh"), path}, context,
                   [done](int code, const QString &, const QString &err) { done(code == 0, err); }, 120000, content.toUtf8());
}

} // namespace SettingsUi
