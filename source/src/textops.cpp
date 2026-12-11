#include "textops.h"

#include <QCollator>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextList>
#include <algorithm>

namespace ops {

namespace {

struct SavedCursor {
    int aBlock, aCol, pBlock, pCol;
};

SavedCursor saveCursor(const QTextCursor &c)
{
    QTextDocument *d = c.document();
    const QTextBlock ab = d->findBlock(c.anchor());
    const QTextBlock pb = d->findBlock(c.position());
    return {ab.blockNumber(), c.anchor() - ab.position(), pb.blockNumber(), c.position() - pb.position()};
}

int positionFor(QTextDocument *d, int blockNo, int col)
{
    QTextBlock b = d->findBlockByNumber(qBound(0, blockNo, d->blockCount() - 1));
    return b.position() + qBound(0, col, b.length() - 1);
}

void restoreCursor(QTextCursor &c, const SavedCursor &s, int delta)
{
    QTextDocument *d = c.document();
    c.setPosition(positionFor(d, s.aBlock + delta, s.aCol));
    c.setPosition(positionFor(d, s.pBlock + delta, s.pCol), QTextCursor::KeepAnchor);
}

QTextBlock blockAt(QTextDocument *d, int n) { return d->findBlockByNumber(n); }

QStringList plainLines(QTextDocument *d, int f, int l)
{
    QStringList out;
    for (QTextBlock b = blockAt(d, f); b.isValid() && b.blockNumber() <= l; b = b.next())
        out << b.text();
    return out;
}

void replacePlainLines(QTextDocument *d, int f, int l, const QStringList &lines)
{
    const QTextBlock fb = blockAt(d, f), lb = blockAt(d, l);
    QTextCursor c(d);
    c.setPosition(fb.position());
    c.setPosition(lb.position() + lb.length() - 1, QTextCursor::KeepAnchor);
    c.insertText(lines.join(u'\n'));
}

void clearHeadingChars(QTextDocument *doc, const QTextBlock &b)
{
    modifyRange(doc, b.position(), b.position() + b.length() - 1, [](QTextCharFormat &f) {
        f.clearProperty(QTextFormat::FontSizeAdjustment);
        // Text marked **bold** inside the heading stays bold.
        if (f.boolProperty(md::BoldProp))
            f.setFontWeight(QFont::Bold);
        else
            f.clearProperty(QTextFormat::FontWeight);
    });
    QTextCursor c(b);
    QTextCharFormat bf = b.charFormat();
    bf.clearProperty(QTextFormat::FontSizeAdjustment);
    bf.clearProperty(QTextFormat::FontWeight);
    c.setBlockCharFormat(bf);
}

void clearCodeChars(QTextDocument *doc, const QTextBlock &b)
{
    auto strip = [](QTextCharFormat &f) {
        f.clearProperty(QTextFormat::FontFamilies);
        f.clearProperty(QTextFormat::FontFixedPitch);
        f.clearProperty(QTextFormat::FontStyleHint);
        f.clearProperty(md::InlineCodeProp);
        f.clearProperty(QTextFormat::BackgroundBrush);
        if (!f.isAnchor())
            f.clearForeground();
    };
    modifyRange(doc, b.position(), b.position() + b.length() - 1, strip);
    QTextCursor c(b);
    QTextCharFormat bf = b.charFormat();
    strip(bf);
    c.setBlockCharFormat(bf);
}

void removeFromList(QTextBlock b)
{
    if (QTextList *l = b.textList()) {
        l->remove(b);
        QTextBlockFormat f = b.blockFormat();
        f.setIndent(0);
        f.clearProperty(QTextFormat::BlockMarker);
        QTextCursor(b).setBlockFormat(f);
    }
}

void setHeadingOnBlock(QTextBlock b, int level, const md::Style &st)
{
    QTextDocument *doc = const_cast<QTextDocument *>(b.document());
    removeFromList(b);
    QTextBlockFormat bf = b.blockFormat();
    bf.setLineHeight(md::lineHeightFor(b, st.lineHeight), QTextBlockFormat::ProportionalHeight);
    if (level > 0) {
        bf.setHeadingLevel(level);
        bf.setTopMargin(md::headingTopMargin(level));
        bf.setBottomMargin(4);
    } else {
        bf.clearProperty(QTextFormat::HeadingLevel);
        bf.clearProperty(QTextFormat::BlockTopMargin);
        bf.clearProperty(QTextFormat::BlockBottomMargin);
    }
    QTextCursor c(b);
    c.setBlockFormat(bf);
    clearHeadingChars(doc, b);
    if (level > 0) {
        const QTextCharFormat hf = md::headingCharFormat(level);
        c.setPosition(b.position());
        c.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
        c.mergeCharFormat(hf);
        c.mergeBlockCharFormat(hf);
    }
}

bool isOrderedList(const QTextList *l) { return l && md::isOrderedStyle(l->format().style()); }

bool blockMatchesKind(const QTextBlock &b, ListKind kind)
{
    const QTextList *l = b.textList();
    if (!l)
        return false;
    const bool task = b.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker;
    switch (kind) {
    case ListKind::Ordered: return isOrderedList(l);
    case ListKind::Task: return !isOrderedList(l) && task;
    case ListKind::Bullet: return !isOrderedList(l) && !task;
    }
    return false;
}

void renumber(QList<md::Block> &blocks)
{
    // After reordering, a group of ordered items keeps its lowest number as start.
    for (int i = 0; i < blocks.size(); ++i) {
        if (blocks[i].kind != md::Block::ListItem || !blocks[i].ordered)
            continue;
        const int level = blocks[i].level;
        int j = i, minNo = blocks[i].number;
        QList<int> idx;
        while (j < blocks.size() && blocks[j].kind == md::Block::ListItem && blocks[j].level >= level) {
            if (blocks[j].level == level) {
                if (!blocks[j].ordered)
                    break;
                minNo = qMin(minNo, blocks[j].number);
                idx << j;
            }
            ++j;
        }
        for (int k = 0; k < idx.size(); ++k)
            blocks[idx[k]].number = minNo + k;
        i = idx.isEmpty() ? i : idx.last();
    }
}

} // namespace

// ============================================================================

bool isCodeBlock(const QTextBlock &b) { return b.blockFormat().boolProperty(md::CodeBlockProp); }
bool isRule(const QTextBlock &b) { return b.blockFormat().hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth); }
int headingLevel(const QTextBlock &b) { return b.blockFormat().headingLevel(); }
int quoteLevel(const QTextBlock &b) { return b.blockFormat().intProperty(QTextFormat::BlockQuoteLevel); }

