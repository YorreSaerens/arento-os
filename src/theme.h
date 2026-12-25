#pragma once
#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QSettings>
#include <QString>

namespace FluentChrome {
QString controlQss(bool dark, const QColor &accent); // sliders, check boxes, combo arrows
}

// Central Arento OS Design System — Single Source of Truth for colors, spacing, radii, typography & motion
namespace ArentoTheme {

struct Tokens {
    QColor bgBase;
    QColor bgSurface;
    QColor bgElevated;
    QColor borderSubtle;
    QColor textPrimary;
    QColor textSecondary;
    QColor accent;
    QColor accentHover;
    QColor danger;
    QColor success;
    QColor warning;
    int radiusSm = 6;
    int radiusMd = 10;
    int radiusLg = 12;
    int animFastMs = 167;
    int animNormalMs = 250;
};

inline Tokens tokens(bool dark)
{
    const QSettings cfg("Arento", "ArentoOS");
    const bool animOn = cfg.value("ui/animations", true).toBool();
    const QString accentHex = cfg.value("ui/accent", dark ? "#60cdff" : "#0067c0").toString();

    Tokens t;
    t.accent = QColor(accentHex.isEmpty() ? (dark ? "#60cdff" : "#0067c0") : accentHex);
    // Dark windows get the light shade of a colour, as in Windows: dark blue on black is hard to read
    if (dark && t.accent == QColor("#0067c0"))
        t.accent = QColor("#60cdff");
    else if (dark && t.accent.lightness() < 130)
        t.accent.setHsl(t.accent.hslHue(), t.accent.hslSaturation(), 170);
    t.accentHover = dark ? t.accent.lighter(115) : t.accent.darker(110);
    t.danger = QColor("#c42b1c");
    t.success = QColor("#16a34a");
    t.warning = QColor("#f59e0b");
    t.animFastMs = animOn ? 167 : 0;
    t.animNormalMs = animOn ? 250 : 0;

    if (dark) {
        t.bgBase        = QColor("#1c1c20");
        t.bgSurface     = QColor("#26262c");
        t.bgElevated    = QColor("#2f2f38");
        t.borderSubtle  = QColor("#3c3c46");
        t.textPrimary   = QColor("#f3f3f3");
        t.textSecondary = QColor("#a1a1aa");
    } else {
        t.bgBase        = QColor("#f3f3f6");
        t.bgSurface     = QColor("#ffffff");
        t.bgElevated    = QColor("#ececf0");
        t.borderSubtle  = QColor("#d4d4d8");
        t.textPrimary   = QColor("#1a1a1a");
        t.textSecondary = QColor("#5f5f68");
    }
    return t;
}

inline QPalette buildPalette(bool dark)
{
    const Tokens t = tokens(dark);
    QPalette pal;
    pal.setColor(QPalette::Window, t.bgBase);
    pal.setColor(QPalette::WindowText, t.textPrimary);
    pal.setColor(QPalette::Base, t.bgSurface);
    pal.setColor(QPalette::AlternateBase, t.bgElevated);
    pal.setColor(QPalette::ToolTipBase, t.bgElevated);
    pal.setColor(QPalette::ToolTipText, t.textPrimary);
    pal.setColor(QPalette::Text, t.textPrimary);
    pal.setColor(QPalette::Button, t.bgSurface);
    pal.setColor(QPalette::ButtonText, t.textPrimary);
    pal.setColor(QPalette::BrightText, Qt::white);
    pal.setColor(QPalette::Highlight, t.accent);
    pal.setColor(QPalette::HighlightedText, dark ? QColor("#000000") : QColor("#ffffff"));
    pal.setColor(QPalette::PlaceholderText, t.textSecondary);
    return pal;
}

// Windows 11 scroll bars: no arrows, transparent track, a thin thumb that
// widens when hovered or dragged (ScrollBar "panning indicator" look).
inline QString scrollBarQss(bool dark)
{
    const QString thumb = dark ? "rgba(255,255,255,139)" : "rgba(0,0,0,114)";
    const QString thumbHover = dark ? "rgba(255,255,255,200)" : "rgba(0,0,0,155)";
    return QString(
        "QScrollBar:vertical { background: transparent; width: 12px; margin: 0px; border: none; }"
        "QScrollBar:horizontal { background: transparent; height: 12px; margin: 0px; border: none; }"
        "QScrollBar::handle:vertical { background: %1; min-height: 32px; margin: 2px 4px 2px 5px; border-radius: 1px; }"
        "QScrollBar::handle:horizontal { background: %1; min-width: 32px; margin: 5px 2px 4px 2px; border-radius: 1px; }"
        "QScrollBar::handle:vertical:hover, QScrollBar::handle:vertical:pressed { background: %2; margin: 2px 3px 2px 3px; border-radius: 3px; }"
        "QScrollBar::handle:horizontal:hover, QScrollBar::handle:horizontal:pressed { background: %2; margin: 3px 2px 3px 2px; border-radius: 3px; }"
        "QScrollBar::add-line, QScrollBar::sub-line { width: 0px; height: 0px; border: none; background: none; }"
        "QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }"
        "QAbstractScrollArea::corner { background: transparent; border: none; }")
        .arg(thumb, thumbHover);
}

// Windows 11 tooltip: small rounded card, 1px stroke, 12px text.
inline QString toolTipQss(bool dark)
{
    return QString("QToolTip { background: %1; color: %2; border: 1px solid %3; border-radius: 4px; "
                   "padding: 5px 8px 6px 8px; font-size: 12px; }")
        .arg(dark ? "#2c2c2c" : "#f9f9f9", dark ? "#ffffff" : "#1a1a1a", dark ? "#454545" : "#e0e0e0");
}

inline void applyAppTheme(QApplication *app, bool dark)
{
    if (!app) return;
    app->setPalette(buildPalette(dark));
    const Tokens t = tokens(dark);
    // Ensure native Qt dialogs (QMessageBox, QFileDialog, QInputDialog, QMenu) follow Arento dark/light theme
    app->setStyleSheet(QString(
        "QDialog, QMessageBox, QFileDialog { background: %1; color: %2; }"
        "QMenu { background: %3; color: %2; border: 1px solid %4; border-radius: 8px; padding: 4px; }"
        "QMenu::item { padding: 6px 18px; border-radius: 5px; }"
        "QMenu::item:selected { background: %5; color: %6; }")
        .arg(t.bgBase.name(), t.textPrimary.name(), t.bgSurface.name(),
             t.borderSubtle.name(), t.accent.name(), dark ? "#000000" : "#ffffff")
        + toolTipQss(dark) + scrollBarQss(dark) + FluentChrome::controlQss(dark, t.accent));
}

} // namespace ArentoTheme
