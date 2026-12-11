// The two text views: RichEditor (Markdown-backed, formatted) and
// PlainEditor (QPlainTextEdit, lazy layout, for .txt and very large files).
// Both expose the same Editor interface so the rest of the app never cares
// which one it is talking to.
#pragma once

#include "mdcodec.h"
#include "syntax.h"

#include <QElapsedTimer>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTextEdit>
#include <QTimer>
#include <QSet>
#include <QUrl>

class Highlighter;

struct EditorConfig {
    QFont font;
    md::Style style;
    int tabWidth = 4;
    bool useSpaces = false;
    bool wordWrap = true;
    bool highlightLine = true;
    bool lineNumbers = false;  // plain text only
    int maxWidth = 0;          // px at 100% zoom, 0 = unlimited
    int cursorWidth = 2;
    int focusDim = 0;          // 1 sentence, 2 paragraph: the rest of the text is dimmed
    bool typewriter = false;   // the caret line stays in the middle
    bool autoFormat = true;
    bool autoLinks = true;
    bool smartLists = true;
    bool spellcheck = false;
    qint64 spellLimit = 2 * 1024 * 1024;
    QColor currentLine;
    QColor quoteBar;
    QColor codeBackground;
    QColor codeBorder;
    QColor inlineCode;         // rounded background behind `code`
    QColor text;
    QColor muted;
    syntax::Palette syntax;
    QColor scrollHandle;
    QString placeholder;
    QString linkHint;
};

class EditorHub : public QObject
{
    Q_OBJECT
Q_SIGNALS:
    void filesDropped(const QList<QUrl> &urls);
    void zoomChanged(int percent);
    void cursorMoved();
    void editLinkRequested();
    void focused();
    void noteLinkActivated(const QString &target); // [[target]] was clicked
};

class Editor
{
public:
    virtual ~Editor();

    virtual QWidget *widget() = 0;
    virtual QAbstractScrollArea *area() = 0;
    virtual QTextDocument *document() const = 0;
    virtual QTextCursor textCursor() const = 0;
    virtual void setTextCursor(const QTextCursor &c) = 0;
    virtual bool isRich() const = 0;
    virtual QRect cursorRect() const = 0;
    virtual void ensureCursorVisible() = 0;
    virtual void undo() = 0;
    virtual void redo() = 0;
    virtual void cut() = 0;
    virtual void copy() = 0;
    virtual void paste() = 0;
    virtual void selectAll() = 0;
    virtual bool isReadOnly() const = 0;
    virtual QTextCursor cursorAt(const QPoint &viewportPos) const = 0;
    virtual void centerOnCursor() = 0;

    void applyConfig(const EditorConfig &cfg);
    const EditorConfig &config() const { return m_cfg; }
    void setZoom(int percent);
    int zoom() const { return m_zoom; }
    void pastePlain();
    void setSearchSelections(const QList<QTextEdit::ExtraSelection> &sel);
    EditorHub *hub() { return &m_hub; }
    int scrollValue() const;
    void setScrollValue(int v);
    void refreshSpelling();

    // More than one cursor: Alt+click adds one, Alt+drag selects a column,
    // and typing, deleting and moving act on all of them.
    int cursorCount() const { return int(m_extra.size()) + 1; }
    void addCursorVertically(int direction); // -1 above, +1 below
    void selectAllOccurrences();
    void clearExtraCursors();

    // Window-level shortcuts that must win over the text widget's own key
    // bindings (Ctrl+D, Ctrl+K, Ctrl+E... are editing keys on X11).
    static void setReservedShortcuts(const QSet<QKeyCombination> &keys);
    static bool isReserved(const QKeyEvent *e);

protected:
    virtual void applyExtraSelections(const QList<QTextEdit::ExtraSelection> &all) = 0;
    virtual QRect rectFor(const QTextCursor &c) const = 0;
    bool multiCursorKey(QKeyEvent *e);
    // Alt+click and Alt+drag; true when the event was used.
    bool multiCursorMouse(QMouseEvent *e);
    bool multiClipboard(int op); // 0 copy, 1 cut, 2 paste; false with one cursor
    void paintExtraCursors(class QPainter &p);
    void refreshSelections();
    template<class Op> void forEachCursor(Op op, bool edit = true);
    virtual void applyConfigImpl() = 0;
    virtual void setSideMargins(int side) = 0;
    void updateCurrentLine();
    void updateMargins();
    void refreshWrapWidth();
    void applyFont();
    void attachHighlighter();
    bool typingStartsGroup(QChar ch);
    bool edgeArrow(QKeyEvent *e);
    void trimLineSelection();
    bool forwardMarginMouse(QEvent *e);
    void wheelZoom(int delta);
    void addSpellActions(class QMenu *menu, const QPoint &pos);

