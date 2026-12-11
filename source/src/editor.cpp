#include "editor.h"
#include "images.h"
#include "spell.h"
#include "textops.h"

#include <QAbstractTextDocumentLayout>
#include <QClipboard>
#include <QGuiApplication>
#include <QTimer>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QRegularExpression>
#include <QTextTable>
#include <QPainter>
#include <QScrollBar>
#include <QStyle>
#include <QTextBlock>
#include <QTextBoundaryFinder>
#include <QTextDocumentFragment>
#include <QFileInfo>
#include <QImage>
#include <QTextList>
#include <QToolTip>
#include <QStyleOptionSlider>
#include <QVariantAnimation>
#include <memory>

#define T(x) QCoreApplication::translate("Inkling", x)

namespace {

bool hasLocalFiles(const QMimeData *m)
{
    if (!m->hasUrls())
        return false;
    const QList<QUrl> urls = m->urls();
    for (const QUrl &u : urls)
        if (!u.isLocalFile())
            return false;
    return !urls.isEmpty();
}

bool onlyImages(const QMimeData *m)
{
    for (const QUrl &u : m->urls())
        if (!images::isImageFile(u.toLocalFile()))
            return false;
    return true;
}

// Images of a pasted web page only make sense with an absolute web address.
void dropLocalImages(QList<md::Block> &blocks)
{
    auto clean = [](QList<md::Run> &runs) {
        runs.removeIf([](const md::Run &r) {
            return (r.flags & md::Image) && !r.href.startsWith(QStringLiteral("https://")) && !r.href.startsWith(QStringLiteral("http://"));
        });
    };
    for (md::Block &b : blocks) {
        clean(b.runs);
        for (QList<md::Run> &cell : b.cells)
            clean(cell);
    }
}

void insertImageRun(QTextCursor &c, const QString &ref, const QString &alt)
{
    c.insertImage(md::imageFormat(ref, alt));
    QTextBlockFormat f = c.blockFormat();
    if (f.lineHeightType() == QTextBlockFormat::ProportionalHeight && f.lineHeight() > 100) {
        f.setLineHeight(100, QTextBlockFormat::ProportionalHeight);
        c.setBlockFormat(f);
    }
}

QString pathsText(const QMimeData *m)
{
    QStringList p;
    for (const QUrl &u : m->urls())
        p << u.toLocalFile();
    return p.join(u'\n');
}

// A copied line usually carries its line break (terminals, line selections).
// Pasted in the middle of a line or on an empty one it would split the line
// or leave a blank one, so it is dropped there; at the start of a line it
// still pastes a whole line above.
QString dropTrailingBreak(QString text, const QTextCursor &c)
{
    const bool lineAbove = !c.hasSelection() && c.atBlockStart() && c.block().length() > 1;
    if (!lineAbove && text.endsWith(u'\n')) {
        text.chop(1);
        if (text.endsWith(u'\r'))
            text.chop(1);
    }
    return text;
}

// Blank lines at the start of what is pasted on an empty line would push the
// text one line down.
QString dropLeadingBreaks(QString text, const QTextCursor &c)
{
    if (c.hasSelection() || c.block().length() > 1)
        return text;
    qsizetype n = 0;
    while (n < text.size() && (text[n] == u'\n' || text[n] == u'\r'))
        ++n;
    return text.mid(n);
}

// Plain text from other programs often carries Markdown: lists, headings,
// quotes or fences at the start of a line. Taken literally, "- a" pasted on a
// list item would become a "- - a" item.
bool looksLikeMarkdown(const QString &text)
{
    static const QRegularExpression re(QStringLiteral(R"(^[ \t]*(?:[-*+] |\d{1,9}[.)] |#{1,6} |> |```))"),
                                       QRegularExpression::MultilineOption);
    return re.match(text).hasMatch();
}

// Web pages often wrap a copied line in <br>s: trim them and blank edges.
void trimDocumentEdges(QTextDocument *doc)
{
    auto blank = [](QChar ch) { return ch == QChar::LineSeparator || ch == QChar::ParagraphSeparator || ch.isSpace(); };
    QTextCursor c(doc);
    while (doc->characterCount() > 1 && blank(doc->characterAt(0)) && !doc->firstBlock().textList()) {
        c.setPosition(0);
        c.deleteChar();
    }
    while (doc->characterCount() > 1 && blank(doc->characterAt(doc->characterCount() - 2))) {
        c.setPosition(doc->characterCount() - 1);
        c.deletePreviousChar();
    }
}

bool isTyping(const QKeyEvent *e)
{
    const QString t = e->text();
    if (t.isEmpty() || !t.front().isPrint())
        return false;
    const auto m = e->modifiers();
    // AltGr arrives as Ctrl+Alt on Windows; plain Ctrl+key is a shortcut.
    return !(m & Qt::ControlModifier) || (m & Qt::AltModifier);
}

void stripAnchor(QTextCharFormat &f)
{
    if (!f.isAnchor())
        return;
    f.setAnchor(false);
    f.clearProperty(QTextFormat::AnchorHref);
    f.clearProperty(QTextFormat::FontUnderline);
    f.clearProperty(QTextFormat::TextUnderlineStyle);
    f.clearForeground();
}

// Thin rounded scroll bar that widens while hovered.
class SlimScrollBar : public QScrollBar
{
public:
    SlimScrollBar(Qt::Orientation o, QWidget *parent)
        : QScrollBar(o, parent)
    {
        setCursor(Qt::ArrowCursor);
        setAttribute(Qt::WA_Hover);
        m_anim.setDuration(140);
        m_anim.setEasingCurve(QEasingCurve::OutCubic);
        QObject::connect(&m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
            m_t = v.toReal();
            update();
        });
    }
    void setHandleColor(const QColor &c)
    {
        m_color = c;
        update();
    }

protected:
    void enterEvent(QEnterEvent *e) override
    {
        animate(1);
        QScrollBar::enterEvent(e);
    }
    void leaveEvent(QEvent *e) override
    {
        if (!isSliderDown())
            animate(0);
        QScrollBar::leaveEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        QScrollBar::mouseReleaseEvent(e);
        if (!underMouse())
            animate(0);
    }
    void paintEvent(QPaintEvent *) override
    {
        if (maximum() <= minimum())
            return;
        QStyleOptionSlider opt;
        initStyleOption(&opt);
        const QRect handle = style()->subControlRect(QStyle::CC_ScrollBar, &opt, QStyle::SC_ScrollBarSlider, this);
        if (handle.isEmpty())
            return;
        const qreal thick = 4 + 4 * m_t;
        const qreal gap = 3;
        QRectF r = orientation() == Qt::Vertical
            ? QRectF(width() - gap - thick, handle.top() + 2, thick, handle.height() - 4)
            : QRectF(handle.left() + 2, height() - gap - thick, handle.width() - 4, thick);
        QColor c = m_color.isValid() ? m_color : palette().color(QPalette::Text);
        c.setAlphaF(0.26 + 0.22 * m_t);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(r, thick / 2, thick / 2);
    }

private:
    void animate(qreal to)
    {
        m_anim.stop();
        m_anim.setStartValue(m_t);
        m_anim.setEndValue(to);
        m_anim.start();
    }
    QVariantAnimation m_anim;
    QColor m_color;
    qreal m_t = 0;
};

void installSlimBars(QAbstractScrollArea *a)
{
    a->setVerticalScrollBar(new SlimScrollBar(Qt::Vertical, a));
    a->setHorizontalScrollBar(new SlimScrollBar(Qt::Horizontal, a));
}

void colorBars(QAbstractScrollArea *a, const QColor &c)
{
    for (QScrollBar *sb : {a->verticalScrollBar(), a->horizontalScrollBar()})
        if (auto *s = dynamic_cast<SlimScrollBar *>(sb))
            s->setHandleColor(c);
}

} // namespace

// ============================================================================
// Editor (shared)

static QSet<QKeyCombination> &reservedKeys()
{
    static QSet<QKeyCombination> keys;
    return keys;
}

void Editor::setReservedShortcuts(const QSet<QKeyCombination> &keys)
{
    reservedKeys() = keys;
}

bool Editor::isReserved(const QKeyEvent *e)
{
    const QKeyCombination k(e->modifiers() & ~Qt::KeypadModifier, Qt::Key(e->key()));
    return reservedKeys().contains(k);
}

Editor::~Editor()
{
    delete m_hl;
}

void Editor::applyConfig(const EditorConfig &cfg)
{
    m_cfg = cfg;
    applyFont();
    applyConfigImpl();
    updateMargins();
    updateCurrentLine();
    attachHighlighter();
}

void Editor::applyFont()
{
    QFont f = m_cfg.font;
    const qreal base = f.pointSizeF() > 0 ? f.pointSizeF() : 11.0;
    f.setPointSizeF(qMax<qreal>(4.0, base * m_zoom / 100.0));
    if (widget()->font() != f)   // a font change re-lays out the whole document
        widget()->setFont(f);
}

void Editor::setZoom(int percent)
{
    percent = qBound(30, percent, 400);
    if (percent == m_zoom)
        return;
    m_zoom = percent;
    applyFont();
    applyConfigImpl();
    updateMargins();
    Q_EMIT m_hub.zoomChanged(m_zoom);
}

void Editor::wheelZoom(int delta)
{
    if (delta != 0)
        setZoom(m_zoom + (delta > 0 ? 10 : -10));
}

void Editor::updateMargins()
{
    QAbstractScrollArea *a = area();
    const int maxW = m_cfg.maxWidth > 0 ? m_cfg.maxWidth * m_zoom / 100 : 0;
    const int sb = a->style()->pixelMetric(QStyle::PM_ScrollBarExtent);
    const int vw = a->width() - sb;
    // The column grows with big windows: each side margin takes at most 20%.
    const int side = maxW > 0 && vw > maxW ? qMin((vw - maxW) / 2, vw / 5) : 0;
    setSideMargins(side);
}

// Qt keeps the old wrap width when the viewport margins change while the
// editor is hidden (or before its first show), so the text would run past the
// edges until the next resize. A synthetic resize makes it lay out again.
void Editor::refreshWrapWidth()
{
    QWidget *vp = area()->viewport();
    QResizeEvent ev(vp->size(), QSize(-1, -1));
    QCoreApplication::sendEvent(vp, &ev);
}

void Editor::updateCurrentLine()
{
    m_lineSel.clear();
    const QTextCursor c = textCursor();
    if (m_cfg.highlightLine && m_cfg.currentLine.isValid() && !c.hasSelection()) {
        QTextEdit::ExtraSelection s;
        s.format.setBackground(m_cfg.currentLine);
        s.format.setProperty(QTextFormat::FullWidthSelection, true);
        s.cursor = c;
        m_lineSel.append(s);
    }
    refreshSelections();
}

void Editor::setSearchSelections(const QList<QTextEdit::ExtraSelection> &sel)
{
    m_searchSel = sel;
    refreshSelections();
}

// --- more than one cursor ------------------------------------------------------

// Focus writing: everything but the sentence or paragraph at the caret fades.
static QList<QTextEdit::ExtraSelection> dimmedRest(const QTextCursor &caret, int mode, const QColor &text, const QColor &back)
{
    QList<QTextEdit::ExtraSelection> out;
    if (mode <= 0 || caret.isNull())
        return out;
    const QTextBlock b = caret.block();
    int from = b.position(), to = b.position() + b.length() - 1;
    if (mode == 1 && !caret.hasSelection()) {
        const QString t = b.text();
        const int p = caret.positionInBlock();
        QTextBoundaryFinder f(QTextBoundaryFinder::Sentence, t);
        f.setPosition(p);
        int start = p, end = int(t.size());
        if (p >= t.size()) {
            start = qMax(0, int(f.toPreviousBoundary()));
        } else {
            if (!f.isAtBoundary())
                start = qMax(0, int(f.toPreviousBoundary()));
            f.setPosition(p);
            end = f.toNextBoundary() < 0 ? int(t.size()) : int(f.position());
        }
        from = b.position() + start;
        to = b.position() + end;
    }
    QColor dim = text;
    dim.setRgbF(text.redF() * 0.35f + back.redF() * 0.65f, text.greenF() * 0.35f + back.greenF() * 0.65f,
                text.blueF() * 0.35f + back.blueF() * 0.65f);
    auto add = [&](int a, int z) {
        if (z <= a)
            return;
        QTextEdit::ExtraSelection s;
        s.cursor = QTextCursor(caret.document());
        s.cursor.setPosition(a);
        s.cursor.setPosition(z, QTextCursor::KeepAnchor);
        s.format.setForeground(dim);
        out.append(s);
    };
    add(0, from);
    add(to, caret.document()->characterCount() - 1);
    return out;
}