bool continuesCodeGroup(const QTextBlock &b)
{
    const QTextBlock p = b.previous();
    return p.isValid() && isCodeBlock(b) && isCodeBlock(p) && quoteLevel(p) == quoteLevel(b)
        && b.blockFormat().stringProperty(md::CodeLangProp).isEmpty();
}

QTextBlock codeGroupStart(QTextBlock b)
{
    while (continuesCodeGroup(b))
        b = b.previous();
    return b;
}

QTextBlock codeGroupEnd(QTextBlock b)
{
    while (b.next().isValid() && continuesCodeGroup(b.next()))
        b = b.next();
    return b;
}

void setCodeLanguage(QTextBlock start, const QString &lang)
{
    QTextBlockFormat f = start.blockFormat();
    if (f.stringProperty(md::CodeLangProp) == lang)
        return;
    if (lang.isEmpty())
        f.clearProperty(md::CodeLangProp);
    else
        f.setProperty(md::CodeLangProp, lang);
    QTextCursor c(start);
    c.beginEditBlock();
    c.setBlockFormat(f);
    c.endEditBlock();
}

std::pair<int, int> blockRange(const QTextCursor &c)
{
    QTextDocument *d = c.document();
    const int s = c.selectionStart(), e = c.selectionEnd();
    const QTextBlock fb = d->findBlock(s);
    QTextBlock lb = d->findBlock(e);
    if (c.hasSelection() && e == lb.position() && lb != fb)
        lb = lb.previous();
    return {fb.blockNumber(), lb.blockNumber()};
}

void makeParagraph(QTextBlock block, const md::Style &st)
{
    QTextDocument *doc = const_cast<QTextDocument *>(block.document());
    const bool wasCode = isCodeBlock(block);
    removeFromList(block);
    QTextBlockFormat f;
    f.setLineHeight(md::lineHeightFor(block, st.lineHeight), QTextBlockFormat::ProportionalHeight);
    const int q = quoteLevel(block);
    if (q > 0) {
        f.setProperty(QTextFormat::BlockQuoteLevel, q);
        f.setLeftMargin(18 * q);
    }
    QTextCursor(block).setBlockFormat(f);
    clearHeadingChars(doc, block);
    if (wasCode)
        clearCodeChars(doc, block);
}

bool quoteFromRight(const QTextBlock &b)
{
    const QTextBlockFormat f = b.blockFormat();
    return quoteLevel(b) > 0 && !isCodeBlock(b) && f.rightMargin() > 0 && f.leftMargin() == 0;
}

void setQuoteLevel(QTextBlock block, int level)
{
    QTextBlockFormat f = block.blockFormat();
    const bool rtl = !isCodeBlock(block) && block.text().isRightToLeft();
    if (!isCodeBlock(block)) // a right-to-left quote's margin is on the right
        f.clearProperty(QTextFormat::BlockRightMargin);
    if (level > 0) {
        f.setProperty(QTextFormat::BlockQuoteLevel, level);
        if (rtl) {
            f.clearProperty(QTextFormat::BlockLeftMargin);
            f.setRightMargin(18 * level);
        } else {
            f.setLeftMargin(18 * level);
        }
    } else {
        f.clearProperty(QTextFormat::BlockQuoteLevel);
        f.clearProperty(QTextFormat::BlockLeftMargin);
    }
    QTextCursor(block).setBlockFormat(f);
}

void convertToList(QTextBlock block, ListKind kind, int number)
{
    const bool ordered = kind == ListKind::Ordered;
    const int level = block.textList() ? qMax(1, block.textList()->format().indent()) : 1;
    QTextBlockFormat bf = block.blockFormat();
    bf.setIndent(0);
    if (kind == ListKind::Task)
        bf.setMarker(QTextBlockFormat::MarkerType::Unchecked);
    else
        bf.clearProperty(QTextFormat::BlockMarker);
    QTextCursor c(block);
    c.setBlockFormat(bf);
    QTextList *target = md::adjacentList(block.previous(), level, ordered, false);
    if (!target)
        target = md::adjacentList(block.next(), level, ordered, true);
    if (target) {
        target->add(block);
    } else {
        QTextListFormat lf;
        lf.setStyle(QTextListFormat::Style(ordered ? int(QTextListFormat::ListDecimal) : md::bulletStyleForLevel(level)));
        lf.setIndent(level);
        if (ordered && number > 1)
            md::setListStart(lf, number);
        c.createList(lf);
    }
}

void setHeading(const QTextCursor &c, int level, const md::Style &st)
{
    QTextDocument *doc = c.document();
    const auto [f, l] = blockRange(c);
    bool allSame = true;
    for (int n = f; n <= l; ++n)
        allSame &= headingLevel(blockAt(doc, n)) == level;
    const int target = allSame ? 0 : level;
    QTextCursor e(doc);
    e.beginEditBlock();
    for (int n = f; n <= l; ++n) {
        QTextBlock b = blockAt(doc, n);
        if (isRule(b))
            continue;
        if (isCodeBlock(b))
            makeParagraph(b, st);
        setHeadingOnBlock(b, target, st);
    }
    e.endEditBlock();
}