    EditorConfig m_cfg;
    EditorHub m_hub;
    int m_zoom = 100;
    bool m_plainPaste = false;
    QList<QTextEdit::ExtraSelection> m_lineSel;
    QList<QTextEdit::ExtraSelection> m_searchSel;
    QPointer<Highlighter> m_hl;
    QElapsedTimer m_lastKey;
    bool m_lastWasBoundary = true;
    QList<QTextCursor> m_extra;           // cursors besides textCursor()
    QList<QTextCursor> m_columnBase;      // the cursors when an Alt+click began
    QPoint m_columnFrom;
    bool m_columnDrag = false, m_columnMoved = false;
};

class RichEditor : public QTextEdit, public Editor
{
    Q_OBJECT
public:
    explicit RichEditor(QTextDocument *doc, QWidget *parent = nullptr);

    QWidget *widget() override { return this; }
    QAbstractScrollArea *area() override { return this; }
    QTextDocument *document() const override { return QTextEdit::document(); }
    QTextCursor textCursor() const override { return QTextEdit::textCursor(); }
    void setTextCursor(const QTextCursor &c) override { QTextEdit::setTextCursor(c); }
    bool isRich() const override { return true; }
    QRect cursorRect() const override { return QTextEdit::cursorRect(); }
    void ensureCursorVisible() override { QTextEdit::ensureCursorVisible(); }
    void undo() override { QTextEdit::undo(); }
    void redo() override { QTextEdit::redo(); }
    void cut() override;
    void copy() override
    {
        if (!multiClipboard(0))
            QTextEdit::copy();
    }
    void paste() override
    {
        if (!multiClipboard(2))
            QTextEdit::paste();
    }
    void selectAll() override { QTextEdit::selectAll(); }
    bool isReadOnly() const override { return QTextEdit::isReadOnly(); }
    QTextCursor cursorAt(const QPoint &p) const override { return cursorForPosition(p); }
    void centerOnCursor() override;

    // Formatting commands used by menus, toolbar and shortcuts.
    void toggleFlag(int flag);
    void setHeadingLevel(int level);
    void toggleList(int kind);
    void indentList(int delta);
    void toggleQuote();
    void toggleCodeBlock();
    void insertRule();
    void clearFormatting();
    void applyLink(const QString &text, const QString &href);
    void removeLinkAtCursor();
    void insertMarkdown(const QString &markdown);
    // References to image files at the cursor, relative to the note when they can be.
    void insertImages(const QStringList &files);