void Editor::refreshSelections()
{
    const QPalette pal = area()->palette();
    QList<QTextEdit::ExtraSelection> all = dimmedRest(textCursor(), m_cfg.focusDim, m_cfg.text.isValid() ? m_cfg.text : pal.color(QPalette::Text),
                                                      pal.color(QPalette::Base))
        + m_lineSel + m_searchSel;
    for (const QTextCursor &c : std::as_const(m_extra)) {
        if (!c.hasSelection())
            continue;
        QTextEdit::ExtraSelection s;
        s.cursor = c;
        s.format.setBackground(pal.color(QPalette::Highlight));
        s.format.setForeground(pal.color(QPalette::HighlightedText));
        all.append(s);
    }
    applyExtraSelections(all);
}

void Editor::clearExtraCursors()
{
    if (m_extra.isEmpty())
        return;
    m_extra.clear();
    refreshSelections();
    area()->viewport()->update();
}

// Runs op on every cursor, as one undo step when it edits; cursors that end
// up in the same place become one.
template<class Op> void Editor::forEachCursor(Op op, bool edit)
{
    QTextCursor main = textCursor();
    QList<QTextCursor *> all{&main};
    for (QTextCursor &c : m_extra)
        all.append(&c);
    std::sort(all.begin(), all.end(), [](const QTextCursor *a, const QTextCursor *b) { return a->position() > b->position(); });
    if (edit)
        main.beginEditBlock();
    for (QTextCursor *c : all)
        op(*c);
    if (edit)
        main.endEditBlock();
    QList<QTextCursor> kept;
    for (const QTextCursor &c : std::as_const(m_extra)) {
        const bool same = (c.position() == main.position() && c.anchor() == main.anchor())
            || std::any_of(kept.cbegin(), kept.cend(), [&c](const QTextCursor &k) { return k.position() == c.position() && k.anchor() == c.anchor(); });
        if (!same)
            kept.append(c);
    }
    m_extra = kept;
    setTextCursor(main);
    ensureCursorVisible();
    refreshSelections();
    area()->viewport()->update();
}

bool Editor::multiCursorKey(QKeyEvent *e)
{
    if (m_extra.isEmpty())
        return false;
    const int key = e->key();
    const auto mods = e->modifiers() & ~Qt::KeypadModifier;
    const bool shift = mods & Qt::ShiftModifier, ctrl = mods & Qt::ControlModifier;
    if (key == Qt::Key_Escape) {
        clearExtraCursors();
        return true;
    }
    if (isReadOnly())
        return false;
    if (isTyping(e)) {
        const QString text = e->text();
        forEachCursor([&text](QTextCursor &c) { c.insertText(text); });
        return true;
    }
    switch (key) {
    case Qt::Key_Backspace:
    case Qt::Key_Delete:
        forEachCursor([key, ctrl](QTextCursor &c) {
            if (!c.hasSelection() && ctrl)
                c.movePosition(key == Qt::Key_Backspace ? QTextCursor::PreviousWord : QTextCursor::NextWord, QTextCursor::KeepAnchor);
            if (c.hasSelection())
                c.removeSelectedText();
            else if (key == Qt::Key_Backspace)
                c.deletePreviousChar();
            else
                c.deleteChar();
        });
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        forEachCursor([](QTextCursor &c) { c.insertBlock(); });
        return true;
    case Qt::Key_Tab: {
        if (mods != Qt::NoModifier)
            break;
        const QString unit = m_cfg.useSpaces ? QString(m_cfg.tabWidth, u' ') : QStringLiteral("\t");
        forEachCursor([&unit](QTextCursor &c) { c.insertText(unit); });
        return true;
    }
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Home:
    case Qt::Key_End: {
        if (mods & Qt::AltModifier)
            break;
        QTextCursor::MoveOperation op = QTextCursor::NoMove;
        switch (key) {
        case Qt::Key_Left: op = ctrl ? QTextCursor::WordLeft : QTextCursor::Left; break;
        case Qt::Key_Right: op = ctrl ? QTextCursor::WordRight : QTextCursor::Right; break;
        case Qt::Key_Up: op = QTextCursor::Up; break;
        case Qt::Key_Down: op = QTextCursor::Down; break;
        case Qt::Key_Home: op = QTextCursor::StartOfLine; break;
        default: op = QTextCursor::EndOfLine; break;
        }
        const auto mode = shift ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;
        forEachCursor(
            [op, mode, shift](QTextCursor &c) {
                // Without Shift, an arrow first collapses a selection to its side.
                if (!shift && c.hasSelection() && (op == QTextCursor::Left || op == QTextCursor::Right)) {
                    const int to = op == QTextCursor::Left ? c.selectionStart() : c.selectionEnd();
                    c.setPosition(to);
                    return;
                }
                c.movePosition(op, mode);
            },
            false);
        return true;
    }
    default:
        break;
    }
    if (key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta || key == Qt::Key_AltGr)
        return false;
    clearExtraCursors(); // anything else works on the one cursor
    return false;
}

void Editor::addCursorVertically(int direction)
{
    QTextCursor main = textCursor();
    QTextCursor edge = main;
    for (const QTextCursor &c : std::as_const(m_extra))
        if ((direction < 0) == (c.position() < edge.position()))
            edge = c;
    QTextCursor next = edge;
    next.clearSelection();
    if (!next.movePosition(direction < 0 ? QTextCursor::Up : QTextCursor::Down) || next.position() == edge.position())
        return;
    m_extra.append(main);
    setTextCursor(next);
    ensureCursorVisible();
    refreshSelections();
    area()->viewport()->update();
}

// A cursor on every other place with the selected text (or the word at the
// cursor), so all can be changed at once.
void Editor::selectAllOccurrences()
{
    QTextCursor main = textCursor();
    if (!main.hasSelection())
        main.select(QTextCursor::WordUnderCursor);
    const QString text = main.selectedText();
    if (text.isEmpty() || text.contains(QChar::ParagraphSeparator))
        return;
    QList<QTextCursor> found;
    for (QTextCursor c = document()->find(text, 0, QTextDocument::FindCaseSensitively); !c.isNull();
         c = document()->find(text, c, QTextDocument::FindCaseSensitively)) {
        if (c.selectionStart() != main.selectionStart())
            found.append(c);
        if (found.size() > 5000)
            break;
    }
    m_extra = found;
    setTextCursor(main);
    refreshSelections();
    area()->viewport()->update();
}

bool Editor::multiCursorMouse(QMouseEvent *e)
{
    const QPoint pos = e->position().toPoint();
    const bool alt = (e->modifiers() & Qt::AltModifier) && !(e->modifiers() & Qt::ControlModifier);
    switch (e->type()) {
    case QEvent::MouseButtonPress:
        if (e->button() != Qt::LeftButton)
            return false;
        if (!alt) {
            clearExtraCursors();
            return false;
        }
        m_columnBase = m_extra;
        m_columnBase.append(textCursor());
        m_columnFrom = pos;
        m_columnDrag = true;
        m_columnMoved = false;
        m_extra = m_columnBase;
        setTextCursor(cursorAt(pos));
        forEachCursor([](QTextCursor &) {}, false);
        return true;
    case QEvent::MouseMove: {
        if (!m_columnDrag || !(e->buttons() & Qt::LeftButton))
            return false;
        if (!m_columnMoved && (pos - m_columnFrom).manhattanLength() < 4)
            return true;
        m_columnMoved = true;
        // A column: the same stretch of every line between the two points.
        const QTextBlock a = cursorAt(m_columnFrom).block(), b = cursorAt(pos).block();
        const bool down = a.blockNumber() <= b.blockNumber();
        QList<QTextCursor> lines;
        for (QTextBlock bl = down ? a : b;; bl = bl.next()) {
            if (bl.isVisible()) {
                const int y = rectFor(QTextCursor(bl)).center().y();
                QTextCursor c = cursorAt(QPoint(m_columnFrom.x(), y));
                const QTextCursor to = cursorAt(QPoint(pos.x(), y));
                if (c.block() == bl && to.block() == bl) {
                    c.setPosition(to.position(), QTextCursor::KeepAnchor);
                    lines.append(c);
                }
            }
            if (bl == (down ? b : a) || !bl.next().isValid())
                break;
        }
        if (lines.isEmpty())
            return true;
        const QTextCursor main = down ? lines.takeLast() : lines.takeFirst();
        m_extra = lines;
        setTextCursor(main);
        refreshSelections();
        area()->viewport()->update();
        return true;
    }
    case QEvent::MouseButtonRelease:
        if (!m_columnDrag)
            return false;
        m_columnDrag = false;
        return true;
    default:
        return false;
    }
}

bool Editor::multiClipboard(int op)
{
    if (m_extra.isEmpty())
        return false;
    QList<QTextCursor> all = m_extra;
    all.append(textCursor());
    std::sort(all.begin(), all.end(), [](const QTextCursor &a, const QTextCursor &b) { return a.position() < b.position(); });
    if (op == 2) {
        if (isReadOnly())
            return true;
        const QString text = QGuiApplication::clipboard()->text();
        const QStringList lines = text.split(u'\n');
        // One line per cursor when the numbers match (a copied column).
        QHash<int, QString> piece;
        for (int i = 0; i < all.size(); ++i)
            piece.insert(all[i].position(), lines.size() == all.size() ? lines[i] : text);
        forEachCursor([&piece, &text](QTextCursor &c) { c.insertText(piece.value(c.position(), text)); });
        return true;
    }
    QStringList parts;
    for (const QTextCursor &c : std::as_const(all))
        if (c.hasSelection())
            parts << c.selectedText().replace(QChar::ParagraphSeparator, u'\n');
    if (parts.isEmpty())
        return true;
    QGuiApplication::clipboard()->setText(parts.join(u'\n'));
    if (op == 1 && !isReadOnly())
        forEachCursor([](QTextCursor &c) { c.removeSelectedText(); });
    return true;
}

void Editor::paintExtraCursors(QPainter &p)
{
    for (const QTextCursor &c : std::as_const(m_extra)) {
        const QRect r = rectFor(c);
        p.fillRect(QRect(r.left(), r.top(), qMax(1, m_cfg.cursorWidth), r.height()), m_cfg.text);
    }
}

void Editor::attachHighlighter()
{
    // Formatted notes always get one for their code blocks; plain text only
    // needs it for spelling.
    const bool spell = m_cfg.spellcheck && SpellChecker::compiledIn()
        && document()->characterCount() < m_cfg.spellLimit;
    if (!isRich() && !spell) {
        delete m_hl;
        return;
    }
    if (!m_hl)
        m_hl = new Highlighter(document());
    m_hl->setOptions(spell, m_cfg.syntax);
}

void Editor::refreshSpelling()
{
    if (m_hl && m_hl->spellEnabled())
        m_hl->rehighlight();
}

int Editor::scrollValue() const
{
    return const_cast<Editor *>(this)->area()->verticalScrollBar()->value();
}

void Editor::setScrollValue(int v)
{
    area()->verticalScrollBar()->setValue(v);
}

void Editor::pastePlain()
{
    m_plainPaste = true;
    paste();
    m_plainPaste = false;
}

// Up on the first line goes to the start of the document and Down on the
// last one to the end, like most editors. At the very start or end the key
// does nothing, instead of falling through and restarting the caret blink.
bool Editor::edgeArrow(QKeyEvent *e)
{
    const auto mods = e->modifiers() & ~Qt::KeypadModifier;
    if ((e->key() != Qt::Key_Up && e->key() != Qt::Key_Down) || (mods & ~Qt::ShiftModifier))
        return false;
    const bool up = e->key() == Qt::Key_Up;
    const auto mode = (mods & Qt::ShiftModifier) ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;
    QTextCursor c = textCursor();
    if (QTextCursor probe = c; probe.movePosition(up ? QTextCursor::Up : QTextCursor::Down, mode))
        return false;
    const int before = c.position();
    c.movePosition(up ? QTextCursor::Start : QTextCursor::End, mode);
    if (c.position() != before)
        setTextCursor(c);
    e->accept();
    return true;
}

// A triple click selects the line plus its line break, which puts the caret on
// the next line and drags the break into copies. Keep the line only.
void Editor::trimLineSelection()
{
    QTextCursor c = textCursor();
    if (!c.hasSelection())
        return;
    const QTextBlock b = document()->findBlock(c.selectionStart());
    if (c.selectionStart() != b.position() || !b.next().isValid() || c.selectionEnd() != b.next().position())
        return;
    c.setPosition(b.position());
    c.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
    setTextCursor(c);
}

bool Editor::typingStartsGroup(QChar ch)
{
    const bool boundary = ch.isSpace() || ch.isPunct();
    const bool idle = !m_lastKey.isValid() || m_lastKey.elapsed() > 1500;
    const bool start = idle || (boundary && !m_lastWasBoundary);
    m_lastWasBoundary = boundary;
    m_lastKey.restart();
    return start;
}