void toggleList(const QTextCursor &c, ListKind kind, const md::Style &st)
{
    QTextDocument *doc = c.document();
    const auto [f, l] = blockRange(c);
    // Like word processors: if the line the selection starts on already has
    // this kind of list, the command turns it off everywhere it applies.
    const bool off = blockMatchesKind(blockAt(doc, f), kind);
    QTextCursor e(doc);
    e.beginEditBlock();
    for (int n = f; n <= l; ++n) {
        QTextBlock b = blockAt(doc, n);
        if (isRule(b))
            continue;
        if (off) {
            if (blockMatchesKind(b, kind))
                removeFromList(b);
            continue;
        }
        if (blockMatchesKind(b, kind))
            continue;
        if (isCodeBlock(b) || headingLevel(b) > 0)
            makeParagraph(b, st);
        if (QTextList *old = b.textList()) {
            // Same list position, different kind: only swap the marker when
            // switching between bullets and tasks.
            if (!isOrderedList(old) && kind != ListKind::Ordered) {
                QTextBlockFormat bf = b.blockFormat();
                if (kind == ListKind::Task)
                    bf.setMarker(QTextBlockFormat::MarkerType::Unchecked);
                else
                    bf.clearProperty(QTextFormat::BlockMarker);
                QTextCursor(b).setBlockFormat(bf);
                continue;
            }
            removeFromList(b);
        }
        convertToList(b, kind, 1);
    }
    e.endEditBlock();
}

void changeListIndent(const QTextCursor &c, int delta)
{
    QTextDocument *doc = c.document();
    const auto [f, l] = blockRange(c);
    QTextCursor e(doc);
    e.beginEditBlock();
    for (int n = f; n <= l; ++n) {
        QTextBlock b = blockAt(doc, n);
        QTextList *L = b.textList();
        if (!L)
            continue;
        const int level = qMax(1, L->format().indent());
        const int nl = level + delta;
        const bool ordered = isOrderedList(L);
        if (nl < 1) {
            removeFromList(b);
            continue;
        }
        if (nl > 8)
            continue;
        QTextList *T = md::adjacentList(b.previous(), nl, ordered, false);
        if (!T)
            T = md::adjacentList(b.next(), nl, ordered, true);
        if (T) {
            T->add(b);
        } else {
            QTextListFormat lf;
            lf.setStyle(QTextListFormat::Style(ordered ? int(QTextListFormat::ListDecimal) : md::bulletStyleForLevel(nl)));
            lf.setIndent(nl);
            e.setPosition(b.position());
            e.createList(lf);
        }
    }
    e.endEditBlock();
}

void toggleQuote(const QTextCursor &c)
{
    QTextDocument *doc = c.document();
    const auto [f, l] = blockRange(c);
    const bool off = quoteLevel(blockAt(doc, f)) > 0;
    QTextCursor e(doc);
    e.beginEditBlock();
    for (int n = f; n <= l; ++n)
        setQuoteLevel(blockAt(doc, n), off ? 0 : qMax(1, quoteLevel(blockAt(doc, n))));
    e.endEditBlock();
}

void toggleCodeBlock(const QTextCursor &c, const md::Style &st)
{
    QTextDocument *doc = c.document();
    const auto [f, l] = blockRange(c);
    const bool off = isCodeBlock(blockAt(doc, f));
    QTextCursor e(doc);
    e.beginEditBlock();
    for (int n = f; n <= l; ++n) {
        QTextBlock b = blockAt(doc, n);
        if (off) {
            if (isCodeBlock(b))
                makeParagraph(b, st);
            continue;
        }
        if (isCodeBlock(b) || isRule(b))
            continue;
        const int q = quoteLevel(b);
        removeFromList(b);
        md::Block mb;
        mb.kind = md::Block::CodeLine;
        mb.quote = q;
        QTextCursor bc(b);
        bc.setBlockFormat(md::blockFormat(mb, st));
        const QTextCharFormat cf = md::codeCharFormat(st);
        bc.setBlockCharFormat(cf);
        bc.setPosition(b.position());
        bc.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
        bc.setCharFormat(cf);
    }
    e.endEditBlock();
}

void insertRule(QTextCursor &c, const md::Style &st)
{
    md::Block rule;
    rule.kind = md::Block::Rule;
    md::Block para;
    c.beginEditBlock();
    QTextBlock b = c.block();
    if (b.length() <= 1 && !b.textList() && !isCodeBlock(b) && headingLevel(b) == 0) {
        c.setBlockFormat(md::blockFormat(rule, st));
    } else {
        c.movePosition(QTextCursor::EndOfBlock);
        c.insertBlock(md::blockFormat(rule, st), QTextCharFormat());
    }
    c.insertBlock(md::blockFormat(para, st), QTextCharFormat());
    c.endEditBlock();
}

// --- inline -------------------------------------------------------------------

bool hasFlag(const QTextCharFormat &f, int flag)
{
    switch (flag) {
    case md::Bold: return f.fontWeight() >= QFont::DemiBold;
    case md::Italic: return f.fontItalic();
    case md::Strike: return f.fontStrikeOut();
    case md::Code: return md::isCodeFormat(f);
    }
    return false;
}

QTextCharFormat withFlag(QTextCharFormat f, int flag, bool on, const md::Style &st)
{
    switch (flag) {
    case md::Bold:
        if (on) {
            f.setFontWeight(QFont::Bold);
            f.setProperty(md::BoldProp, true);
        } else {
            f.clearProperty(QTextFormat::FontWeight);
            f.clearProperty(md::BoldProp);
        }
        break;
    case md::Italic:
        f.setFontItalic(on);
        break;
    case md::Strike:
        f.setFontStrikeOut(on);
        break;
    case md::Code:
        if (on) {
            f.merge(md::codeCharFormat(st));
            f.setProperty(md::InlineCodeProp, true);
            f.setForeground(md::codeForeground());
        } else {
            f.clearProperty(QTextFormat::FontFamilies);
            f.clearProperty(QTextFormat::FontFixedPitch);
            f.clearProperty(QTextFormat::FontStyleHint);
            f.clearProperty(md::InlineCodeProp);
            f.clearProperty(QTextFormat::BackgroundBrush);
            f.clearForeground();
        }
        break;
    }
    return f;
}

