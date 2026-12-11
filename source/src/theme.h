// Colour themes. A theme is a handful of colours; the palette and the style
// sheet are generated from it once when it changes, so switching themes costs
// nothing while typing.
#pragma once

#include <QColor>
#include <QList>
#include <QPalette>
#include <QString>

struct Theme {
    QString id;
    const char *name;   // translatable
    bool dark;
    QColor chrome;      // title and tab bar
    QColor editor;      // text area, active tab
    QColor surface;     // menus, popups, dialogs
    QColor text;
    QColor muted;
    QColor border;
    QColor accent;

    QColor hover() const;
    QColor selection() const;
    QColor currentLine() const;
    QColor match() const;
    QColor matchCurrent() const;
    QColor accentText() const;
};

namespace theme {

const QList<Theme> &all();
const Theme &byId(const QString &id);
const Theme &current();
// The desktop's accent colour, as Qt read it before Inkling set its palette.
QColor systemAccent();
// Resolves "system" against the OS colour scheme and applies the accent
// (a colour, "system" for the desktop's, or empty for the theme's).
Theme resolve(const QString &id, const QString &light, const QString &dark, const QString &accent, bool systemDark);
void apply(const Theme &t, int uiFontSize);
QString css(const QColor &c);
QColor mix(const QColor &a, const QColor &b, qreal t);

} // namespace theme