// Clicks and wheel turns on the side margins (outside the viewport) act on the
// text. Only events that really land outside the viewport are forwarded: one
// the viewport ignores (a right press, a wheel at the end of the page) comes
// back here through propagation and must not be sent again, or it loops.
bool Editor::forwardMarginMouse(QEvent *e)
{
    static bool forwarding = false;
    QPointF pos;
    switch (e->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
        pos = static_cast<QMouseEvent *>(e)->position();
        break;
    case QEvent::Wheel:
        pos = static_cast<QWheelEvent *>(e)->position();
        break;
    default:
        return false;
    }
    QWidget *vp = area()->viewport();
    if (forwarding || vp->geometry().contains(pos.toPoint()))
        return false;
    QPointF p = vp->mapFrom(widget(), pos);
    p.setX(qBound<qreal>(0, p.x(), vp->width() - 1));
    p.setY(qBound<qreal>(0, p.y(), vp->height() - 1));
    forwarding = true;
    if (e->type() == QEvent::Wheel) {
        auto *we = static_cast<QWheelEvent *>(e);
        QWheelEvent ev(p, we->globalPosition(), we->pixelDelta(), we->angleDelta(), we->buttons(), we->modifiers(),
                       we->phase(), we->inverted(), we->source());
        QCoreApplication::sendEvent(vp, &ev);
    } else {
        auto *me = static_cast<QMouseEvent *>(e);
        QMouseEvent ev(me->type(), p, me->globalPosition(), me->button(), me->buttons(), me->modifiers());
        QCoreApplication::sendEvent(vp, &ev);
    }
    forwarding = false;
    return true;
}

void Editor::addSpellActions(QMenu *menu, const QPoint &pos)
{
    SpellChecker *sc = SpellChecker::instance();
    if (!m_hl || !m_hl->spellEnabled() || !sc->isReady())
        return;
    const QTextCursor c = cursorAt(pos);
    const QTextBlock b = c.block();
    int start, len;
    if (!SpellChecker::wordAt(b.text(), c.positionInBlock(), &start, &len))
        return;
    const QString word = b.text().mid(start, len);
    if (sc->check(word))
        return;
    QList<QAction *> acts;
    const QStringList sugg = sc->suggest(word);
    QTextDocument *doc = document();
    const int from = b.position() + start;
    for (const QString &s : sugg) {
        auto *a = new QAction(s, menu);
        QFont f = a->font();
        f.setBold(true);
        a->setFont(f);
        QObject::connect(a, &QAction::triggered, menu, [doc, from, len, s] {
            QTextCursor r(doc);
            r.setPosition(from);
            r.setPosition(from + len, QTextCursor::KeepAnchor);
            r.insertText(s);
        });
        acts << a;
    }
    if (sugg.isEmpty()) {
        auto *a = new QAction(T("(No suggestions)"), menu);
        a->setEnabled(false);
        acts << a;
    }
    auto *add = new QAction(T("Add \"%1\" to dictionary").arg(word), menu);
    QObject::connect(add, &QAction::triggered, menu, [sc, word] { sc->addToPersonal(word); });
    auto *ign = new QAction(T("Ignore"), menu);
    QObject::connect(ign, &QAction::triggered, menu, [sc, word] { sc->ignoreWord(word); });
    acts << add << ign;
    auto *sep = new QAction(menu);
    sep->setSeparator(true);
    acts << sep;
    menu->insertActions(menu->actions().value(0), acts);
}

// ============================================================================
// RichEditor

RichEditor::RichEditor(QTextDocument *doc, QWidget *parent)
    : QTextEdit(parent)
{
    setDocument(doc);
    setFrameShape(QFrame::NoFrame);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
    setAcceptRichText(true);
    setTabChangesFocus(false);
    setCursor(Qt::IBeamCursor);
    installSlimBars(this);
    viewport()->setMouseTracking(true);
    // Text typed next to Markdown kept verbatim (a titled link) is ordinary text.
    // Inside a wiki link or math, typing stays part of it.
    connect(this, &QTextEdit::currentCharFormatChanged, this, [this](const QTextCharFormat &f) {
        if (!f.hasProperty(md::RawProp) || textCursor().hasSelection())
            return;
        QTextCursor next = textCursor();
        if (!next.atBlockEnd() && next.movePosition(QTextCursor::NextCharacter) && next.charFormat().hasProperty(md::RawProp)
            && !textCursor().atBlockStart())
            return;
        QTextCharFormat clean = f;
        clean.clearProperty(md::RawProp);
        if (clean.boolProperty(md::RawStyleProp)) {
            clean.clearProperty(md::RawStyleProp);
            clean.clearForeground();
            clean.setFontUnderline(false);
        }
        setCurrentCharFormat(clean);
    });
    // Scrolling to the caret leaves the page's margin out of view, so the
    // last line typed sat on the window's edge. On the first or last line
    // the view goes all the way to that end instead.
    m_bottomCheck.setSingleShot(true);
    m_bottomCheck.setInterval(0);
    connect(&m_bottomCheck, &QTimer::timeout, this, [this] {
        if (m_cfg.typewriter) {
            centerCaret();
            return;
        }
        const QTextCursor c = textCursor();
        const QTextBlock b = c.block();
        const bool first = b == document()->firstBlock(), last = b == document()->lastBlock();
        if ((!first && !last) || !b.layout())
            return;
        const QRect r = cursorRect();
        if (r.top() < 0 || r.bottom() > viewport()->height())
            return; // the caret is out of sight: the reader looks elsewhere
        const QTextLine line = b.layout()->lineForTextPosition(c.positionInBlock());
        const int n = line.isValid() ? line.lineNumber() : 0;
        QScrollBar *bar = verticalScrollBar();
        if (last && n == b.layout()->lineCount() - 1)
            bar->setValue(bar->maximum());
        else if (first && n == 0)
            bar->setValue(0);
    });
    connect(this, &QTextEdit::cursorPositionChanged, &m_bottomCheck, qOverload<>(&QTimer::start));
    // Typewriter scrolling needs room to bring the last line to the middle:
    // half a screen more of scrolling than Qt gives.
    connect(verticalScrollBar(), &QScrollBar::rangeChanged, this, [this] {
        if (m_cfg.typewriter)
            QTimer::singleShot(0, this, [this] { extendScrollRange(); });
    });
    connect(document(), &QTextDocument::contentsChanged, &m_bottomCheck, qOverload<>(&QTimer::start));
    connect(this, &QTextEdit::cursorPositionChanged, this, [this] {
        updateCurrentLine();
        updatePlaceholder();
        const QTextBlock cb = textCursor().block();
        const int code = ops::isCodeBlock(cb) ? ops::codeGroupStart(cb).blockNumber() : -1;
        if (code != m_caretCode) {
            m_caretCode = code; // the code header follows the caret
            viewport()->update();
        }
        Q_EMIT m_hub.cursorMoved();
    });
    connect(doc, &QTextDocument::contentsChanged, this, [this] { updatePlaceholder(); });
    connect(this, &QTextEdit::selectionChanged, this, [this] { updateCurrentLine(); });
    connect(SpellChecker::instance(), &SpellChecker::dictionariesChanged, this, [this] { refreshSpelling(); });
}

void RichEditor::extendScrollRange()
{
    QScrollBar *bar = verticalScrollBar();
    const int want = qMax(0, int(document()->size().height()) - viewport()->height() / 2);
    if (m_cfg.typewriter && bar->maximum() < want)
        bar->setRange(bar->minimum(), want);
}

void RichEditor::centerCaret()
{
    if (QGuiApplication::mouseButtons() != Qt::NoButton)
        return; // not while selecting with the mouse
    extendScrollRange();
    QScrollBar *bar = verticalScrollBar();
    bar->setValue(bar->value() + cursorRect().center().y() - viewport()->height() / 2);
}

