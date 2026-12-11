// Small dialogs, all drawn with the app's own title bar (FramedDialog).
#pragma once

#include <QColor>
#include <QString>
#include <QStringList>

class QWidget;

namespace dialogs {

enum class LinkResult { Cancel, Apply, Remove };
LinkResult editLink(QWidget *parent, QString *text, QString *url, bool existing);

// Returns the index of the clicked button, or -1 when dismissed (Esc / close).
// The first button is the default one; `destructive` marks one in red-ish text.
int ask(QWidget *parent, const QString &title, const QString &text, const QString &info,
        const QStringList &buttons, int destructive = -1);
bool confirm(QWidget *parent, const QString &title, const QString &text, const QString &yes);
void message(QWidget *parent, const QString &title, const QString &text);
QString getText(QWidget *parent, const QString &title, const QString &label, const QString &value, bool *ok);
int getInt(QWidget *parent, const QString &title, const QString &label, int value, int min, int max, bool *ok);
QColor getColor(QWidget *parent, const QColor &initial, const QString &title);

void about(QWidget *parent);
void firstRun(QWidget *parent);

} // namespace dialogs