void modifyRange(QTextDocument *doc, int from, int to, const std::function<void(QTextCharFormat &)> &fn)
{
    struct Piece {
        int s, e;
        QTextCharFormat f;
    };
    QList<Piece> pieces;
    for (QTextBlock b = doc->findBlock(from); b.isValid() && b.position() < to; b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            const int s = qMax(from, fr.position());
            const int e = qMin(to, fr.position() + fr.length());
            if (s < e)
                pieces.append({s, e, fr.charFormat()});
        }
    }
    QTextCursor c(doc);
    for (Piece &p : pieces) {
        fn(p.f);
        c.setPosition(p.s);
        c.setPosition(p.e, QTextCursor::KeepAnchor);
        c.setCharFormat(p.f);
    }
}

bool rangeHasFlag(QTextDocument *doc, int from, int to, int flag)
{
    bool any = false, all = true;
    for (QTextBlock b = doc->findBlock(from); b.isValid() && b.position() < to; b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            if (qMax(from, fr.position()) >= qMin(to, fr.position() + fr.length()))
                continue;
            any = true;
            all &= hasFlag(fr.charFormat(), flag);
        }
    }
    return any && all;
}

void toggleInline(QTextCursor &c, int flag, const md::Style &st)
{
    if (!c.hasSelection())
        return;
    QTextDocument *doc = c.document();
    const int s = c.selectionStart(), e = c.selectionEnd();
    const bool on = !rangeHasFlag(doc, s, e, flag);
    c.beginEditBlock();
    modifyRange(doc, s, e, [&](QTextCharFormat &f) { f = withFlag(f, flag, on, st); });
    c.endEditBlock();
}

void clearInline(QTextCursor &c, const md::Style &st)
{
    if (!c.hasSelection())
        return;
    QTextDocument *doc = c.document();
    const int s = c.selectionStart(), e = c.selectionEnd();
    c.beginEditBlock();
    for (QTextBlock b = doc->findBlock(s); b.isValid() && b.position() < e; b = b.next()) {
        md::Block mb;
        if (const int h = headingLevel(b)) {
            mb.kind = md::Block::Heading;
            mb.heading = h;
        } else if (isCodeBlock(b)) {
            mb.kind = md::Block::CodeLine;
        }
        const QTextCharFormat base = md::blockCharFormat(mb, st);
        modifyRange(doc, qMax(s, b.position()), qMin(e, b.position() + b.length() - 1), [&](QTextCharFormat &f) {
            QTextCharFormat n = base;
            if (f.isAnchor())
                n.merge(md::linkCharFormat(f.anchorHref()));
            f = n;
        });
    }
    c.endEditBlock();
}

bool linkRangeAt(QTextDocument *doc, int pos, int *from, int *to, QString *href)
{
    const QTextBlock b = doc->findBlock(pos);
    QList<QTextFragment> frags;
    for (auto it = b.begin(); !it.atEnd(); ++it)
        frags.append(it.fragment());
    int hit = -1;
    for (int i = 0; i < frags.size(); ++i) {
        const QTextFragment &fr = frags[i];
        if (fr.charFormat().isAnchor() && pos >= fr.position() && pos <= fr.position() + fr.length()) {
            hit = i;
            if (pos < fr.position() + fr.length())
                break;
        }
    }
    if (hit < 0)
        return false;
    const QString h = frags[hit].charFormat().anchorHref();
    int a = hit, z = hit;
    while (a > 0 && frags[a - 1].charFormat().isAnchor() && frags[a - 1].charFormat().anchorHref() == h)
        --a;
    while (z + 1 < frags.size() && frags[z + 1].charFormat().isAnchor() && frags[z + 1].charFormat().anchorHref() == h)
        ++z;
    *from = frags[a].position();
    *to = frags[z].position() + frags[z].length();
    *href = h;
    return true;
}

void setLink(QTextCursor &c, const QString &text, const QString &href)
{
    c.beginEditBlock();
    QTextCharFormat f = c.charFormat();
    if (c.hasSelection()) {
        QTextCursor s(c.document());
        s.setPosition(c.selectionStart() + 1);
        f = s.charFormat();
    }
    f.merge(md::linkCharFormat(href));
    c.insertText(text.isEmpty() ? href : text, f);
    c.endEditBlock();
}

void removeLink(QTextDocument *doc, int pos)
{
    int a, z;
    QString h;
    if (!linkRangeAt(doc, pos, &a, &z, &h))
        return;
    QTextCursor c(doc);
    c.beginEditBlock();
    modifyRange(doc, a, z, [](QTextCharFormat &f) {
        f.setAnchor(false);
        f.clearProperty(QTextFormat::AnchorHref);
        f.clearProperty(QTextFormat::TextUnderlineStyle);
        f.clearProperty(QTextFormat::FontUnderline);
        f.clearForeground();
    });
    c.endEditBlock();
}

// --- auto format ---------------------------------------------------------------