void RichEditor::applyConfigImpl()
{
    const bool typewriterChanged = m_typewriter != m_cfg.typewriter;
    m_typewriter = m_cfg.typewriter;
    if (typewriterChanged)
        refreshWrapWidth(); // Qt sets the scroll range again; the extension follows it
    setLineWrapMode(m_cfg.wordWrap ? QTextEdit::WidgetWidth : QTextEdit::NoWrap);
    setHorizontalScrollBarPolicy(m_cfg.wordWrap ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    setTabStopDistance(QFontMetricsF(font()).horizontalAdvance(u' ') * m_cfg.tabWidth);
    setCursorWidth(m_cfg.cursorWidth);
    colorBars(this, m_cfg.scrollHandle);
    updatePlaceholder();
}

void RichEditor::updatePlaceholder()
{
    // The hint only makes sense on a plain first line: on an empty heading or
    // list item it would be drawn in the wrong size and position.
    const QTextBlock b = document()->firstBlock();
    const QTextBlockFormat f = b.blockFormat();
    const bool plain = document()->blockCount() == 1 && !b.textList() && f.headingLevel() == 0
        && !f.boolProperty(md::CodeBlockProp) && ops::quoteLevel(b) == 0 && !ops::isRule(b);
    const QString want = plain ? m_cfg.placeholder : QString();
    if (placeholderText() != want)
        setPlaceholderText(want);
}

bool RichEditor::selectionIsWholeDocument() const
{
    const QTextCursor c = textCursor();
    return c.hasSelection() && c.selectionStart() == 0 && c.selectionEnd() >= document()->characterCount() - 1;
}

void RichEditor::clearWholeDocument()
{
    // Deleting everything must also drop lists, headings and code blocks,
    // otherwise the last block's formatting survives on the empty first line.
    QTextCursor c = textCursor();
    c.beginEditBlock();
    c.removeSelectedText();
    ops::makeParagraph(c.block(), m_cfg.style);
    ops::setQuoteLevel(c.block(), 0);
    c.setBlockCharFormat(QTextCharFormat());
    c.setCharFormat(QTextCharFormat());
    c.endEditBlock();
    setTextCursor(c);
    setCurrentCharFormat(QTextCharFormat());
}

void RichEditor::cut()
{
    if (multiClipboard(1))
        return;
    if (selectionIsWholeDocument() && !isReadOnly()) {
        copy();
        clearWholeDocument();
        return;
    }
    QTextEdit::cut();
}

void RichEditor::centerOnCursor()
{
    const QRect r = QTextEdit::cursorRect();
    QScrollBar *sb = verticalScrollBar();
    sb->setValue(sb->value() + r.center().y() - viewport()->height() / 2);
}

void RichEditor::stripLinkFromTypingFormat()
{
    const QTextCursor c = textCursor();
    QTextCharFormat f = currentCharFormat();
    if (!f.isAnchor())
        return;
    QTextCursor n(c);
    const bool nextIsLink = !c.atBlockEnd() && n.movePosition(QTextCursor::NextCharacter)
        && n.charFormat().isAnchor() && n.charFormat().anchorHref() == f.anchorHref();
    if (!nextIsLink) {
        stripAnchor(f);
        setCurrentCharFormat(f);
    }
}

void RichEditor::insertParagraph(QTextCursor &c)
{
    QTextBlockFormat bf = c.blockFormat();
    bf.clearProperty(md::CodeLangProp);
    bf.clearProperty(md::CodeFenceProp);
    QTextCharFormat cf = c.charFormat();
    stripAnchor(cf);
    c.insertBlock(bf, cf);
}

// --- tables --------------------------------------------------------------------

bool RichEditor::inTable() const
{
    return textCursor().currentTable() != nullptr;
}

void RichEditor::moveToCell(QTextTable *t, int row, int column)
{
    const QTextTableCell cell = t->cellAt(qBound(0, row, t->rows() - 1), qBound(0, column, t->columns() - 1));
    if (!cell.isValid())
        return;
    setTextCursor(cell.lastCursorPosition());
    ensureCursorVisible();
}

// Puts a table below the cursor's line, or in its place when the line is empty.
QTextTable *RichEditor::placeTable(QTextCursor c, const QList<md::Block> &rows)
{
    QTextBlock b = c.block();
    const bool emptyLine = b.length() <= 1 && b.previous().isValid() && !md::tableAt(b.previous());
    if (emptyLine)
        c.setPosition(b.previous().position() + b.previous().length() - 1);
    else
        c.movePosition(QTextCursor::EndOfBlock);
    QTextTable *t = md::insertTable(c, rows, m_cfg.style);
    QTextCursor after = t->lastCursorPosition();
    after.movePosition(QTextCursor::NextBlock);
    if (QTextList *l = after.currentList())
        l->remove(after.block());
    after.setBlockFormat(md::blockFormat(md::Block(), m_cfg.style));
    after.setBlockCharFormat(QTextCharFormat());
    if (emptyLine && after.block().next() == b && b.length() <= 1) {
        // The empty line the table took the place of.
        QTextCursor rm(b);
        rm.deletePreviousChar();
    }
    return t;
}

void RichEditor::insertTable(int rows, int columns)
{
    QTextCursor c = textCursor();
    if (c.currentTable())
        return;
    QList<md::Block> blocks;
    for (int r = 0; r < rows; ++r) {
        md::Block row;
        row.kind = md::Block::TableRow;
        row.header = r == 0;
        blocks << row;
    }
    blocks[0].cells.resize(columns);
    c.beginEditBlock();
    QTextTable *t = placeTable(c, blocks);
    c.endEditBlock();
    moveToCell(t, 0, 0);
}

void RichEditor::tableInsertRow(bool below)
{
    QTextCursor c = textCursor();
    QTextTable *t = c.currentTable();
    if (!t)
        return;
    const QTextTableCell cell = t->cellAt(c);
    if (!cell.isValid())
        return;
    // Nothing goes above the header: Markdown tables have exactly one.
    const int at = below ? cell.row() + 1 : qMax(1, cell.row());
    c.beginEditBlock();
    t->insertRows(at, 1);
    for (int k = 0; k < t->columns(); ++k)
        md::formatTableCell(t, at, k, m_cfg.style);
    c.endEditBlock();
    moveToCell(t, at, cell.column());
}

void RichEditor::tableInsertColumn(bool right)
{
    QTextCursor c = textCursor();
    QTextTable *t = c.currentTable();
    if (!t)
        return;
    const QTextTableCell cell = t->cellAt(c);
    if (!cell.isValid())
        return;
    const int at = right ? cell.column() + 1 : cell.column();
    c.beginEditBlock();
    t->insertColumns(at, 1);
    for (int r = 0; r < t->rows(); ++r)
        md::formatTableCell(t, r, at, m_cfg.style);
    c.endEditBlock();
    moveToCell(t, cell.row(), at);
}

void RichEditor::tableRemoveRow()
{
    QTextCursor c = textCursor();
    QTextTable *t = c.currentTable();
    if (!t)
        return;
    const QTextTableCell cell = t->cellAt(c);
    if (!cell.isValid())
        return;
    if (t->rows() <= 1) {
        tableRemove();
        return;
    }
    c.beginEditBlock();
    if (cell.row() == 0) {
        // The next row becomes the header and keeps the column alignments.
        QList<int> align;
        for (int k = 0; k < t->columns(); ++k)
            align << t->cellAt(0, k).firstCursorPosition().blockFormat().intProperty(md::ColumnAlignProp);
        t->removeRows(0, 1);
        for (int k = 0; k < t->columns(); ++k) {
            QTextCursor h = t->cellAt(0, k).firstCursorPosition();
            QTextBlockFormat bf = h.blockFormat();
            bf.setProperty(md::ColumnAlignProp, align.value(k));
            h.setBlockFormat(bf);
            md::formatTableCell(t, 0, k, m_cfg.style);
            QTextCursor all = t->cellAt(0, k).firstCursorPosition();
            all.setPosition(t->cellAt(0, k).lastPosition(), QTextCursor::KeepAnchor);
            QTextCharFormat bold;
            bold.setFontWeight(QFont::Bold);
            all.mergeCharFormat(bold);
        }
    } else {
        t->removeRows(cell.row(), 1);
    }
    c.endEditBlock();
    moveToCell(t, qMin(cell.row(), t->rows() - 1), cell.column());
}

void RichEditor::tableRemoveColumn()
{
    QTextCursor c = textCursor();
    QTextTable *t = c.currentTable();
    if (!t)
        return;
    const QTextTableCell cell = t->cellAt(c);
    if (!cell.isValid())
        return;
    if (t->columns() <= 1) {
        tableRemove();
        return;
    }
    c.beginEditBlock();
    t->removeColumns(cell.column(), 1);
    c.endEditBlock();
    moveToCell(t, cell.row(), qMin(cell.column(), t->columns() - 1));
}

void RichEditor::tableRemove()
{
    QTextCursor c = textCursor();
    QTextTable *t = c.currentTable();
    if (!t)
        return;
    const int before = t->firstPosition() - 1;
    c.beginEditBlock();
    t->removeRows(0, t->rows());
    c.endEditBlock();
    QTextCursor out(document());
    out.setPosition(qBound(0, before, document()->characterCount() - 1));
    setTextCursor(out);
}

void RichEditor::tableAlignColumn(int align)
{
    QTextCursor c = textCursor();
    QTextTable *t = c.currentTable();
    if (!t)
        return;
    const int col = t->cellAt(c).column();
    c.beginEditBlock();
    QTextCursor h = t->cellAt(0, col).firstCursorPosition();
    QTextBlockFormat bf = h.blockFormat();
    bf.setProperty(md::ColumnAlignProp, align);
    h.setBlockFormat(bf);
    for (int r = 0; r < t->rows(); ++r)
        md::formatTableCell(t, r, col, m_cfg.style);
    c.endEditBlock();
}

// Tab and Enter move between cells (adding a row past the last one);
// Shift+Enter breaks the line inside a cell and Ctrl+Enter leaves the table.
bool RichEditor::handleTableKey(QKeyEvent *e)
{
    QTextCursor c = textCursor();
    QTextTable *t = c.currentTable();
    if (!t)
        return false;
    const int key = e->key();
    const auto mods = e->modifiers() & ~Qt::KeypadModifier;
    const QTextTableCell cell = t->cellAt(c);
    if (!cell.isValid())
        return false;
    const int row = cell.row(), col = cell.column();
    auto appendRow = [&] {
        c.beginEditBlock();
        t->appendRows(1);
        for (int k = 0; k < t->columns(); ++k)
            md::formatTableCell(t, t->rows() - 1, k, m_cfg.style);
        c.endEditBlock();
    };
    if (key == Qt::Key_Tab && mods == Qt::NoModifier) {
        m_lastWasBoundary = true;
        if (col + 1 < t->columns()) {
            moveToCell(t, row, col + 1);
        } else {
            if (row + 1 >= t->rows())
                appendRow();
            moveToCell(t, row + 1, 0);
        }
        return true;
    }
    if (key == Qt::Key_Backtab) {
        if (col > 0)
            moveToCell(t, row, col - 1);
        else if (row > 0)
            moveToCell(t, row - 1, t->columns() - 1);
        return true;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        m_lastWasBoundary = true;
        if (mods & Qt::ShiftModifier) {
            c.insertText(QString(QChar::LineSeparator));
            return true;
        }
        if (mods & Qt::ControlModifier) {
            QTextCursor after = t->lastCursorPosition();
            after.movePosition(QTextCursor::NextBlock);
            if (after.block().length() > 1) {
                after.beginEditBlock();
                after.insertBlock(md::blockFormat(md::Block(), m_cfg.style), QTextCharFormat());
                after.movePosition(QTextCursor::PreviousBlock);
                after.endEditBlock();
            }
            setTextCursor(after);
            ensureCursorVisible();
            return true;
        }
        if (mods == Qt::NoModifier) {
            if (row + 1 >= t->rows())
                appendRow();
            moveToCell(t, row + 1, col);
            return true;
        }
    }
    return false;
}

// "| a | b |" + Enter turns the line into a table with an empty first row.
bool RichEditor::autoTable(QTextCursor &c)
{
    const QTextBlock b = c.block();
    QStringList cells;
    if (!m_cfg.autoFormat || c.hasSelection() || !c.atBlockEnd() || b.textList() || ops::headingLevel(b) > 0
        || ops::quoteLevel(b) > 0 || ops::isCodeBlock(b) || md::tableAt(b) || !md::isTableHeaderLine(b.text(), &cells))
        return false;
    QString md = b.text().trimmed() + QStringLiteral("\n|"), empty = QStringLiteral("\n|");
    for (int k = 0; k < cells.size(); ++k) {
        md += QStringLiteral(" --- |");
        empty += QStringLiteral("  |");
    }
    const QList<md::Block> rows = md::parse(QString(md + empty));
    if (rows.size() != 2 || rows[0].kind != md::Block::TableRow)
        return false;
    QTextCursor line(b);
    line.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    line.removeSelectedText();
    QTextTable *t = placeTable(line, rows);
    c = t->cellAt(1, 0).firstCursorPosition();
    return true;
}

bool RichEditor::handleSpecialKey(QKeyEvent *e)
{
    const int key = e->key();
    const auto mods = e->modifiers() & ~Qt::KeypadModifier;
    QTextCursor c = textCursor();
    QTextBlock b = c.block();
    const md::Style &st = m_cfg.style;
    if (handleTableKey(e))
        return true;
    const bool inCell = c.currentTable() != nullptr;

    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && (mods & Qt::ControlModifier) && !(mods & Qt::AltModifier)) {
        // Ctrl+Enter leaves a list, quote or code block: new plain line below.
        m_lastWasBoundary = true;
        c.beginEditBlock();
        if (c.hasSelection())
            c.removeSelectedText();
        b = c.block();
        if (b.length() <= 1 && (b.textList() || ops::isCodeBlock(b) || ops::quoteLevel(b) > 0 || ops::headingLevel(b) > 0)) {
            ops::makeParagraph(b, st);
            ops::setQuoteLevel(b, 0);
        } else {
            c.movePosition(QTextCursor::EndOfBlock);
            c.insertBlock(md::blockFormat(md::Block(), st), QTextCharFormat());
        }
        c.endEditBlock();
        setTextCursor(c);
        setCurrentCharFormat(QTextCharFormat());
        ensureCursorVisible();
        return true;
    }

    if (key == Qt::Key_Backspace && mods == Qt::NoModifier && !c.hasSelection() && c.atBlockStart() && !inCell
        && b.previous().isValid() && ops::isRule(b.previous()) && !ops::isRule(b)) {
        // Backspace right after a horizontal line turns it back into "---".
        m_lastWasBoundary = true;
        QTextBlock rule = b.previous();
        QTextCursor r(rule);
        r.beginEditBlock();
        md::Block para;
        para.quote = ops::quoteLevel(rule);
        r.setBlockFormat(md::blockFormat(para, st));
        r.setBlockCharFormat(QTextCharFormat());
        r.insertText(QStringLiteral("---"), QTextCharFormat());
        const int pos = r.position();
        r.movePosition(QTextCursor::EndOfBlock);
        r.deleteChar();
        r.endEditBlock();
        QTextCursor out(document());
        out.setPosition(pos);
        setTextCursor(out);
        return true;
    }

    if ((key == Qt::Key_Backspace || key == Qt::Key_Delete) && mods == Qt::NoModifier && !c.hasSelection()) {
        // Joining a plain line with an empty list item or quote line: Qt would
        // keep the plain line's format and the bullet would vanish. The text
        // moves into the item instead.
        const bool back = key == Qt::Key_Backspace;
        const QTextBlock item = back ? b.previous() : b;
        const QTextBlock line = back ? b : b.next();
        const bool atEdge = back ? c.atBlockStart() : c.atBlockEnd();
        if (atEdge && item.isValid() && line.isValid() && item.length() <= 1 && !md::tableAt(item) && !md::tableAt(line)
            && (item.textList() || ops::quoteLevel(item) > 0) && !ops::isCodeBlock(item)
            && !line.textList() && ops::quoteLevel(line) == 0 && ops::headingLevel(line) == 0
            && !ops::isCodeBlock(line) && !ops::isRule(line)) {
            m_lastWasBoundary = true;
            c.beginEditBlock();
            QTextCursor lc(line);
            lc.setBlockFormat(item.blockFormat());
            if (QTextList *l = item.textList())
                l->add(line);
            c.setPosition(item.position());
            c.deleteChar();
            c.endEditBlock();
            setTextCursor(c);
            return true;
        }
    }

    if (selectionIsWholeDocument() && (key == Qt::Key_Backspace || key == Qt::Key_Delete)) {
        clearWholeDocument();
        return true;
    }
    if (e == QKeySequence::Cut) {
        cut();
        return true;
    }

    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && !(mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        m_lastWasBoundary = true;
        if (m_cfg.autoLinks && !c.hasSelection())
            ops::autoLink(c, c.position());
        c = textCursor();
        b = c.block();
        c.beginEditBlock();
        if (c.hasSelection()) {
            c.removeSelectedText();
            b = c.block();
        }
        if (ops::isCodeBlock(b)) {
            const bool lastOfGroup = !(b.next().isValid() && ops::isCodeBlock(b.next()));
            if (b.length() <= 1 && lastOfGroup)
                ops::makeParagraph(b, st);
            else
                insertParagraph(c);
        } else if (autoTable(c)) {
            // c is now in the first empty row
        } else if (m_cfg.autoFormat && ops::autoFenceOrRule(c, st)) {
            c = textCursor();
            if (ops::isRule(c.block()))
                c.movePosition(QTextCursor::NextBlock);
        } else if (QTextList *list = b.textList()) {
            if (b.length() <= 1) {
                if (list->format().indent() > 1)
                    ops::changeListIndent(c, -1);
                else
                    ops::makeParagraph(b, st);
            } else {
                QTextBlockFormat bf = b.blockFormat();
                if (bf.marker() != QTextBlockFormat::MarkerType::NoMarker)
                    bf.setMarker(QTextBlockFormat::MarkerType::Unchecked);
                QTextCharFormat cf = c.charFormat();
                stripAnchor(cf);
                c.insertBlock(bf, cf);
            }
        } else if (ops::quoteLevel(b) > 0 && b.length() <= 1) {
            ops::setQuoteLevel(b, ops::quoteLevel(b) - 1);
        } else if (ops::isRule(b)) {
            c.movePosition(QTextCursor::EndOfBlock);
            md::Block para;
            para.quote = ops::quoteLevel(b);
            c.insertBlock(md::blockFormat(para, st), QTextCharFormat());
        } else if (ops::headingLevel(b) > 0 && c.atBlockEnd()) {
            md::Block para;
            para.quote = ops::quoteLevel(b);
            c.insertBlock(md::blockFormat(para, st), QTextCharFormat());
        } else {
            insertParagraph(c);
        }
        c.endEditBlock();
        setTextCursor(c);
        ensureCursorVisible();
        return true;
    }

    if (key == Qt::Key_Backspace && mods == Qt::NoModifier && !c.hasSelection() && c.atBlockStart()) {
        m_lastWasBoundary = true;
        if (b.textList() || ops::headingLevel(b) > 0 || ops::isRule(b)
            || (ops::isCodeBlock(b) && !(b.previous().isValid() && ops::isCodeBlock(b.previous())))) {
            c.beginEditBlock();
            ops::makeParagraph(b, st);
            c.endEditBlock();
            return true;
        }
        if (ops::quoteLevel(b) > 0) {
            c.beginEditBlock();
            ops::setQuoteLevel(b, ops::quoteLevel(b) - 1);
            c.endEditBlock();
            return true;
        }
        if (!b.previous().isValid() && b.length() <= 1 && b.next().isValid() && !md::tableAt(b.next())) {
            // Backspace on an empty first line pulls the next line up, format and all.
            c.deleteChar();
            return true;
        }
        return false;
    }

    if (key == Qt::Key_Tab && mods == Qt::NoModifier) {
        const auto [f, l] = ops::blockRange(c);
        if (b.textList() && (c.atBlockStart() || f != l || b.length() <= 1 || c.positionInBlock() == 0)) {
            ops::changeListIndent(c, +1);
            return true;
        }
        if (ops::isCodeBlock(b)) {
            c.insertText(m_cfg.useSpaces ? QString(m_cfg.tabWidth, u' ') : QStringLiteral("\t"));
            return true;
        }
        if (b.textList()) {
            ops::changeListIndent(c, +1);
            return true;
        }
        return false;
    }
    if (key == Qt::Key_Backtab) {
        if (b.textList())
            ops::changeListIndent(c, -1);
        return true;
    }
    return false;
}

