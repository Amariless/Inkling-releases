// Built-in translations. Strings are written in English in the code; the
// tables for the other languages live in i18n.cpp and src/i18n/*.inc, so no
// .qm files need to be shipped.
#pragma once

#include <QList>
#include <QPair>
#include <QString>

namespace i18n {
// Installs the translators for the language chosen in the settings. Calling
// it again swaps them, so a new choice applies without restarting.
void install();
// Language actually in use ("en", "es"…), with "system" resolved.
QString current();
// Every interface language: code and its name written in that language.
QList<QPair<QString, QString>> languages();
} // namespace i18n