bool autoBlock(QTextCursor c, const md::Style &st)
{
    QTextBlock b = c.block();
    if (isCodeBlock(b) || isRule(b) || headingLevel(b) > 0)
        return false;
    const int col = c.positionInBlock();
    const QString pre = b.text().left(col);
    if (pre.isEmpty() || !pre.endsWith(u' ') || pre.size() > 12)
        return false;

    static const QRegularExpression reHeading(QStringLiteral("^(#{1,6}) $"));
    static const QRegularExpression reBullet(QStringLiteral("^[-*+] $"));
    static const QRegularExpression reOrdered(QStringLiteral("^(\\d{1,9})[.)] $"));
    static const QRegularExpression reTask(QStringLiteral("^(?:[-*+] )?\\[( |x|X)?\\] $"));

    QTextList *list = b.textList();
    int kind = 0, value = 0;
    QRegularExpressionMatch m;
    if (list) {
        // "- " already became a bullet; "[ ] " inside it makes it a task.
        if (isOrderedList(list) || b.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker || col != pre.size())
            return false;
        if ((m = reTask.match(pre)).hasMatch()) {
            kind = 5;
            value = m.captured(1).compare(u"x", Qt::CaseInsensitive) == 0;
        }
    } else if ((m = reHeading.match(pre)).hasMatch()) {
        kind = 1;
        value = int(m.capturedLength(1));
    } else if ((m = reTask.match(pre)).hasMatch()) {
        kind = 4;
        value = m.captured(1).compare(u"x", Qt::CaseInsensitive) == 0;
    } else if (reBullet.match(pre).hasMatch()) {
        kind = 2;
    } else if ((m = reOrdered.match(pre)).hasMatch()) {
        kind = 3;
        value = m.captured(1).toInt();
    } else if (pre == u"> " && quoteLevel(b) == 0) {
        kind = 6;
    }
    if (!kind)
        return false;

    QTextCursor e(c.document());
    e.beginEditBlock();
    e.setPosition(b.position());
    e.setPosition(b.position() + col, QTextCursor::KeepAnchor);
    e.removeSelectedText();
    switch (kind) {
    case 1:
        setHeadingOnBlock(b, value, st);
        break;
    case 2:
        convertToList(b, ListKind::Bullet, 1);
        break;
    case 3:
        convertToList(b, ListKind::Ordered, value);
        break;
    case 4:
    case 5: {
        if (kind == 4)
            convertToList(b, ListKind::Task, 1);
        QTextBlockFormat bf = b.blockFormat();
        bf.setMarker(value ? QTextBlockFormat::MarkerType::Checked : QTextBlockFormat::MarkerType::Unchecked);
        QTextCursor(b).setBlockFormat(bf);
        break;
    }
    case 6:
        setQuoteLevel(b, 1);
        break;
    }
    e.endEditBlock();
    return true;
}

bool autoInline(QTextCursor c, QChar typed, const md::Style &st, QTextCharFormat *outside)
{
    const QTextBlock b = c.block();
    if (isCodeBlock(b))
        return false;
    QTextDocument *doc = c.document();
    const int col = c.positionInBlock();
    const QString pre = b.text().left(col);
    const int base = b.position();

    auto apply = [&](int open, int olen, int close, int clen, int flag, const QString &href = QString()) -> bool {
        if (close - (open + olen) <= 0)
            return false;
        // Never convert across code or existing links.
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            const int s = qMax(base + open, fr.position());
            const int e = qMin(base + close + clen, fr.position() + fr.length());
            if (s < e && (md::isCodeFormat(fr.charFormat()) || fr.charFormat().isAnchor()))
                return false;
        }
        QTextCursor probe(doc);
        probe.setPosition(base + open + 1);
        *outside = probe.charFormat();

        QTextCursor e(doc);
        e.beginEditBlock();
        e.setPosition(base + close);
        e.setPosition(base + close + clen, QTextCursor::KeepAnchor);
        e.removeSelectedText();
        e.setPosition(base + open);
        e.setPosition(base + open + olen, QTextCursor::KeepAnchor);
        e.removeSelectedText();
        const int cs = base + open, ce = base + close - olen;
        if (!href.isEmpty()) {
            modifyRange(doc, cs, ce, [&](QTextCharFormat &f) { f.merge(md::linkCharFormat(href)); });
        } else {
            modifyRange(doc, cs, ce, [&](QTextCharFormat &f) { f = withFlag(f, flag, true, st); });
        }
        e.endEditBlock();
        return true;
    };

    auto edgeOk = [&](int s, int e) { // content [s, e) must not start or end with whitespace
        return e > s && !pre[s].isSpace() && !pre[e - 1].isSpace();
    };

    if (typed == u'*' || typed == u'_') {
        const QString two(2, typed);
        if (pre.endsWith(two) && col >= 5) {
            const int close = col - 2;
            const int open = int(pre.lastIndexOf(two, close - 1));
            if (open >= 0 && open + 2 < close && (open == 0 || pre[open - 1] != typed) && edgeOk(open + 2, close)
                && (typed != u'_' || open == 0 || !pre[open - 1].isLetterOrNumber()))
                return apply(open, 2, close, 2, md::Bold);
            return false;
        }
        if (pre.endsWith(typed) && (col < 2 || pre[col - 2] != typed)) {
            const int close = col - 1;
            for (int j = close - 1; j >= 0; --j) {
                if (pre[j] != typed)
                    continue;
                if (j + 1 < close && pre[j + 1] != typed && (j == 0 || pre[j - 1] != typed) && edgeOk(j + 1, close)
                    && (typed != u'_' || j == 0 || !pre[j - 1].isLetterOrNumber()))
                    return apply(j, 1, close, 1, md::Italic);
                break;
            }
        }
        return false;
    }
    if (typed == u'~') {
        if (pre.endsWith(QStringLiteral("~~")) && col >= 5) {
            const int close = col - 2;
            const int open = int(pre.lastIndexOf(QStringLiteral("~~"), close - 1));
            if (open >= 0 && open + 2 < close && edgeOk(open + 2, close))
                return apply(open, 2, close, 2, md::Strike);
        }
        return false;
    }
    if (typed == u'`') {
        const int close = col - 1;
        const int open = int(pre.lastIndexOf(u'`', close - 1));
        if (open >= 0 && close - open > 1 && (open == 0 || pre[open - 1] != u'`'))
            return apply(open, 1, close, 1, md::Code);
        return false;
    }
    if (typed == u')') {
        static const QRegularExpression reLink(QStringLiteral("\\[([^\\[\\]]+)\\]\\(([^()\\s]+)\\)$"));
        const QRegularExpressionMatch m = reLink.match(pre);
        if (!m.hasMatch() || (m.capturedStart() > 0 && pre[m.capturedStart() - 1] == u'!'))
            return false;
        const int open = int(m.capturedStart());
        const int textLen = int(m.capturedLength(1));
        const int close = open + 1 + textLen;
        const int tail = col - close; // "](url)"
        return apply(open, 1, close, tail, 0, m.captured(2));
    }
    return false;
}