void RichEditor::keyPressEvent(QKeyEvent *e)
{
    if (multiCursorKey(e))
        return;
    if (edgeArrow(e))
        return;
    if (isReadOnly()) {
        QTextEdit::keyPressEvent(e);
        return;
    }
    if (handleSpecialKey(e))
        return;
    if (isTyping(e)) {
        if (selectionIsWholeDocument())
            clearWholeDocument();
        stripLinkFromTypingFormat();
        const QChar ch = e->text().back();
        QTextCursor c = textCursor();
        if (typingStartsGroup(ch)) {
            c.beginEditBlock();
            QTextEdit::keyPressEvent(e);
            c.endEditBlock();
        } else {
            QTextEdit::keyPressEvent(e);
        }
        if (ch == u' ') {
            const QTextCursor now = textCursor();
            if (m_cfg.autoLinks)
                ops::autoLink(now, now.position() - 1);
            if (m_cfg.autoFormat && !inTable())
                ops::autoBlock(textCursor(), m_cfg.style);
        } else if (ch == u'-' && m_cfg.autoFormat && !inTable()) {
            QTextCursor now = textCursor();
            if (ops::autoDashRule(now, m_cfg.style)) {
                now = textCursor();
                now.movePosition(QTextCursor::NextBlock);
                setTextCursor(now);
            }
        } else if (m_cfg.autoFormat && (ch == u']' || ch == u'$')) {
            markRawSpan();
        } else if (m_cfg.autoFormat && QStringView(u"*_~`)").contains(ch)) {
            QTextCharFormat outside;
            if (ops::autoInline(textCursor(), ch, m_cfg.style, &outside)) {
                stripAnchor(outside);
                setCurrentCharFormat(outside);
            }
        }
        // A quote that turns out to be Arabic or Hebrew moves its margin to the right.
        const QTextBlock b = textCursor().block();
        if (const int q = ops::quoteLevel(b); q > 0 && !ops::isCodeBlock(b) && ops::quoteFromRight(b) != b.text().isRightToLeft()) {
            QTextCursor j = textCursor();
            j.joinPreviousEditBlock();
            ops::setQuoteLevel(b, q);
            j.endEditBlock();
        }
        return;
    }
    m_lastWasBoundary = true;
    QTextEdit::keyPressEvent(e);
}

bool RichEditor::rawSpanAt(const QPoint &pos, md::RawKind *kind, QString *span, int *start) const
{
    const QTextCursor c = cursorForPosition(pos);
    const QTextBlock b = c.block();
    if (!b.isValid() || b.blockFormat().boolProperty(md::CodeBlockProp))
        return false;
    // Only when the pointer is really over the text, not past the line's end.
    const QRect r = QTextEdit::cursorRect(c);
    if (pos.y() < r.top() - 2 || pos.y() > r.bottom() + 2)
        return false;
    const QString text = b.text();
    const int at = c.positionInBlock();
    for (int s = qMax(0, at - 400); s <= at && s < text.size(); ++s) {
        const int len = md::rawSpanAt(text, s, kind);
        if (len > 0 && at >= s && at <= s + len && (at > s || s + len > at)) {
            if (at == s + len && at == text.size() && pos.x() > r.right() + 4)
                return false;
            *span = text.mid(s, len);
            *start = s;
            return true;
        }
        if (len > 0)
            s += len - 1;
    }
    return false;
}

// "[[note]]", "[^1]" or "$x$" just closed: it is shown as such and written as
// it is.
void RichEditor::markRawSpan()
{
    const QTextCursor c = textCursor();
    const QTextBlock b = c.block();
    if (b.blockFormat().boolProperty(md::CodeBlockProp) || md::isCodeFormat(c.charFormat()))
        return;
    const QString text = b.text();
    const int end = c.positionInBlock();
    for (int s = qMax(0, end - 400); s < end; ++s) {
        md::RawKind kind;
        if (md::rawSpanAt(text, s, &kind) != end - s)
            continue;
        QTextCursor sel(b);
        sel.setPosition(b.position() + s);
        sel.setPosition(b.position() + end, QTextCursor::KeepAnchor);
        const QTextCharFormat f = md::runFormat({text.mid(s, end - s), md::Raw, {}}, QTextCharFormat(), m_cfg.style);
        sel.joinPreviousEditBlock();
        sel.mergeCharFormat(f);
        sel.endEditBlock();
        return;
    }
}

// From a footnote to what it says, and from there back to the text.
void RichEditor::followFootnote(const QString &span, bool fromDefinition)
{
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
        const QString t = b.text();
        int at = int(t.indexOf(span));
        while (at >= 0) {
            const bool definition = t.left(at).trimmed().isEmpty() && t.mid(at + span.size()).startsWith(u':');
            if (definition != fromDefinition) {
                QTextCursor c(b);
                c.setPosition(b.position() + at + (definition ? int(span.size()) + 1 : 0));
                setTextCursor(c);
                centerOnCursor();
                return;
            }
            at = int(t.indexOf(span, at + 1));
        }
    }
}

bool RichEditor::checkboxAt(const QPoint &pos, QTextBlock *out) const
{
    const QTextCursor c = cursorForPosition(pos);
    const QTextBlock b = c.block();
    if (!b.textList() || b.blockFormat().marker() == QTextBlockFormat::MarkerType::NoMarker)
        return false;
    const QRect r = QTextEdit::cursorRect(QTextCursor(b));
    if (pos.y() < r.top() - 2 || pos.y() > r.bottom() + 2)
        return false;
    if (pos.x() >= r.left() || pos.x() < r.left() - (r.height() * 2 + 8))
        return false;
    *out = b;
    return true;
}

void RichEditor::mousePressEvent(QMouseEvent *e)
{
    if (multiCursorMouse(e))
        return;
    const QPoint pos = e->position().toPoint();
    if (e->button() == Qt::LeftButton && codeHeaderClick(pos, true)) {
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton) {
        QTextBlock b;
        if (!isReadOnly() && checkboxAt(pos, &b)) {
            QTextCursor tc(b);
            QTextBlockFormat bf = b.blockFormat();
            bf.setMarker(bf.marker() == QTextBlockFormat::MarkerType::Checked ? QTextBlockFormat::MarkerType::Unchecked
                                                                             : QTextBlockFormat::MarkerType::Checked);
            tc.beginEditBlock();
            tc.setBlockFormat(bf);
            tc.endEditBlock();
            e->accept();
            return;
        }
        if (e->modifiers() & Qt::ControlModifier) {
            const QString a = anchorAt(pos);
            if (!a.isEmpty()) {
                QDesktopServices::openUrl(QUrl::fromUserInput(a));
                e->accept();
                return;
            }
            md::RawKind kind;
            QString span;
            int start;
            if (rawSpanAt(pos, &kind, &span, &start) && kind != md::RawKind::Math) {
                if (kind == md::RawKind::WikiLink) {
                    const int open = int(span.indexOf(QStringLiteral("[[")));
                    Q_EMIT m_hub.noteLinkActivated(span.mid(open + 2, span.size() - open - 4));
                } else {
                    const QTextBlock b = cursorForPosition(pos).block();
                    const bool definition = start == 0 && b.text().mid(span.size()).startsWith(u':');
                    followFootnote(span.mid(span.indexOf(u'[')), definition);
                }
                e->accept();
                return;
            }
        }
    }
    QTextEdit::mousePressEvent(e);
    if (e->button() == Qt::LeftButton && !(e->modifiers() & Qt::ShiftModifier))
        trimLineSelection();
}

void RichEditor::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && codeHeaderClick(e->position().toPoint(), false)) {
        e->accept();
        return;
    }
    QTextEdit::mouseDoubleClickEvent(e);
    trimLineSelection();
}

bool RichEditor::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::Leave && (m_hoverCode >= 0 || m_hoverButton)) {
        m_hoverCode = -1;
        m_hoverButton = 0;
        viewport()->update();
    }
    return QTextEdit::viewportEvent(e);
}

void RichEditor::mouseMoveEvent(QMouseEvent *e)
{
    if (multiCursorMouse(e))
        return;
    const QPoint pos = e->position().toPoint();
    if (e->buttons() == Qt::NoButton) {
        updateCodeHover(pos);
        if (m_hoverButton) {
            viewport()->setCursor(Qt::PointingHandCursor);
            QToolTip::showText(e->globalPosition().toPoint(),
                               m_hoverButton == 1 ? T("Language of this code block: sets the colours of its syntax")
                                                  : T("Copy code"),
                               viewport());
            m_tipShown = true;
            QTextEdit::mouseMoveEvent(e);
            return;
        }
    }
    if (e->buttons() == Qt::NoButton) {
        QTextBlock b;
        const QString a = anchorAt(pos);
        md::RawKind kind = md::RawKind::None;
        QString span;
        int start = 0;
        const bool noteLink = a.isEmpty() && rawSpanAt(pos, &kind, &span, &start) && kind != md::RawKind::Math;
        const bool hand = checkboxAt(pos, &b) || ((!a.isEmpty() || noteLink) && (e->modifiers() & Qt::ControlModifier));
        viewport()->setCursor(hand ? Qt::PointingHandCursor : Qt::IBeamCursor);
        if (!a.isEmpty()) {
            QToolTip::showText(e->globalPosition().toPoint(), a + u'\n' + m_cfg.linkHint, viewport());
            m_tipShown = true;
        } else if (noteLink) {
            QToolTip::showText(e->globalPosition().toPoint(),
                               (kind == md::RawKind::WikiLink ? T("Link to another note") : T("Footnote")) + u'\n' + m_cfg.linkHint,
                               viewport());
            m_tipShown = true;
        } else if (m_tipShown) {
            QToolTip::hideText();
            m_tipShown = false;
        }
    }
    QTextEdit::mouseMoveEvent(e);
}