    // Tables. Block-level formatting (headings, lists, quotes…) does not
    // apply inside one; the window checks inTable() before offering it.
    bool inTable() const;
    void insertTable(int rows = 2, int columns = 3);
    void tableInsertRow(bool below);
    void tableInsertColumn(bool right);
    void tableRemoveRow();
    void tableRemoveColumn();
    void tableRemove();
    void tableAlignColumn(int align);

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    bool viewportEvent(QEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    bool event(QEvent *e) override;
    bool canInsertFromMimeData(const QMimeData *source) const override;
    void insertFromMimeData(const QMimeData *source) override;
    QMimeData *createMimeDataFromSelection() const override;

    void applyExtraSelections(const QList<QTextEdit::ExtraSelection> &all) override { setExtraSelections(all); }
    QRect rectFor(const QTextCursor &c) const override { return QTextEdit::cursorRect(c); }
    void mouseReleaseEvent(QMouseEvent *e) override;
    void applyConfigImpl() override;
    void setSideMargins(int side) override;
    void showEvent(QShowEvent *e) override;

private:
    void centerCaret();
    void extendScrollRange();
    bool m_typewriter = false;
    bool handleSpecialKey(QKeyEvent *e);
    // A wiki link, footnote or math right under pos (or ending at the caret).
    bool rawSpanAt(const QPoint &pos, md::RawKind *kind, QString *span, int *start) const;
    void markRawSpan();
    void followFootnote(const QString &span, bool fromDefinition);
    bool handleTableKey(QKeyEvent *e);
    bool autoTable(QTextCursor &c);
    class QTextTable *placeTable(QTextCursor c, const QList<md::Block> &rows);
    void moveToCell(class QTextTable *t, int row, int column);
    void insertParagraph(QTextCursor &c);
    bool selectionIsWholeDocument() const;
    void clearWholeDocument();
    void updatePlaceholder();
    void paintBlockDecorations(class QPainter &p, bool background);
    void paintInlineCode(QPainter &p, const QTextBlock &b, const QPointF &offset);
    void paintCodeHeaders(QPainter &p);
    bool codeHeaderClick(const QPoint &pos, bool act);
    void updateCodeHover(const QPoint &pos);
    void chooseCodeLanguage(int firstBlock, const QPoint &globalPos);
    void copyCodeGroup(int firstBlock, int lastBlock);

    // Code blocks laid out in the last paint (viewport coordinates) and the
    // buttons of their language / copy header.
    struct CodeBox {
        int first, last;
        QRectF box;
    };
    struct CodeHeader {
        int first, last;
        QRectF lang, copy;
    };
    QList<CodeBox> m_codeBoxes;
    QList<CodeHeader> m_headers;
    int m_hoverCode = -1;    // first block of the code block under the mouse
    int m_hoverButton = 0;   // 1 language, 2 copy
    int m_caretCode = -1;    // first block of the code block holding the caret
    int m_copiedCode = -1;   // shows a check mark on the copy button for a moment
    bool m_tipShown = false;
    QTimer m_bottomCheck;
    bool checkboxAt(const QPoint &pos, QTextBlock *out) const;
    void stripLinkFromTypingFormat();
};

class PlainEditor : public QPlainTextEdit, public Editor
{
    Q_OBJECT
public:
    explicit PlainEditor(QTextDocument *doc, QWidget *parent = nullptr);

    QWidget *widget() override { return this; }
    QAbstractScrollArea *area() override { return this; }
    QTextDocument *document() const override { return QPlainTextEdit::document(); }
    QTextCursor textCursor() const override { return QPlainTextEdit::textCursor(); }
    void setTextCursor(const QTextCursor &c) override { QPlainTextEdit::setTextCursor(c); }
    bool isRich() const override { return false; }
    QRect cursorRect() const override { return QPlainTextEdit::cursorRect(); }
    void ensureCursorVisible() override { QPlainTextEdit::ensureCursorVisible(); }
    void undo() override { QPlainTextEdit::undo(); }
    void redo() override { QPlainTextEdit::redo(); }
    void cut() override
    {
        if (!multiClipboard(1))
            QPlainTextEdit::cut();
    }
    void copy() override
    {
        if (!multiClipboard(0))
            QPlainTextEdit::copy();
    }
    void paste() override
    {
        if (!multiClipboard(2))
            QPlainTextEdit::paste();
    }
    void selectAll() override { QPlainTextEdit::selectAll(); }
    bool isReadOnly() const override { return QPlainTextEdit::isReadOnly(); }
    QTextCursor cursorAt(const QPoint &p) const override { return cursorForPosition(p); }
    void centerOnCursor() override { QPlainTextEdit::centerCursor(); }

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    bool event(QEvent *e) override;
    bool canInsertFromMimeData(const QMimeData *source) const override;
    void insertFromMimeData(const QMimeData *source) override;

    void applyExtraSelections(const QList<QTextEdit::ExtraSelection> &all) override { setExtraSelections(all); }
    QRect rectFor(const QTextCursor &c) const override { return QPlainTextEdit::cursorRect(c); }
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void applyConfigImpl() override;
    void setSideMargins(int side) override;
    void showEvent(QShowEvent *e) override;

private:
    friend class LineNumbers;
    bool handleSpecialKey(QKeyEvent *e);
    int gutterWidth() const;
    void placeGutter();
    void paintLineNumbers(QPaintEvent *e);

    QWidget *m_gutter = nullptr;
    int m_side = 0;
};