bool autoLink(QTextCursor c, int wordEnd)
{
    QTextDocument *doc = c.document();
    const QTextBlock b = doc->findBlock(wordEnd);
    if (isCodeBlock(b))
        return false;
    const QString text = b.text();
    const int end = wordEnd - b.position();
    int start = end;
    while (start > 0 && !text[start - 1].isSpace())
        --start;
    if (start == end)
        return false;
    const int len = md::matchUrlAt(text, start);
    if (len <= 0 || start + len > end)
        return false;
    const int s = b.position() + start, e = s + len;
    QTextCursor probe(doc);
    probe.setPosition(s + 1);
    if (probe.charFormat().isAnchor() || md::isCodeFormat(probe.charFormat()))
        return false;
    QString url = text.mid(start, len);
    if (url.startsWith(u"www.", Qt::CaseInsensitive))
        url.prepend(QStringLiteral("http://"));
    QTextCursor ed(doc);
    ed.beginEditBlock();
    modifyRange(doc, s, e, [&](QTextCharFormat &f) { f.merge(md::linkCharFormat(url)); });
    ed.endEditBlock();
    return true;
}

void clearBlocks(const QTextCursor &c, const md::Style &st)
{
    QTextDocument *doc = c.document();
    const auto [f, l] = blockRange(c);
    QTextCursor e(doc);
    e.beginEditBlock();
    for (int n = f; n <= l; ++n) {
        QTextBlock b = blockAt(doc, n);
        makeParagraph(b, st);
        setQuoteLevel(b, 0);
    }
    e.endEditBlock();
}

bool autoDashRule(QTextCursor c, const md::Style &st)
{
    QTextBlock b = c.block();
    if (isCodeBlock(b) || b.textList() || headingLevel(b) > 0 || c.positionInBlock() != b.length() - 1
        || b.text() != QStringLiteral("----"))
        return false;
    QTextCursor e(b);
    e.beginEditBlock();
    e.setPosition(b.position());
    e.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
    e.removeSelectedText();
    md::Block rule;
    rule.kind = md::Block::Rule;
    rule.quote = quoteLevel(b);
    e.setBlockFormat(md::blockFormat(rule, st));
    e.setBlockCharFormat(QTextCharFormat());
    md::Block para;
    para.quote = rule.quote;
    e.insertBlock(md::blockFormat(para, st), QTextCharFormat());
    e.endEditBlock();
    return true;
}

bool autoFenceOrRule(QTextCursor c, const md::Style &st)
{
    QTextBlock b = c.block();
    if (isCodeBlock(b) || b.textList() || headingLevel(b) > 0 || c.positionInBlock() != b.length() - 1)
        return false;
    const QString t = b.text();
    static const QRegularExpression reFence(QStringLiteral("^(```|~~~)\\s*([^`\\s]*)\\s*$"));
    static const QRegularExpression reRule(QStringLiteral("^(-{3,}|\\*{3,}|_{3,})$"));
    QRegularExpressionMatch m;
    if ((m = reFence.match(t)).hasMatch()) {
        QTextCursor e(b);
        e.beginEditBlock();
        e.setPosition(b.position());
        e.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
        e.removeSelectedText();
        md::Block mb;
        mb.kind = md::Block::CodeLine;
        mb.lang = m.captured(2);
        mb.quote = quoteLevel(b);
        e.setBlockFormat(md::blockFormat(mb, st));
        e.setBlockCharFormat(md::codeCharFormat(st));
        e.endEditBlock();
        return true;
    }
    if (reRule.match(t).hasMatch()) {
        QTextCursor e(b);
        e.beginEditBlock();
        e.setPosition(b.position());
        e.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
        e.removeSelectedText();
        md::Block rule;
        rule.kind = md::Block::Rule;
        e.setBlockFormat(md::blockFormat(rule, st));
        e.setBlockCharFormat(QTextCharFormat());
        e.insertBlock(md::blockFormat(md::Block(), st), QTextCharFormat());
        e.endEditBlock();
        return true;
    }
    return false;
}

// --- line operations -------------------------------------------------------------

void duplicateLines(QTextCursor &c, bool rich, const md::Style &st)
{
    QTextDocument *doc = c.document();
    const auto [f, l] = blockRange(c);
    const SavedCursor saved = saveCursor(c);
    const int count = l - f + 1;
    QTextCursor e(doc);
    e.beginEditBlock();
    const QTextBlock last = blockAt(doc, l);
    if (rich) {
        const QList<md::Block> blocks = md::extract(blockAt(doc, f), last);
        e.setPosition(last.position() + last.length() - 1);
        md::build(e, blocks, st, false);
    } else {
        e.setPosition(last.position() + last.length() - 1);
        e.insertText(u'\n' + plainLines(doc, f, l).join(u'\n'));
    }
    e.endEditBlock();
    restoreCursor(c, saved, count);
}