void RichEditor::wheelEvent(QWheelEvent *e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        wheelZoom(e->angleDelta().y());
        e->accept();
        return;
    }
    QTextEdit::wheelEvent(e);
}

void RichEditor::paintEvent(QPaintEvent *e)
{
    {
        QPainter p(viewport());
        paintBlockDecorations(p, true);
    }
    QTextEdit::paintEvent(e);
    QPainter p(viewport());
    paintBlockDecorations(p, false);
    paintCodeHeaders(p);
    paintExtraCursors(p);
}

void RichEditor::mouseReleaseEvent(QMouseEvent *e)
{
    if (multiCursorMouse(e))
        return;
    QTextEdit::mouseReleaseEvent(e);
}

// Code blocks get one rounded box per group and quotes one continuous bar, so
// neither breaks between lines the way per-block backgrounds do.
void RichEditor::paintBlockDecorations(QPainter &p, bool background)
{
    const int dx = horizontalScrollBar()->value();
    const int dy = verticalScrollBar()->value();
    QAbstractTextDocumentLayout *lay = document()->documentLayout();
    const qreal margin = document()->documentMargin();
    const int vh = viewport()->height();
    QTextBlock first = cursorForPosition(QPoint(0, 0)).block();
    // Step back to the start of a group that begins above the viewport.
    for (int i = 0; i < 2000 && first.previous().isValid()
                    && (ops::isCodeBlock(first.previous()) || ops::quoteLevel(first.previous()) > 0); ++i)
        first = first.previous();
    p.setRenderHint(QPainter::Antialiasing);

    if (background) {
        m_codeBoxes.clear();
        for (QTextBlock b = first; b.isValid();) {
            const QRectF br = lay->blockBoundingRect(b);
            const bool cell = md::tableAt(b); // its rect is relative to the cell
            if (br.top() - dy > vh && !cell)
                break;
            if (!ops::isCodeBlock(b)) {
                if (m_cfg.inlineCode.isValid() && (br.bottom() - dy >= 0 || cell))
                    paintInlineCode(p, b, QPointF(-dx, -dy));
                b = b.next();
                continue;
            }
            const QTextBlock start = b;
            const QTextBlock last = ops::codeGroupEnd(b);
            const QRectF r0 = lay->blockBoundingRect(start), r1 = lay->blockBoundingRect(last);
            const qreal left = margin + 18 * ops::quoteLevel(start) - dx;
            // Without wrapping the box spans the longest line, not just the view.
            const qreal right = qMax<qreal>(viewport()->width(), document()->size().width() - dx) - margin;
            const QRectF box(left, r0.top() - 4 - dy, right - left, r1.bottom() - r0.top() + 8);
            if (box.top() > vh)
                break;
            if (m_cfg.codeBackground.isValid()) {
                p.setPen(QPen(m_cfg.codeBorder, 1));
                p.setBrush(m_cfg.codeBackground);
                p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
            }
            m_codeBoxes.append({start.blockNumber(), last.blockNumber(), box});
            b = last.next();
        }
        return;
    }

    if (!m_cfg.quoteBar.isValid())
        return;
    p.setPen(Qt::NoPen);
    p.setBrush(m_cfg.quoteBar);
    for (int level = 1; level <= 6; ++level) {
        bool any = false;
        for (QTextBlock b = first; b.isValid();) {
            if (ops::quoteLevel(b) < level) {
                if (lay->blockBoundingRect(b).top() - dy > vh)
                    break;
                b = b.next();
                continue;
            }
            any = true;
            QTextBlock last = b;
            while (last.next().isValid() && ops::quoteLevel(last.next()) >= level)
                last = last.next();
            // A bar per run of blocks on the same side: right-to-left quotes
            // have theirs on the right.
            const bool fromRight = ops::quoteFromRight(b);
            for (QTextBlock x = b; x != last; x = x.next())
                if (ops::quoteFromRight(x.next()) != fromRight) {
                    last = x;
                    break;
                }
            const qreal top = lay->blockBoundingRect(b).top() - dy;
            const qreal bottom = lay->blockBoundingRect(last).bottom() - dy;
            if (top > vh)
                break;
            const qreal right = qMax<qreal>(viewport()->width(), document()->size().width()) - dx - margin;
            const qreal x = fromRight ? right - (level - 1) * 18 - 6 : margin + (level - 1) * 18 + 3 - dx;
            p.drawRoundedRect(QRectF(x, top + 2, 3, bottom - top - 4), 1.5, 1.5);
            b = last.next();
        }
        if (!any)
            break;
    }
}

// Inline code gets a rounded background instead of the square one a char
// format would paint. Adjacent code fragments (bold code...) share one box.
void RichEditor::paintInlineCode(QPainter &p, const QTextBlock &b, const QPointF &offset)
{
    QTextLayout *tl = b.layout();
    if (!tl || tl->lineCount() == 0)
        return;
    const QFont base = document()->defaultFont();
    QPointF origin = tl->position() + offset;
    if (md::tableAt(b)) {
        // Inside a table the layout position is relative to the cell.
        const QTextLine first = tl->lineAt(0);
        const QRect r = QTextEdit::cursorRect(QTextCursor(b));
        origin = QPointF(r.left() - first.cursorToX(0), r.top() - first.y());
    }
    int from = -1, to = -1;
    QFont font;
    auto flush = [&] {
        if (from < 0)
            return;
        const QFontMetricsF fm(font);
        for (int i = 0; i < tl->lineCount(); ++i) {
            const QTextLine line = tl->lineAt(i);
            const int s = qMax(from, line.textStart()), e = qMin(to, line.textStart() + line.textLength());
            if (s >= e)
                continue;
            qreal x1 = line.cursorToX(s), x2 = line.cursorToX(e);
            if (x2 < x1)
                std::swap(x1, x2);
            const qreal baseline = origin.y() + line.y() + line.ascent();
            p.drawRoundedRect(QRectF(origin.x() + x1 - 2.5, baseline - fm.ascent() - 1, x2 - x1 + 5, fm.ascent() + fm.descent() + 2), 4, 4);
        }
        from = -1;
    };
    p.setPen(Qt::NoPen);
    p.setBrush(m_cfg.inlineCode);
    for (auto it = b.begin(); !it.atEnd(); ++it) {
        const QTextFragment fr = it.fragment();
        const QTextCharFormat f = fr.charFormat();
        const int s = fr.position() - b.position(), e = s + fr.length();
        if (!f.boolProperty(md::InlineCodeProp)) {
            flush();
        } else if (from >= 0 && s == to) {
            to = e;
        } else {
            flush();
            from = s;
            to = e;
            font = f.font().resolve(base);
        }
    }
    flush();
}

