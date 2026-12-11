// Syntax highlighting for fenced code blocks.
//
// Each language is a small table (keywords, types, comment and string rules)
// fed to a hand-written line scanner, so highlighting costs one pass per
// visible change and nothing at startup. Multi-line constructs (block
// comments, template and triple-quoted strings, markup tags) carry over
// through an integer state, the way QSyntaxHighlighter expects.
#pragma once

#include <QColor>
#include <QList>
#include <QString>
#include <QStringList>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

namespace syntax {

enum Kind {
    Plain, Keyword, Type, String, Number, Comment, Function, Meta, Constant,
    Variable, Tag, Attribute, Operator, Inserted, Deleted, KindCount
};

struct Span {
    int start;
    int length;
    Kind kind;
};

struct Palette {
    QColor colors[KindCount];
};
Palette palette(bool dark);

int languageCount();
QString languageId(int lang);        // canonical fence name ("python")
QString languageName(int lang);      // display name ("Python")
int findLanguage(QStringView fence); // by name or alias, case-insensitive; -1 if unknown
// Display name for a fence info string: the language name when known, the
// string itself otherwise and empty for no language.
QString displayName(QStringView fence);

// Highlights one line. `state` is what the previous line returned (0 at the
// start of a block); the return value is the state for the next line.
int highlightLine(int lang, QStringView line, int state, QList<Span> *out);

} // namespace syntax

// One highlighter per document: code blocks get syntax colours and, when
// enabled, the rest of the text gets spell checking.
class Highlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit Highlighter(QTextDocument *doc);

    void setOptions(bool spell, const syntax::Palette &palette);
    bool spellEnabled() const { return m_spell; }

protected:
    void highlightBlock(const QString &text) override;

private:
    bool m_spell = false;
    QTextCharFormat m_formats[syntax::KindCount];
    QColor m_colors[syntax::KindCount];
};