void deleteLines(QTextCursor &c, bool rich, const md::Style &st)
{
    QTextDocument *doc = c.document();
    const auto [f, l] = blockRange(c);
    const QTextBlock first = blockAt(doc, f), last = blockAt(doc, l);
    const QTextBlock prev = first.previous(), next = last.next();
    const int col = c.position() - doc->findBlock(c.position()).position();
    QTextCursor e(doc);
    e.beginEditBlock();
    int targetBlock = f;
    if (prev.isValid()) {
        e.setPosition(prev.position() + prev.length() - 1);
        e.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        e.removeSelectedText();
        targetBlock = next.isValid() ? f : f - 1;
    } else if (next.isValid()) {
        if (rich) {
            md::replaceBlocks(doc, f, l + 1, md::extract(next, next), st);
        } else {
            e.setPosition(first.position());
            e.setPosition(next.position(), QTextCursor::KeepAnchor);
            e.removeSelectedText();
        }
    } else {
        if (rich) {
            md::replaceBlocks(doc, f, l, {}, st);
        } else {
            e.select(QTextCursor::Document);
            e.removeSelectedText();
        }
    }
    e.endEditBlock();
    c.setPosition(positionFor(doc, targetBlock, col));
}

void moveLines(QTextCursor &c, bool up, bool rich, const md::Style &st)
{
    QTextDocument *doc = c.document();
    const auto [f, l] = blockRange(c);
    if ((up && f == 0) || (!up && l >= doc->blockCount() - 1))
        return;
    const SavedCursor saved = saveCursor(c);
    const int rf = up ? f - 1 : f;
    const int rl = up ? l : l + 1;
    QTextCursor e(doc);
    e.beginEditBlock();
    if (rich) {
        QList<md::Block> blocks = md::extract(blockAt(doc, rf), blockAt(doc, rl));
        if (up)
            std::rotate(blocks.begin(), blocks.begin() + 1, blocks.end());
        else
            std::rotate(blocks.begin(), blocks.end() - 1, blocks.end());
        renumber(blocks);
        md::replaceBlocks(doc, rf, rl, blocks, st);
    } else {
        QStringList lines = plainLines(doc, rf, rl);
        if (up)
            std::rotate(lines.begin(), lines.begin() + 1, lines.end());
        else
            std::rotate(lines.begin(), lines.end() - 1, lines.end());
        replacePlainLines(doc, rf, rl, lines);
    }
    e.endEditBlock();
    restoreCursor(c, saved, up ? -1 : 1);
}

void sortLines(QTextCursor &c, SortMode mode, bool rich, const md::Style &st)
{
    QTextDocument *doc = c.document();
    auto [f, l] = blockRange(c);
    if (f == l) {
        f = 0;
        l = doc->blockCount() - 1;
    }
    QCollator coll;
    coll.setNumericMode(true);
    coll.setCaseSensitivity(Qt::CaseInsensitive);
    QTextCursor e(doc);
    e.beginEditBlock();
    if (rich) {
        QList<md::Block> blocks = md::extract(blockAt(doc, f), blockAt(doc, l));
        if (mode == SortMode::Unique) {
            QSet<QString> seen;
            QList<md::Block> out;
            for (const md::Block &b : blocks) {
                const QString key = b.plainText();
                if (!key.isEmpty() && seen.contains(key))
                    continue;
                seen.insert(key);
                out.append(b);
            }
            blocks = out;
        } else {
            std::stable_sort(blocks.begin(), blocks.end(), [&](const md::Block &a, const md::Block &b) {
                const int r = coll.compare(a.plainText(), b.plainText());
                return mode == SortMode::Ascending ? r < 0 : r > 0;
            });
        }
        renumber(blocks);
        md::replaceBlocks(doc, f, l, blocks, st);
    } else {
        QStringList lines = plainLines(doc, f, l);
        if (mode == SortMode::Unique) {
            QSet<QString> seen;
            QStringList out;
            for (const QString &s : lines) {
                if (!s.isEmpty() && seen.contains(s))
                    continue;
                seen.insert(s);
                out << s;
            }
            lines = out;
        } else {
            std::stable_sort(lines.begin(), lines.end(), [&](const QString &a, const QString &b) {
                const int r = coll.compare(a, b);
                return mode == SortMode::Ascending ? r < 0 : r > 0;
            });
        }
        replacePlainLines(doc, f, l, lines);
    }
    e.endEditBlock();
    const QTextBlock fb = blockAt(doc, f);
    const QTextBlock lb = blockAt(doc, qMin(l, doc->blockCount() - 1));
    c.setPosition(fb.position());
    c.setPosition(lb.position() + lb.length() - 1, QTextCursor::KeepAnchor);
}

void changeCase(QTextCursor &c, CaseMode mode)
{
    if (!c.hasSelection())
        c.select(QTextCursor::WordUnderCursor);
    if (!c.hasSelection())
        return;
    QTextDocument *doc = c.document();
    const int s = c.selectionStart(), e = c.selectionEnd();
    struct Piece {
        int s, e;
        QTextCharFormat f;
    };
    QList<Piece> pieces;
    for (QTextBlock b = doc->findBlock(s); b.isValid() && b.position() < e; b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            const int ps = qMax(s, fr.position()), pe = qMin(e, fr.position() + fr.length());
            if (ps < pe)
                pieces.append({ps, pe, fr.charFormat()});
        }
    }
    QChar prev = s > 0 ? doc->characterAt(s - 1) : QChar(u' ');
    QTextCursor w(doc);
    w.beginEditBlock();
    for (const Piece &p : pieces) {
        QString t;
        t.reserve(p.e - p.s);
        for (int i = p.s; i < p.e; ++i) {
            const QChar ch = doc->characterAt(i);
            QChar out = ch;
            switch (mode) {
            case CaseMode::Upper: out = ch.toUpper(); break;
            case CaseMode::Lower: out = ch.toLower(); break;
            case CaseMode::Title: out = prev.isLetterOrNumber() || prev == u'\'' ? ch.toLower() : ch.toUpper(); break;
            }
            t += out;
            prev = ch;
        }
        w.setPosition(p.s);
        w.setPosition(p.e, QTextCursor::KeepAnchor);
        w.insertText(t, p.f);
    }
    w.endEditBlock();
    c.setPosition(s);
    c.setPosition(e, QTextCursor::KeepAnchor);
}