// The language name sits in the top right corner of every code block that
// has one. Under the mouse or the caret it becomes a small toolbar: a
// language picker and a copy button.
void RichEditor::paintCodeHeaders(QPainter &p)
{
    m_headers.clear();
    if (m_codeBoxes.isEmpty())
        return;
    const QTextBlock caret = textCursor().block();
    m_caretCode = ops::isCodeBlock(caret) ? ops::codeGroupStart(caret).blockNumber() : -1;
    QFont f = font();
    f.setPointSizeF(qMax(7.0, f.pointSizeF() * 0.82));
    const QFontMetricsF fm(f);
    p.setFont(f);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal h = qMax<qreal>(22, fm.height() + 8);
    const qreal viewRight = viewport()->width() - document()->documentMargin();
    for (const CodeBox &cb : std::as_const(m_codeBoxes)) {
        const qreal boxRight = qMin(cb.box.right(), viewRight); // stays in view when scrolled sideways
        const QTextBlock start = document()->findBlockByNumber(cb.first);
        const QString fence = start.blockFormat().stringProperty(md::CodeLangProp);
        const bool active = cb.first == m_hoverCode || cb.first == m_caretCode;
        const QString label = fence.isEmpty() ? T("Plain text") : syntax::displayName(fence);
        const qreal top = cb.box.top() + qMax<qreal>(1, qMin<qreal>(5, (cb.box.height() - h) / 2));
        if (!active) {
            if (fence.isEmpty())
                continue;
            const qreal w = fm.horizontalAdvance(label);
            const QRectF r(boxRight - 12 - w, top, w, h);
            // Out of the way of a first line that runs under it.
            QTextCursor end(start);
            end.movePosition(QTextCursor::EndOfLine);
            if (QTextEdit::cursorRect(end).left() + 10 > r.left())
                continue;
            p.setPen(m_cfg.muted);
            p.drawText(r, Qt::AlignVCenter | Qt::AlignRight, label);
            continue;
        }

        const qreal langW = fm.horizontalAdvance(label) + 30, copyW = h + 4;
        const QRectF pill(boxRight - 6 - langW - copyW, top, langW + copyW, h);
        const QRectF langR(pill.left(), top, langW, h), copyR(langR.right(), top, copyW, h);
        QColor fill = m_cfg.text;
        fill.setAlphaF(0.045);
        p.setPen(QPen(m_cfg.codeBorder, 1));
        p.setBrush(m_cfg.codeBackground);
        p.drawRoundedRect(pill.adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
        p.setBrush(fill);
        p.drawRoundedRect(pill.adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
        if (cb.first == m_hoverCode && m_hoverButton) {
            p.setPen(Qt::NoPen);
            p.setBrush(m_cfg.codeBorder);
            p.drawRoundedRect((m_hoverButton == 1 ? langR : copyR).adjusted(2, 2, -2, -2), 4, 4);
        }
        p.setPen(QPen(m_cfg.codeBorder, 1));
        p.drawLine(QPointF(langR.right(), top + 5), QPointF(langR.right(), top + h - 5));

        p.setPen(m_cfg.text);
        p.drawText(langR.adjusted(9, 0, -21, 0), Qt::AlignVCenter | Qt::AlignLeft, label);
        const QPointF ch(langR.right() - 13, top + h / 2);
        QPen line(m_cfg.muted, 1.4);
        line.setCapStyle(Qt::RoundCap);
        line.setJoinStyle(Qt::RoundJoin);
        p.setPen(line);
        p.setBrush(Qt::NoBrush);
        const QPointF chevron[] = {ch + QPointF(-3.5, -1.5), ch + QPointF(0, 2), ch + QPointF(3.5, -1.5)};
        p.drawPolyline(chevron, 3);

        const QPointF c = copyR.center();
        if (cb.first == m_copiedCode) {
            const QPointF check[] = {c + QPointF(-4.5, 0), c + QPointF(-1.5, 3), c + QPointF(4.5, -3.5)};
            p.drawPolyline(check, 3);
        } else {
            p.drawRoundedRect(QRectF(c.x() - 2, c.y() - 5.5, 7.5, 8.5), 1.5, 1.5);
            p.setBrush(m_cfg.codeBackground);
            p.drawRoundedRect(QRectF(c.x() - 5.5, c.y() - 2.5, 7.5, 8.5), 1.5, 1.5);
        }
        m_headers.append({cb.first, cb.last, langR, copyR});
    }
}

void RichEditor::updateCodeHover(const QPoint &pos)
{
    int code = -1, button = 0;
    for (const CodeBox &cb : std::as_const(m_codeBoxes))
        if (cb.box.contains(pos))
            code = cb.first;
    for (const CodeHeader &h : std::as_const(m_headers)) {
        if (h.lang.contains(pos))
            code = h.first, button = 1;
        else if (h.copy.contains(pos))
            code = h.first, button = 2;
    }
    if (code != m_hoverCode || button != m_hoverButton) {
        m_hoverCode = code;
        m_hoverButton = button;
        viewport()->update();
    }
}

bool RichEditor::codeHeaderClick(const QPoint &pos, bool act)
{
    for (const CodeHeader &h : std::as_const(m_headers)) {
        if (h.lang.contains(pos)) {
            if (act)
                chooseCodeLanguage(h.first, viewport()->mapToGlobal(h.lang.bottomLeft().toPoint() + QPoint(0, 2)));
            return true;
        }
        if (h.copy.contains(pos)) {
            if (act)
                copyCodeGroup(h.first, h.last);
            return true;
        }
    }
    return false;
}

void RichEditor::chooseCodeLanguage(int firstBlock, const QPoint &globalPos)
{
    if (isReadOnly())
        return;
    const QString current = document()->findBlockByNumber(firstBlock).blockFormat().stringProperty(md::CodeLangProp);
    const int known = syntax::findLanguage(current);
    QMenu menu(this);
    auto add = [&menu](const QString &text, const QString &id, bool checked) {
        QAction *a = menu.addAction(text);
        a->setCheckable(true);
        a->setChecked(checked);
        a->setData(id);
    };
    add(T("Plain text"), QString(), current.isEmpty());
    if (known < 0 && !current.isEmpty())
        add(current, current, true); // a fence name Inkling does not know
    menu.addSeparator();
    for (int i = 0; i < syntax::languageCount(); ++i)
        add(syntax::languageName(i), syntax::languageId(i), i == known);
    QAction *chosen = menu.exec(globalPos);
    const QTextBlock start = document()->findBlockByNumber(firstBlock);
    if (!chosen || !ops::isCodeBlock(start))
        return;
    QString lang = chosen->data().toString();
    if (known >= 0 && syntax::findLanguage(lang) == known)
        lang = current; // keep "py" when Python is picked again
    ops::setCodeLanguage(start, lang);
}

void RichEditor::copyCodeGroup(int firstBlock, int lastBlock)
{
    QStringList lines;
    for (QTextBlock b = document()->findBlockByNumber(firstBlock); b.isValid() && b.blockNumber() <= lastBlock; b = b.next()) {
        QString t = b.text();
        t.remove(QChar::ObjectReplacementCharacter);
        t.replace(QChar::LineSeparator, u'\n');
        lines << t;
    }
    QGuiApplication::clipboard()->setText(lines.join(u'\n'));
    m_copiedCode = firstBlock;
    viewport()->update();
    QToolTip::showText(QCursor::pos(), T("Copied"), viewport());
    QTimer::singleShot(1400, this, [this] {
        m_copiedCode = -1;
        viewport()->update();
    });
}

void RichEditor::setSideMargins(int side)
{
    if (viewportMargins().left() == side)
        return;
    setViewportMargins(side, 0, side, 0);
    refreshWrapWidth();
}

void RichEditor::showEvent(QShowEvent *e)
{
    QTextEdit::showEvent(e);
    refreshWrapWidth();
}

void RichEditor::resizeEvent(QResizeEvent *e)
{
    QTextEdit::resizeEvent(e);
    updateMargins();
}

void RichEditor::focusInEvent(QFocusEvent *e)
{
    QTextEdit::focusInEvent(e);
    Q_EMIT m_hub.focused();
}

bool RichEditor::event(QEvent *e)
{
    if (e->type() == QEvent::ShortcutOverride && cursorCount() > 1 && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
        e->accept(); // Escape first drops the extra cursors
        return true;
    }
    if (e->type() == QEvent::ShortcutOverride && isReserved(static_cast<QKeyEvent *>(e))) {
        e->ignore();
        return false;
    }
    if (forwardMarginMouse(e))
        return true;
    return QTextEdit::event(e);
}

void RichEditor::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu *m = createStandardContextMenu(e->pos());
    addSpellActions(m, e->pos());

    const QString anchor = anchorAt(e->pos());
    if (!anchor.isEmpty()) {
        const QTextCursor at = cursorForPosition(e->pos());
        QAction *first = m->actions().value(0);
        auto *open = new QAction(T("Open link"), m);
        connect(open, &QAction::triggered, this, [anchor] { QDesktopServices::openUrl(QUrl::fromUserInput(anchor)); });
        auto *edit = new QAction(T("Edit link…"), m);
        connect(edit, &QAction::triggered, this, [this, at] {
            setTextCursor(at);
            Q_EMIT m_hub.editLinkRequested();
        });
        auto *rm = new QAction(T("Remove link"), m);
        const int pos = at.position();
        connect(rm, &QAction::triggered, this, [this, pos] { ops::removeLink(document(), pos); });
        auto *sep = new QAction(m);
        sep->setSeparator(true);
        m->insertActions(first, {open, edit, rm, sep});
    }
    const int hit = document()->documentLayout()->hitTest(e->pos() + QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value()), Qt::ExactHit);
    if (hit >= 0) {
        QTextCursor ic(document());
        ic.setPosition(hit + 1);
        if (ic.charFormat().isImageFormat()) {
            const QUrl url = images::resolve(ic.charFormat().toImageFormat().name(), images::folderOf(document()));
            QAction *first = m->actions().value(0);
            auto *open = new QAction(T("Open image"), m);
            open->setEnabled(url.isValid());
            connect(open, &QAction::triggered, this, [url] { QDesktopServices::openUrl(url); });
            m->insertAction(first, open);
            m->insertSeparator(first);
        }
    }
    if (QTextTable *table = cursorForPosition(e->pos()).currentTable()) {
        if (table != textCursor().currentTable() || !textCursor().hasSelection())
            setTextCursor(cursorForPosition(e->pos()));
        QMenu *tm = new QMenu(T("Table"), m);
        tm->addAction(T("Insert row above"), this, [this] { tableInsertRow(false); })
            ->setEnabled(table->cellAt(textCursor()).row() > 0);
        tm->addAction(T("Insert row below"), this, [this] { tableInsertRow(true); });
        tm->addAction(T("Insert column left"), this, [this] { tableInsertColumn(false); });
        tm->addAction(T("Insert column right"), this, [this] { tableInsertColumn(true); });
        tm->addSeparator();
        tm->addAction(T("Align left"), this, [this] { tableAlignColumn(1); });
        tm->addAction(T("Align centre"), this, [this] { tableAlignColumn(2); });
        tm->addAction(T("Align right"), this, [this] { tableAlignColumn(3); });
        tm->addSeparator();
        tm->addAction(T("Delete row"), this, [this] { tableRemoveRow(); });
        tm->addAction(T("Delete column"), this, [this] { tableRemoveColumn(); });
        tm->addAction(T("Delete table"), this, [this] { tableRemove(); });
        QAction *first = m->actions().value(0);
        m->insertMenu(first, tm);
        m->insertSeparator(first);
    }
    for (QAction *a : m->actions()) {
        if (a->objectName() == u"edit-paste") {
            auto *plain = new QAction(T("Paste as plain text"), m);
            plain->setEnabled(a->isEnabled());
            connect(plain, &QAction::triggered, this, [this] { pastePlain(); });
            const QList<QAction *> all = m->actions();
            const int idx = int(all.indexOf(a));
            m->insertAction(all.value(idx + 1), plain);
            break;
        }
    }
    m->exec(e->globalPos());
    delete m;
}

bool RichEditor::canInsertFromMimeData(const QMimeData *source) const
{
    if (hasLocalFiles(source))
        return onlyImages(source); // other files open as tabs, handled by the window
    if (source->hasImage())
        return true;
    return source->hasFormat(QStringLiteral("text/markdown")) || QTextEdit::canInsertFromMimeData(source);
}

void RichEditor::insertMarkdown(const QString &markdown)
{
    QTextDocument tmp;
    md::load(&tmp, markdown, m_cfg.style);
    QTextCursor c = textCursor();
    const QTextBlock first = tmp.firstBlock();
    const bool ownKind = first.textList() || ops::headingLevel(first) > 0 || ops::quoteLevel(first) > 0
        || ops::isCodeBlock(first) || ops::isRule(first);
    if (!c.hasSelection() && c.block().length() <= 1 && ownKind) {
        // On an empty line the pasted text keeps its own kind of line (a
        // numbered list on an empty bullet stays numbered): it goes in below
        // and the empty line is removed.
        const int at = c.block().position();
        md::load(&tmp, QString(u'\n' + markdown), m_cfg.style);
        c.insertFragment(QTextDocumentFragment(&tmp));
        QTextCursor r(document());
        r.setPosition(at);
        r.deleteChar();
    } else {
        c.insertFragment(QTextDocumentFragment(&tmp));
    }
    setTextCursor(c);
    ensureCursorVisible();
}

void RichEditor::insertFromMimeData(const QMimeData *source)
{
    const QString folder = images::folderOf(document());
    if (hasLocalFiles(source) && onlyImages(source)) {
        QStringList files;
        for (const QUrl &u : source->urls())
            files << u.toLocalFile();
        insertImages(files);
        return;
    }
    if (hasLocalFiles(source)) {
        textCursor().insertText(pathsText(source));
        return;
    }
    if (source->hasImage() && !source->hasText()) {
        // A screenshot or a copied picture: stored next to the note.
        QString error;
        const QString ref = images::savePasted(qvariant_cast<QImage>(source->imageData()), folder, &error);
        if (ref.isEmpty()) {
            QToolTip::showText(viewport()->mapToGlobal(cursorRect().bottomLeft()), T("Could not save the pasted image: %1").arg(error), this);
            return;
        }
        QTextCursor c = textCursor();
        insertImageRun(c, ref, QString());
        setTextCursor(c);
        ensureCursorVisible();
        return;
    }
    // Plain text is read as Markdown when it has several lines or lands on an
    // empty one; "- a" pasted inside a sentence stays as typed.
    const QString plain = source->hasText() ? source->text().trimmed() : QString();
    const bool markdown = source->hasFormat(QStringLiteral("text/markdown"))
        || (!m_plainPaste && !source->hasHtml() && looksLikeMarkdown(plain)
            && (plain.contains(u'\n') || textCursor().block().length() <= 1));
    if (m_plainPaste || (!source->hasHtml() && !markdown)) {
        if (source->hasText()) {
            QTextCursor c = textCursor();
            c.beginEditBlock();
            c.insertText(dropTrailingBreak(dropLeadingBreaks(source->text(), c), c));
            c.endEditBlock();
            ensureCursorVisible();
            return;
        }
        QTextEdit::insertFromMimeData(source);
        return;
    }
    QTextCursor c = textCursor();
    c.beginEditBlock();
    if (markdown) {
        const QString text = source->hasFormat(QStringLiteral("text/markdown"))
            ? QString::fromUtf8(source->data(QStringLiteral("text/markdown")))
            : source->text();
        insertMarkdown(dropTrailingBreak(dropLeadingBreaks(text, c), c));
    } else {
        // Foreign HTML is reduced to what Markdown can express, so pasting from
        // a web page never brings fonts, colours or tables along.
        QTextDocument tmp;
        tmp.setHtml(source->html());
        trimDocumentEdges(&tmp);
        QList<md::Block> blocks = md::extract(&tmp);
        dropLocalImages(blocks);
        while (blocks.size() > 1 && blocks.last().kind == md::Block::Paragraph && blocks.last().runs.isEmpty())
            blocks.removeLast();
        while (blocks.size() > 1 && blocks.first().kind == md::Block::Paragraph && blocks.first().runs.isEmpty())
            blocks.removeFirst();
        QTextDocument clean;
        QTextCursor cc(&clean);
        md::build(cc, blocks, m_cfg.style, true);
        textCursor().insertFragment(QTextDocumentFragment(&clean));
    }
    c.endEditBlock();
    ensureCursorVisible();
}

void RichEditor::insertImages(const QStringList &files)
{
    const QString folder = images::folderOf(document());
    QTextCursor c = textCursor();
    c.beginEditBlock();
    for (const QString &file : files)
        insertImageRun(c, images::referenceFor(file, folder), QFileInfo(file).completeBaseName());
    c.endEditBlock();
    setTextCursor(c);
    ensureCursorVisible();
}

QMimeData *RichEditor::createMimeDataFromSelection() const
{
    // A plain QMimeData: Qt's own one generates its own "text/markdown",
    // ending in a blank line, and ignores what is set on it.
    const QTextCursor sel = textCursor();
    auto *m = new QMimeData;
    {
        std::unique_ptr<QMimeData> qt(QTextEdit::createMimeDataFromSelection());
        m->setHtml(qt->html());
    }
    QString text;
    const QTextBlock b = document()->findBlock(sel.selectionStart());
    if (b.contains(sel.selectionEnd()) && (ops::headingLevel(b) > 0 || ops::isCodeBlock(b))) {
        // Part of a heading or code line is just its text, not **bold** or `code`.
        text = sel.selectedText();
    } else {
        QTextDocument tmp;
        QTextCursor(&tmp).insertFragment(sel.selection());
        text = md::save(&tmp);
    }
    m->setText(text);
    m->setData(QStringLiteral("text/markdown"), text.toUtf8());
    return m;
}

// --- formatting commands -------------------------------------------------------

void RichEditor::toggleFlag(int flag)
{
    QTextCursor c = textCursor();
    if (!c.hasSelection()) {
        const QString t = c.block().text();
        const int p = c.positionInBlock();
        const bool inWord = p > 0 && p < t.size() && t[p - 1].isLetterOrNumber() && t[p].isLetterOrNumber();
        if (!inWord) {
            const QTextCharFormat f = currentCharFormat();
            setCurrentCharFormat(ops::withFlag(f, flag, !ops::hasFlag(f, flag), m_cfg.style));
            return;
        }
        c.select(QTextCursor::WordUnderCursor);
    }
    ops::toggleInline(c, flag, m_cfg.style);
}

