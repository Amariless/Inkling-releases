// Every command the user can trigger, with its default shortcut. Menus, the
// command palette and the shortcut editor all read from this table.
#pragma once

#include <QKeySequence>
#include <QList>
#include <QString>

struct ActionDef {
    const char *id;
    const char *text;      // translatable
    const char *keys;      // portable sequences separated by ';'
    bool checkable = false;
};

namespace actions {
const QList<ActionDef> &all();
const ActionDef *find(const QString &id);
QList<QKeySequence> defaults(const QString &id);
QList<QKeySequence> shortcuts(const QString &id);   // user override or default
QString toText(const QList<QKeySequence> &seqs);
QList<QKeySequence> fromText(const QString &text);
} // namespace actions