QString plainListContinuation(const QString &line, bool *onlyMarker, int *markerEnd)
{
    static const QRegularExpression re(QStringLiteral("^(\\s*)([-*+]|(\\d{1,9})([.)]))( \\[[ xX]\\])?( +)"));
    const QRegularExpressionMatch m = re.match(line);
    *onlyMarker = false;
    *markerEnd = 0;
    if (!m.hasMatch())
        return {};
    *markerEnd = int(m.capturedEnd());
    *onlyMarker = line.mid(m.capturedEnd()).trimmed().isEmpty();
    QString marker = m.captured(2);
    if (m.capturedLength(3) > 0)
        marker = QString::number(m.captured(3).toInt() + 1) + m.captured(4);
    QString prefix = m.captured(1) + marker;
    if (m.capturedLength(5) > 0)
        prefix += QStringLiteral(" [ ]");
    return prefix + m.captured(6);
}

void indentLines(QTextCursor &c, bool outdent, const QString &unit)
{
    QTextDocument *doc = c.document();
    const auto [f, l] = blockRange(c);
    const SavedCursor saved = saveCursor(c);
    QTextCursor e(doc);
    e.beginEditBlock();
    for (int n = f; n <= l; ++n) {
        const QTextBlock b = blockAt(doc, n);
        e.setPosition(b.position());
        if (!outdent) {
            e.insertText(unit);
            continue;
        }
        const QString t = b.text();
        int k = 0;
        if (t.startsWith(u'\t'))
            k = 1;
        else
            while (k < t.size() && k < unit.size() && t[k] == u' ')
                ++k;
        if (k > 0) {
            e.setPosition(b.position() + k, QTextCursor::KeepAnchor);
            e.removeSelectedText();
        }
    }
    e.endEditBlock();
    c.setPosition(positionFor(doc, saved.aBlock, saved.aCol));
    if (f != l) {
        c.setPosition(blockAt(doc, f).position());
        const QTextBlock lb = blockAt(doc, l);
        c.setPosition(lb.position() + lb.length() - 1, QTextCursor::KeepAnchor);
    } else {
        c.setPosition(positionFor(doc, saved.pBlock, saved.pCol + (outdent ? -int(unit.size()) : int(unit.size()))));
    }
}

// --- comparing versions -----------------------------------------------------------

QList<DiffLine> diffLines(const QStringList &from, const QStringList &to)
{
    // Lines both share at the start and the end need no search.
    qsizetype head = 0;
    while (head < from.size() && head < to.size() && from[head] == to[head])
        ++head;
    qsizetype tail = 0;
    while (tail < from.size() - head && tail < to.size() - head && from[from.size() - 1 - tail] == to[to.size() - 1 - tail])
        ++tail;
    const qsizetype n = from.size() - head - tail, m = to.size() - head - tail;
    auto a = [&](qsizetype i) -> const QString & { return from[head + i]; };
    auto b = [&](qsizetype j) -> const QString & { return to[head + j]; };

    QList<DiffLine> out;
    out.reserve(from.size() + to.size());
    for (qsizetype i = 0; i < head; ++i)
        out.append({DiffLine::Same, from[i]});

    // Myers' search, remembering the furthest point of every diagonal for
    // each number of edits so the path can be walked back.
    constexpr qsizetype maxEdits = 1000; // keeps the trace under ~8 MB
    const qsizetype limit = qMin(n + m, maxEdits);
    const qsizetype off = limit + 1;
    QList<qsizetype> v(2 * off + 1, 0);
    QList<QList<qsizetype>> trace;
    qsizetype found = -1;
    for (qsizetype d = 0; d <= limit && found < 0; ++d) {
        trace.append(v.mid(off - d, 2 * d + 1)); // diagonals -d..d, all a round can read
        for (qsizetype k = -d; k <= d; k += 2) {
            qsizetype x = (k == -d || (k != d && v[off + k - 1] < v[off + k + 1])) ? v[off + k + 1] : v[off + k - 1] + 1;
            qsizetype y = x - k;
            while (x < n && y < m && a(x) == b(y)) {
                ++x;
                ++y;
            }
            v[off + k] = x;
            if (x >= n && y >= m) {
                found = d;
                break;
            }
        }
    }

    QList<DiffLine> middle;
    if (found < 0) {
        for (qsizetype i = 0; i < n; ++i)
            middle.append({DiffLine::Removed, a(i)});
        for (qsizetype j = 0; j < m; ++j)
            middle.append({DiffLine::Added, b(j)});
    } else {
        qsizetype x = n, y = m;
        for (qsizetype d = found; d > 0; --d) {
            const QList<qsizetype> &pv = trace[d];
            auto at = [&pv, d](qsizetype k) { return pv[k + d]; };
            const qsizetype k = x - y;
            const bool down = k == -d || (k != d && at(k - 1) < at(k + 1));
            const qsizetype pk = down ? k + 1 : k - 1;
            const qsizetype px = at(pk), py = px - pk;
            while (x > px + (down ? 0 : 1) && y > py + (down ? 1 : 0)) {
                --x;
                --y;
                middle.append({DiffLine::Same, a(x)});
            }
            if (down) {
                --y;
                middle.append({DiffLine::Added, b(y)});
            } else {
                --x;
                middle.append({DiffLine::Removed, a(x)});
            }
        }
        while (x > 0 && y > 0) {
            --x;
            --y;
            middle.append({DiffLine::Same, a(x)});
        }
        std::reverse(middle.begin(), middle.end());
    }
    out.append(middle);
    for (qsizetype i = from.size() - tail; i < from.size(); ++i)
        out.append({DiffLine::Same, from[i]});
    return out;
}

} // namespace ops