void RichEditor::setHeadingLevel(int level) { ops::setHeading(textCursor(), level, m_cfg.style); }
void RichEditor::toggleList(int kind) { ops::toggleList(textCursor(), ops::ListKind(kind), m_cfg.style); }
void RichEditor::indentList(int delta) { ops::changeListIndent(textCursor(), delta); }
void RichEditor::toggleQuote() { ops::toggleQuote(textCursor()); }
void RichEditor::toggleCodeBlock() { ops::toggleCodeBlock(textCursor(), m_cfg.style); }

void RichEditor::insertRule()
{
    QTextCursor c = textCursor();
    ops::insertRule(c, m_cfg.style);
    setTextCursor(c);
}

void RichEditor::clearFormatting()
{
    QTextCursor c = textCursor();
    c.beginEditBlock();
    ops::clearBlocks(c, m_cfg.style);
    c.endEditBlock();
    c = textCursor();
    if (!c.hasSelection()) {
        md::Block mb;
        if (const int h = ops::headingLevel(c.block())) {
            mb.kind = md::Block::Heading;
            mb.heading = h;
        }
        setCurrentCharFormat(md::blockCharFormat(mb, m_cfg.style));
        return;
    }
    ops::clearInline(c, m_cfg.style);
}

void RichEditor::applyLink(const QString &text, const QString &href)
{
    QTextCursor c = textCursor();
    int a, z;
    QString old;
    if (!c.hasSelection() && ops::linkRangeAt(document(), c.position(), &a, &z, &old)) {
        c.setPosition(a);
        c.setPosition(z, QTextCursor::KeepAnchor);
    }
    ops::setLink(c, text, href);
    setTextCursor(c);
    QTextCharFormat f = currentCharFormat();
    stripAnchor(f);
    setCurrentCharFormat(f);
}

void RichEditor::removeLinkAtCursor()
{
    ops::removeLink(document(), textCursor().position());
}

// ============================================================================
// PlainEditor

// The column of line numbers left of a plain text view.
class LineNumbers : public QWidget
{
public:
    explicit LineNumbers(PlainEditor *e)
        : QWidget(e)
        , m_editor(e)
    {
        setCursor(Qt::ArrowCursor);
    }

protected:
    void paintEvent(QPaintEvent *e) override { m_editor->paintLineNumbers(e); }

private:
    PlainEditor *m_editor;
};

PlainEditor::PlainEditor(QTextDocument *doc, QWidget *parent)
    : QPlainTextEdit(parent)
{
    setDocument(doc);
    setFrameShape(QFrame::NoFrame);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
    setTabChangesFocus(false);
    setCursor(Qt::IBeamCursor);
    installSlimBars(this);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
        updateCurrentLine();
        if (m_cfg.typewriter && QGuiApplication::mouseButtons() == Qt::NoButton)
            QTimer::singleShot(0, this, [this] { centerCursor(); });
        Q_EMIT m_hub.cursorMoved();
    });
    connect(this, &QPlainTextEdit::selectionChanged, this, [this] { updateCurrentLine(); });
    connect(SpellChecker::instance(), &SpellChecker::dictionariesChanged, this, [this] { refreshSpelling(); });
    m_gutter = new LineNumbers(this);
    m_gutter->hide();
    connect(this, &QPlainTextEdit::blockCountChanged, this, [this] {
        if (m_cfg.lineNumbers && gutterWidth() != m_gutter->width())
            setSideMargins(m_side);
    });
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &r, int dy) {
        if (!m_gutter->isVisible())
            return;
        if (dy)
            m_gutter->scroll(0, dy);
        else
            m_gutter->update(0, r.y(), m_gutter->width(), r.height());
    });
    connect(this, &QPlainTextEdit::cursorPositionChanged, m_gutter, qOverload<>(&QWidget::update));
}

int PlainEditor::gutterWidth() const
{
    if (!m_cfg.lineNumbers)
        return 0;
    int digits = 2;
    for (int n = blockCount(); n >= 100; n /= 10)
        ++digits;
    return fontMetrics().horizontalAdvance(u'9') * digits + 24;
}

void PlainEditor::placeGutter()
{
    const int g = gutterWidth();
    m_gutter->setVisible(g > 0);
    if (g > 0) {
        const QRect vp = viewport()->geometry();
        m_gutter->setGeometry(vp.left() - g, vp.top(), g, vp.height());
    }
}

void PlainEditor::paintLineNumbers(QPaintEvent *e)
{
    QPainter p(m_gutter);
    QFont f = font();
    p.setFont(f);
    const int current = textCursor().blockNumber();
    const int right = m_gutter->width() - 14;
    const QPointF offset = contentOffset();
    for (QTextBlock b = firstVisibleBlock(); b.isValid(); b = b.next()) {
        const QRectF r = blockBoundingGeometry(b).translated(offset);
        if (r.top() > e->rect().bottom())
            break;
        if (!b.isVisible() || r.bottom() < e->rect().top())
            continue;
        const QTextLine line = b.layout()->lineAt(0);
        const qreal h = line.isValid() ? line.height() : fontMetrics().height();
        p.setPen(b.blockNumber() == current ? m_cfg.text : m_cfg.muted);
        p.drawText(QRectF(0, r.top() + (line.isValid() ? line.y() : 0), right, h), Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(b.blockNumber() + 1));
    }
}

void PlainEditor::applyConfigImpl()
{
    setLineWrapMode(m_cfg.wordWrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    setHorizontalScrollBarPolicy(m_cfg.wordWrap ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    colorBars(this, m_cfg.scrollHandle);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    setTabStopDistance(QFontMetricsF(font()).horizontalAdvance(u' ') * m_cfg.tabWidth);
    setCursorWidth(m_cfg.cursorWidth);
    setPlaceholderText(m_cfg.placeholder);
    setCenterOnScroll(m_cfg.typewriter);
}

bool PlainEditor::handleSpecialKey(QKeyEvent *e)
{
    const int key = e->key();
    const auto mods = e->modifiers() & ~Qt::KeypadModifier;
    const QString unit = m_cfg.useSpaces ? QString(m_cfg.tabWidth, u' ') : QStringLiteral("\t");

    if (key == Qt::Key_Backspace && mods == Qt::NoModifier) {
        // Backspace on an empty first line pulls the next line up.
        QTextCursor c = textCursor();
        const QTextBlock b = c.block();
        if (!c.hasSelection() && !b.previous().isValid() && b.length() <= 1 && b.next().isValid()) {
            m_lastWasBoundary = true;
            c.deleteChar();
            return true;
        }
    }
    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && (mods & Qt::ControlModifier) && !(mods & Qt::AltModifier)) {
        // Ctrl+Enter: a plain line break that does not continue the list.
        QTextCursor c = textCursor();
        c.insertText(QStringLiteral("\n"));
        setTextCursor(c);
        ensureCursorVisible();
        return true;
    }
    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && !(mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        m_lastWasBoundary = true;
        QTextCursor c = textCursor();
        c.beginEditBlock();
        if (c.hasSelection())
            c.removeSelectedText();
        const QString line = c.block().text();
        const int col = c.positionInBlock();
        bool only = false;
        int markerEnd = 0;
        const QString cont = m_cfg.smartLists ? ops::plainListContinuation(line, &only, &markerEnd) : QString();
        if (!cont.isEmpty() && col >= markerEnd) {
            if (only && col == line.size()) {
                c.movePosition(QTextCursor::StartOfBlock);
                c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                c.removeSelectedText();
            } else {
                c.insertText(u'\n' + cont);
            }
        } else {
            int k = 0;
            while (k < col && (line[k] == u' ' || line[k] == u'\t'))
                ++k;
            c.insertText(u'\n' + line.left(k));
        }
        c.endEditBlock();
        setTextCursor(c);
        ensureCursorVisible();
        return true;
    }
    if (key == Qt::Key_Tab && mods == Qt::NoModifier) {
        QTextCursor c = textCursor();
        const auto [f, l] = ops::blockRange(c);
        if (f != l) {
            ops::indentLines(c, false, unit);
            setTextCursor(c);
        } else {
            c.insertText(unit);
        }
        return true;
    }
    if (key == Qt::Key_Backtab) {
        QTextCursor c = textCursor();
        ops::indentLines(c, true, unit);
        setTextCursor(c);
        return true;
    }
    return false;
}

void PlainEditor::keyPressEvent(QKeyEvent *e)
{
    if (multiCursorKey(e))
        return;
    if (edgeArrow(e))
        return;
    if (isReadOnly()) {
        QPlainTextEdit::keyPressEvent(e);
        return;
    }
    if (handleSpecialKey(e))
        return;
    if (isTyping(e)) {
        QTextCursor c = textCursor();
        if (typingStartsGroup(e->text().back())) {
            c.beginEditBlock();
            QPlainTextEdit::keyPressEvent(e);
            c.endEditBlock();
        } else {
            QPlainTextEdit::keyPressEvent(e);
        }
        return;
    }
    m_lastWasBoundary = true;
    QPlainTextEdit::keyPressEvent(e);
}

void PlainEditor::setSideMargins(int side)
{
    // Line numbers sit in the left margin when it is wide enough, so a
    // centred column stays centred; otherwise they push the text right.
    m_side = side;
    const int left = qMax(side, gutterWidth());
    if (viewportMargins().left() != left || viewportMargins().right() != side) {
        setViewportMargins(left, 0, side, 0);
        refreshWrapWidth();
    }
    placeGutter();
}

void PlainEditor::showEvent(QShowEvent *e)
{
    QPlainTextEdit::showEvent(e);
    refreshWrapWidth();
}

void PlainEditor::mousePressEvent(QMouseEvent *e)
{
    if (multiCursorMouse(e))
        return;
    QPlainTextEdit::mousePressEvent(e);
    if (e->button() == Qt::LeftButton && !(e->modifiers() & Qt::ShiftModifier))
        trimLineSelection();
}

void PlainEditor::mouseMoveEvent(QMouseEvent *e)
{
    if (multiCursorMouse(e))
        return;
    QPlainTextEdit::mouseMoveEvent(e);
}

void PlainEditor::mouseReleaseEvent(QMouseEvent *e)
{
    if (multiCursorMouse(e))
        return;
    QPlainTextEdit::mouseReleaseEvent(e);
}

void PlainEditor::paintEvent(QPaintEvent *e)
{
    QPlainTextEdit::paintEvent(e);
    QPainter p(viewport());
    paintExtraCursors(p);
}

void PlainEditor::mouseDoubleClickEvent(QMouseEvent *e)
{
    QPlainTextEdit::mouseDoubleClickEvent(e);
    trimLineSelection();
}

void PlainEditor::wheelEvent(QWheelEvent *e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        wheelZoom(e->angleDelta().y());
        e->accept();
        return;
    }
    QPlainTextEdit::wheelEvent(e);
}

void PlainEditor::resizeEvent(QResizeEvent *e)
{
    QPlainTextEdit::resizeEvent(e);
    updateMargins();
}

void PlainEditor::focusInEvent(QFocusEvent *e)
{
    QPlainTextEdit::focusInEvent(e);
    Q_EMIT m_hub.focused();
}

bool PlainEditor::event(QEvent *e)
{
    if (e->type() == QEvent::ShortcutOverride && cursorCount() > 1 && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
        e->accept(); // Escape first drops the extra cursors
        return true;
    }
    if (e->type() == QEvent::ShortcutOverride && isReserved(static_cast<QKeyEvent *>(e))) {
        e->ignore();
        return false;
    }
    if (forwardMarginMouse(e))
        return true;
    return QPlainTextEdit::event(e);
}

void PlainEditor::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu *m = createStandardContextMenu(e->pos());
    addSpellActions(m, e->pos());
    m->exec(e->globalPos());
    delete m;
}

bool PlainEditor::canInsertFromMimeData(const QMimeData *source) const
{
    if (hasLocalFiles(source))
        return false;
    return QPlainTextEdit::canInsertFromMimeData(source);
}

void PlainEditor::insertFromMimeData(const QMimeData *source)
{
    if (hasLocalFiles(source)) {
        textCursor().insertText(pathsText(source));
        return;
    }
    QTextCursor c = textCursor();
    if (!source->hasText() && source->hasHtml()) {
        QTextDocument tmp;
        tmp.setHtml(source->html());
        trimDocumentEdges(&tmp);
        c.insertText(tmp.toPlainText());
        return;
    }
    if (source->hasText()) {
        c.insertText(dropTrailingBreak(source->text(), c));
        ensureCursorVisible();
        return;
    }
    QPlainTextEdit::insertFromMimeData(source);
}
