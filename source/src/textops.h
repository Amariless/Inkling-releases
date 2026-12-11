// Editing operations shared by the rich and plain editors.
#pragma once

#include "mdcodec.h"

#include <QTextCursor>
#include <functional>

namespace ops {

// --- block inspection -------------------------------------------------------
bool isCodeBlock(const QTextBlock &b);
bool isRule(const QTextBlock &b);
int headingLevel(const QTextBlock &b);
int quoteLevel(const QTextBlock &b);
std::pair<int, int> blockRange(const QTextCursor &c);
// A code block is a run of code lines at the same quote depth; a line with its
// own language starts a new one (that is how two fences in a row are saved).
bool continuesCodeGroup(const QTextBlock &b);
QTextBlock codeGroupStart(QTextBlock b);
QTextBlock codeGroupEnd(QTextBlock b);
void setCodeLanguage(QTextBlock start, const QString &lang); // undoable; empty = no language

// --- rich block formatting ------------------------------------------------------
enum class ListKind { Bullet, Ordered, Task };

void setHeading(const QTextCursor &c, int level, const md::Style &st);   // toggles off if already that level
void toggleList(const QTextCursor &c, ListKind kind, const md::Style &st);
void changeListIndent(const QTextCursor &c, int delta);
void toggleQuote(const QTextCursor &c);
void toggleCodeBlock(const QTextCursor &c, const md::Style &st);
void insertRule(QTextCursor &c, const md::Style &st);
void makeParagraph(QTextBlock block, const md::Style &st);    // strips block level formatting
void convertToList(QTextBlock block, ListKind kind, int number);
void setQuoteLevel(QTextBlock block, int level); // indented from the side the text starts on
bool quoteFromRight(const QTextBlock &b);         // a right-to-left quote

// --- rich inline formatting -----------------------------------------------------
bool hasFlag(const QTextCharFormat &f, int flag);
QTextCharFormat withFlag(QTextCharFormat f, int flag, bool on, const md::Style &st);
bool rangeHasFlag(QTextDocument *doc, int from, int to, int flag);
void modifyRange(QTextDocument *doc, int from, int to, const std::function<void(QTextCharFormat &)> &fn);
void toggleInline(QTextCursor &c, int flag, const md::Style &st);   // c must have a selection
void clearInline(QTextCursor &c, const md::Style &st);
bool linkRangeAt(QTextDocument *doc, int pos, int *from, int *to, QString *href);
void setLink(QTextCursor &c, const QString &text, const QString &href);
void removeLink(QTextDocument *doc, int pos);

// --- auto formatting while typing (rich) -------------------------------------
bool autoBlock(QTextCursor c, const md::Style &st);     // after a space at the cursor
bool autoInline(QTextCursor c, QChar typed, const md::Style &st, QTextCharFormat *outside);
bool autoLink(QTextCursor c, int wordEnd);              // linkify the word ending at wordEnd
bool autoFenceOrRule(QTextCursor c, const md::Style &st); // on Enter: ``` and --- lines
bool autoDashRule(QTextCursor c, const md::Style &st);    // "----" typed: horizontal line
void clearBlocks(const QTextCursor &c, const md::Style &st); // every block back to a plain paragraph

// --- line operations (rich and plain) ----------------------------------------
void duplicateLines(QTextCursor &c, bool rich, const md::Style &st);
void deleteLines(QTextCursor &c, bool rich, const md::Style &st);
void moveLines(QTextCursor &c, bool up, bool rich, const md::Style &st);
enum class SortMode { Ascending, Descending, Unique };
void sortLines(QTextCursor &c, SortMode mode, bool rich, const md::Style &st);
enum class CaseMode { Upper, Lower, Title };
void changeCase(QTextCursor &c, CaseMode mode);

// --- plain text helpers -------------------------------------------------------
// For "- item", "1. item", "- [ ] item" lines returns the prefix for the next
// line. `onlyMarker` is set when the line has a marker and nothing else.
QString plainListContinuation(const QString &line, bool *onlyMarker, int *markerEnd);
void indentLines(QTextCursor &c, bool outdent, const QString &unit);

// --- comparing versions -----------------------------------------------------------
// The lines of `from` and `to` in order, each marked as kept, removed (only in
// `from`) or added (only in `to`); a shortest such list when it can be found
// quickly, otherwise the differing middle as removed and then added.
struct DiffLine
{
    enum Kind { Same, Removed, Added } kind;
    QString text;
};
QList<DiffLine> diffLines(const QStringList &from, const QStringList &to);

} // namespace ops
