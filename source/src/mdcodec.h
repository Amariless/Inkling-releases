// Line-oriented Markdown <-> QTextDocument bridge.
//
// Inkling keeps one QTextBlock per line of the file, the same way a notepad
// does, so what the user sees maps 1:1 to what lands on disk. Tables are the
// exception: a QTextTable whose cells are blocks of their own, one table row
// per line plus the delimiter line under the header. Only the subset of
// Markdown the editor can render is interpreted; everything else survives as
// literal text.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QTextCharFormat>
#include <QTextBlockFormat>
#include <QTextImageFormat>
#include <functional>

class QTextDocument;
class QTextCursor;
class QTextBlock;
class QTextList;
class QTextTable;

namespace md {

// An Image run is "![text](href)": its text is the alt text, href the source.
// A Raw run is Markdown the editor cannot show (a link title) and is written
// back exactly as it was read.
enum Flag { Bold = 1, Italic = 2, Strike = 4, Code = 8, Image = 16, Raw = 32 };
constexpr int EmphasisMask = Bold | Italic | Strike;

// Custom format properties stored inside the QTextDocument.
enum Property {
    CodeBlockProp = QTextFormat::UserProperty + 1,
    CodeLangProp,
    InlineCodeProp,
    ColumnAlignProp, // on a header cell's block: 0 none, 1 left, 2 centre, 3 right
    ImageAltProp,    // on an image: its alt text
    RawProp,         // text written back verbatim (see Raw)
    BoldProp,        // **bold** where all text is bold anyway (headings, header cells)
    CodeFenceProp,   // on a code block's first line: "---" (front matter) or "$$" (math)
    RawStyleProp,    // the colour (and underline) come from a wiki link, footnote or math
};

// Markdown the editor keeps exactly as written (see Raw): a wiki link
// "[[note]]", a footnote "[^1]", or math "$x$" / "$$x$$". Gives its length at
// s[i], or 0.
enum class RawKind { None, WikiLink, Footnote, Math };
int rawSpanAt(QStringView s, int i, RawKind *kind = nullptr);

struct Run {
    QString text;
    int flags = 0;
    QString href;
    bool operator==(const Run &o) const { return text == o.text && flags == o.flags && href == o.href; }
};

struct Block {
    enum Kind { Paragraph, Heading, ListItem, CodeLine, Rule, TableRow };
    Kind kind = Paragraph;
    int heading = 0;   // 1..6
    int level = 0;     // list nesting, 1-based
    bool ordered = false;
    int number = 1;    // ordered list item number
    int task = -1;     // -1 = not a task, 0 = unchecked, 1 = checked
    int quote = 0;     // blockquote depth
    QString lang;      // code fence info string (first line of a code group)
    QString fence;     // first line of a code group: "---" or "$$" instead of ```
    QList<Run> runs;
    // Table rows: a header row starts each table and carries the alignments.
    bool header = false;
    QList<QList<Run>> cells;
    QList<int> align;  // per column, see ColumnAlignProp

    QString plainText() const;
};

// Visual parameters used when materialising blocks into a QTextDocument.
struct Style {
    int lineHeight = 125;          // percent
    QStringList monoFamilies;      // preferred monospace families
};

// --- Pure text layer -------------------------------------------------------
QList<Block> parse(QStringView text);
QString serialize(const QList<Block> &blocks);
QList<Run> parseInline(QStringView text);
QString serializeInline(const QList<Run> &runs);

// The blocks as HTML (the body only). imageSource maps an image's source to
// the one written, e.g. to embed it; by default it stays as it is.
QString toHtml(const QList<Block> &blocks, const std::function<QString(const QString &)> &imageSource = {});

// --- QTextDocument layer ---------------------------------------------------
QList<Block> extract(const QTextBlock &first, const QTextBlock &last);
QList<Block> extract(const QTextDocument *doc);

// Tables in the document.
QTextTable *tableAt(const QTextBlock &block);
QTextTable *insertTable(QTextCursor &cursor, const QList<Block> &rows, const Style &style);
void formatTableCell(QTextTable *table, int row, int column, const Style &style);
// Is this line the header of a table ("| a | b |")? Gives its cells.
bool isTableHeaderLine(QStringView line, QStringList *cells = nullptr);

// Writes blocks at the cursor. With reuseCurrentBlock the first block replaces
// the (empty) block under the cursor; otherwise every block is inserted after
// it with insertBlock(). Lists join adjacent lists of the same kind.
void build(QTextCursor &cursor, const QList<Block> &blocks, const Style &style, bool reuseCurrentBlock);

void load(QTextDocument *doc, QStringView markdown, const Style &style);
QString save(const QTextDocument *doc);

// Replaces the blocks first..last (inclusive) with `blocks`. Caller wraps it in
// an edit block when it must be a single undo step.
void replaceBlocks(QTextDocument *doc, int firstBlock, int lastBlock,
                   const QList<Block> &blocks, const Style &style);

// --- Format helpers --------------------------------------------------------
bool isCodeFormat(const QTextCharFormat &f);
QTextCharFormat headingCharFormat(int level);
QTextCharFormat codeCharFormat(const Style &style);
QTextCharFormat linkCharFormat(const QString &href);
QTextCharFormat runFormat(const Run &run, const QTextCharFormat &base, const Style &style);
// Inserts a run with runFormat(), or an image for an Image run.
void insertRun(QTextCursor &cursor, const Run &run, const QTextCharFormat &base, const Style &style);
QTextImageFormat imageFormat(const QString &source, const QString &alt);
QTextBlockFormat blockFormat(const Block &b, const Style &style);
QTextCharFormat blockCharFormat(const Block &b, const Style &style);
int headingSizeAdjustment(int level);
// Line spacing stretches with the tallest thing on a line, so lines with an
// image keep single spacing instead of a gap the size of a text line.
int lineHeightFor(const QTextBlock &block, int lineHeight);
int headingTopMargin(int level);
bool isOrderedStyle(int style);
int bulletStyleForLevel(int level);
QTextList *adjacentList(const QTextBlock &from, int level, bool ordered, bool forward);
int listStart(const QTextList *list);
inline constexpr int kListStartProp = 0x3004; // QTextFormat::ListStart (Qt 6.6)
void setListStart(QTextListFormat &f, int number);
QColor linkColor();
QColor codeForeground();    // inline code; its rounded background is painted by the editor
QColor mathColor();

// Inline-level helpers shared with the editor.
bool isBareUrl(QStringView s);
int matchUrlAt(QStringView s, int pos);   // length of a bare URL at pos, or 0

} // namespace md
