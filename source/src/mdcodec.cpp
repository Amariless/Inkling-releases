#include "mdcodec.h"

#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QRegularExpression>
#include <QTextList>
#include <QTextTable>
#include <QVarLengthArray>
#include <vector>
#include <algorithm>

namespace md {

namespace {

bool isAsciiPunct(QChar c)
{
    const char16_t u = c.unicode();
    return (u >= '!' && u <= '/') || (u >= ':' && u <= '@') || (u >= '[' && u <= '`') || (u >= '{' && u <= '~');
}
bool isWs(QChar c) { return c.isSpace(); }
bool isPunctOrSymbol(QChar c) { return c.isPunct() || c.isSymbol(); }
bool isAsciiDigit(QChar c) { return c >= u'0' && c <= u'9'; }

int leadingColumns(QStringView s, int *chars)
{
    int col = 0, i = 0;
    for (; i < s.size(); ++i) {
        if (s[i] == u' ')
            ++col;
        else if (s[i] == u'\t')
            col = (col / 4 + 1) * 4;
        else
            break;
    }
    *chars = i;
    return col;
}

bool isRuleLine(QStringView s)
{
    QChar ch;
    int count = 0;
    for (QChar c : s) {
        if (c == u' ' || c == u'\t')
            continue;
        if (c != u'-' && c != u'*' && c != u'_')
            return false;
        if (count == 0)
            ch = c;
        else if (c != ch)
            return false;
        ++count;
    }
    return count >= 3;
}

int atxHeading(QStringView s, int *textStart)
{
    int n = 0;
    while (n < s.size() && s[n] == u'#')
        ++n;
    if (n < 1 || n > 6)
        return 0;
    if (n < s.size() && s[n] != u' ' && s[n] != u'\t')
        return 0;
    int i = n;
    while (i < s.size() && (s[i] == u' ' || s[i] == u'\t'))
        ++i;
    *textStart = i;
    return n;
}

bool listMarker(QStringView s, bool *ordered, int *number, int *markerLen)
{
    if (s.isEmpty())
        return false;
    const QChar c = s[0];
    if (c == u'-' || c == u'*' || c == u'+') {
        if (s.size() == 1 || s[1] == u' ' || s[1] == u'\t') {
            *ordered = false;
            *markerLen = 1;
            return true;
        }
        return false;
    }
    int i = 0;
    while (i < s.size() && i < 9 && isAsciiDigit(s[i]))
        ++i;
    if (i == 0 || i >= s.size())
        return false;
    if (s[i] != u'.' && s[i] != u')')
        return false;
    if (i + 1 < s.size() && s[i + 1] != u' ' && s[i + 1] != u'\t')
        return false;
    *ordered = true;
    *number = s.left(i).toInt();
    *markerLen = i + 1;
    return true;
}

bool fenceOpen(QStringView s, QChar *ch, int *len, QString *info)
{
    if (s.size() < 3)
        return false;
    const QChar c = s[0];
    if (c != u'`' && c != u'~')
        return false;
    int n = 0;
    while (n < s.size() && s[n] == c)
        ++n;
    if (n < 3)
        return false;
    const QStringView rest = s.mid(n).trimmed();
    if (c == u'`' && rest.contains(u'`'))
        return false;
    *ch = c;
    *len = n;
    *info = rest.toString();
    return true;
}

bool fenceClose(QStringView s, QChar ch, int len)
{
    s = s.trimmed();
    int n = 0;
    while (n < s.size() && s[n] == ch)
        ++n;
    return n >= len && n == s.size();
}

int findCodeSpanEnd(QStringView s, int from, int ticks)
{
    int i = from;
    while (i < s.size()) {
        if (s[i] == u'`') {
            int j = i;
            while (j < s.size() && s[j] == u'`')
                ++j;
            if (j - i == ticks)
                return i;
            i = j;
        } else {
            ++i;
        }
    }
    return -1;
}

QString unescape(QStringView s)
{
    QString out;
    out.reserve(s.size());
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] == u'\\' && i + 1 < s.size() && isAsciiPunct(s[i + 1]))
            ++i;
        out += s[i];
    }
    return out;
}

// Parses "[text](dest "title")" starting at s[i] == '['.
int parseLink(QStringView s, int i, int *tStart, int *tEnd, QString *href, bool *titled = nullptr)
{
    int depth = 0;
    int j = i;
    for (; j < s.size(); ++j) {
        const QChar c = s[j];
        if (c == u'\\' && j + 1 < s.size()) {
            ++j;
            continue;
        }
        if (c == u'`') {
            int k = j;
            while (k < s.size() && s[k] == u'`')
                ++k;
            const int e = findCodeSpanEnd(s, k, k - j);
            j = (e >= 0 ? e + (k - j) : k) - 1;
            continue;
        }
        if (c == u'[') {
            ++depth;
        } else if (c == u']') {
            if (--depth == 0)
                break;
        }
    }
    if (j >= s.size() || depth != 0)
        return -1;
    const int close = j;
    if (close + 1 >= s.size() || s[close + 1] != u'(')
        return -1;
    int k = close + 2;
    while (k < s.size() && s[k] == u' ')
        ++k;
    QString dest;
    if (k < s.size() && s[k] == u'<') {
        int e = k + 1;
        while (e < s.size() && s[e] != u'>') {
            if (s[e] == u'\\' && e + 1 < s.size())
                ++e;
            ++e;
        }
        if (e >= s.size())
            return -1;
        dest = unescape(s.mid(k + 1, e - k - 1));
        k = e + 1;
    } else {
        int par = 0;
        const int st = k;
        for (; k < s.size(); ++k) {
            const QChar c = s[k];
            if (c == u'\\' && k + 1 < s.size()) {
                ++k;
                continue;
            }
            if (c == u' ' || c == u'\t')
                break;
            if (c == u'(') {
                ++par;
            } else if (c == u')') {
                if (par == 0)
                    break;
                --par;
            }
        }
        dest = unescape(s.mid(st, k - st));
    }
    while (k < s.size() && s[k] == u' ')
        ++k;
    if (titled)
        *titled = k < s.size() && (s[k] == u'"' || s[k] == u'\'' || s[k] == u'(');
    if (k < s.size() && (s[k] == u'"' || s[k] == u'\'' || s[k] == u'(')) {
        const QChar endc = s[k] == u'(' ? QChar(u')') : s[k];
        int e = k + 1;
        while (e < s.size() && s[e] != endc) {
            if (s[e] == u'\\')
                ++e;
            ++e;
        }
        if (e >= s.size())
            return -1;
        k = e + 1;
        while (k < s.size() && s[k] == u' ')
            ++k;
    }
    if (k >= s.size() || s[k] != u')')
        return -1;
    *tStart = i + 1;
    *tEnd = close;
    *href = dest;
    return k + 1;
}

QString hrefFor(QStringView url)
{
    if (url.startsWith(u"www.", Qt::CaseInsensitive))
        return QStringLiteral("http://") + url.toString();
    return url.toString();
}

struct Node {
    QString text;
    int flags = 0;
    QString href;
    bool delim = false;
    QChar ch;
    int count = 0;
    int orig = 0;
    bool canOpen = false;
    bool canClose = false;
};

void processEmphasis(std::vector<Node> &nodes)
{
    for (size_t ci = 0; ci < nodes.size(); ++ci) {
        Node &cl = nodes[ci];
        if (!cl.delim || !cl.canClose || cl.count == 0)
            continue;
        bool matched = false;
        for (int oi = int(ci) - 1; oi >= 0; --oi) {
            Node &op = nodes[size_t(oi)];
            if (!op.delim || op.ch != cl.ch || !op.canOpen || op.count == 0)
                continue;
            if (cl.ch == u'~') {
                if (op.count != 2 || cl.count != 2)
                    continue;
            } else if ((op.canClose || cl.canOpen) && (op.orig + cl.orig) % 3 == 0
                       && !(op.orig % 3 == 0 && cl.orig % 3 == 0)) {
                continue;
            }
            const int use = cl.ch == u'~' ? 2 : (op.count >= 2 && cl.count >= 2 ? 2 : 1);
            const int flag = cl.ch == u'~' ? Strike : (use == 2 ? Bold : Italic);
            for (size_t k = size_t(oi) + 1; k < ci; ++k) {
                nodes[k].flags |= flag;
                if (nodes[k].delim)
                    nodes[k].canOpen = nodes[k].canClose = false;
            }
            op.count -= use;
            op.text.chop(use);
            cl.count -= use;
            cl.text.remove(0, use);
            matched = true;
            break;
        }
        if (matched && cl.count > 0)
            --ci; // the closer still has delimiters left: look for another opener
    }
}

} // namespace

int rawSpanAt(QStringView s, int i, RawKind *kind)
{
    const int n = int(s.size());
    auto set = [kind](RawKind k) {
        if (kind)
            *kind = k;
    };
    set(RawKind::None);
    if (i >= n)
        return 0;
    if (s[i] == u'!') {
        // "![[note]]" embeds a note (Obsidian); "!" before a footnote is just kept with it.
        const int len = i + 1 < n && s[i + 1] == u'[' ? rawSpanAt(s, i + 1, kind) : 0;
        return len > 0 && (!kind || *kind != RawKind::Math) ? len + 1 : 0;
    }
    if (s[i] == u'[' && i + 1 < n && s[i + 1] == u'[') {
        // [[note]] or [[note|shown]]: one line, no brackets inside.
        int k = i + 2;
        while (k < n && s[k] != u']' && s[k] != u'[' && s[k] != u'\n')
            ++k;
        if (k > i + 2 && k + 1 < n && s[k] == u']' && s[k + 1] == u']' && !s.mid(i + 2, k - i - 2).trimmed().isEmpty()) {
            set(RawKind::WikiLink);
            return k + 2 - i;
        }
        return 0;
    }
    if (s[i] == u'[' && i + 1 < n && s[i + 1] == u'^') {
        int k = i + 2;
        while (k < n && s[k] != u']' && !s[k].isSpace() && s[k] != u'[')
            ++k;
        if (k > i + 2 && k < n && s[k] == u']') {
            set(RawKind::Footnote);
            return k + 1 - i;
        }
        return 0;
    }
    // Not the second "$" of "$$" (an escaped "\$" before it is just text).
    if (s[i] != u'$' || (i > 0 && s[i - 1] == u'$' && !(i > 1 && s[i - 2] == u'\\')))
        return 0;
    if (i + 1 < n && s[i + 1] == u'$') {
        const qsizetype e = s.indexOf(u"$$", i + 2);
        if (e > i + 2 && !s.mid(i + 2, e - i - 2).trimmed().isEmpty()) {
            set(RawKind::Math);
            return int(e) + 2 - i;
        }
        return 0;
    }
    // $x$ as Pandoc reads it: no space inside the dollars, no digit after the
    // closing one, so "$5 and $10" stay money.
    if (i + 1 >= n || s[i + 1].isSpace())
        return 0;
    for (int k = i + 1; k < n; ++k) {
        if (s[k] == u'\\') {
            ++k;
            continue;
        }
        if (s[k] == u'\n')
            return 0;
        if (s[k] == u'$') {
            if (s[k - 1].isSpace() || (k + 1 < n && (s[k + 1].isDigit() || s[k + 1] == u'$')))
                return 0;
            set(RawKind::Math);
            return k + 1 - i;
        }
    }
    return 0;
}

namespace {

// --- serialization helpers --------------------------------------------------

const char *markerFor(int flag)
{
    switch (flag) {
    case Bold: return "**";
    case Italic: return "*";
    default: return "~~";
    }
}

QString escapeTextImpl(const QString &t, QChar before, QChar after, QList<std::pair<int, int>> *verbatim)
{
    QString o;
    o.reserve(t.size() + 8);
    for (int i = 0; i < t.size(); ++i) {
        const QChar c = t[i];
        const QChar p = i > 0 ? t[i - 1] : before;
        const QChar nx = i + 1 < t.size() ? t[i + 1] : after;
        if ((c == u'[' || c == u'$' || c == u'!') && !(i == 0 && before == u'$')) {
            // Written as it is, so it reads back the same (and stays valid
            // for the apps that use it).
            if (const int len = rawSpanAt(t, i)) {
                verbatim->append({int(o.size()), len});
                o += t.mid(i, len);
                i += len - 1;
                continue;
            }
        }
        switch (c.unicode()) {
        case u'\\':
            if (isAsciiPunct(nx) || i + 1 == t.size())
                o += QStringLiteral("\\\\");
            else
                o += c;
            break;
        case u'*':
            if (isWs(p) && isWs(nx))
                o += c;
            else
                o += QStringLiteral("\\*");
            break;
        case u'_':
            if ((p.isLetterOrNumber() && nx.isLetterOrNumber()) || (isWs(p) && isWs(nx)))
                o += c;
            else
                o += QStringLiteral("\\_");
            break;
        case u'`':
            o += QStringLiteral("\\`");
            break;
        case u'~':
            if (p == u'~' || nx == u'~')
                o += QStringLiteral("\\~");
            else
                o += c;
            break;
        case u'[':
            // Unescaped, it could pair with a "]" further on.
            o += QStringLiteral("\\[");
            break;
        case u'!':
            // "!" right before a link would turn it into an image.
            if (i + 1 == t.size() && after == u'[')
                o += QStringLiteral("\\!");
            else
                o += c;
            break;
        case u'<':
            if (matchUrlAt(t, i + 1) > 0)
                o += QStringLiteral("\\<");
            else
                o += c;
            break;
        default: {
            const bool boundary = i == 0 ? !before.isLetterOrNumber() : !t[i - 1].isLetterOrNumber();
            if (boundary && (c == u'h' || c == u'H' || c == u'w' || c == u'W' || c == u'm')) {
                const int len = matchUrlAt(t, i);
                if (len > 0) {
                    // Break the auto-link so plain text stays plain after a reload.
                    const QString u = t.mid(i, len);
                    int k = u.startsWith(u"www.", Qt::CaseInsensitive) ? u.indexOf(u'.') : u.indexOf(u':');
                    if (k < 0)
                        k = 1;
                    // The rest is ordinary text again and is escaped as such.
                    o += u.left(k) + u'\\' + u[k];
                    i += k;
                    break;
                }
            }
            o += c;
        }
        }
    }
    return o;
}

// Set while a line is written whose loose "$" must all be escaped (see
// serializeInline()).
thread_local bool tEscapeDollars = false;

// Plain text with its Markdown escaped. Math, wiki links and footnotes in it
// are written as they are.
QString escapeText(const QString &t, QChar before, QChar after)
{
    QList<std::pair<int, int>> verbatim;
    QString o = escapeTextImpl(t, before, after, &verbatim);
    if (!tEscapeDollars)
        return o;
    QString r;
    r.reserve(o.size() + 4);
    for (int k = 0; k < o.size(); ++k) {
        const bool kept = std::any_of(verbatim.cbegin(), verbatim.cend(), [k](const auto &v) { return k >= v.first && k < v.first + v.second; });
        if (o[k] == u'\\' && k + 1 < o.size() && !kept) {
            r += o[k];
            r += o[++k];
            continue;
        }
        if (o[k] == u'$' && !kept)
            r += u'\\';
        r += o[k];
    }
    return r;
}

QString codeSpan(const QString &text)
{
    if (text.isEmpty())
        return {};
    int longest = 0, cur = 0;
    for (QChar c : text) {
        cur = c == u'`' ? cur + 1 : 0;
        longest = qMax(longest, cur);
    }
    const QString fence(longest + 1, u'`');
    const bool pad = text.startsWith(u'`') || text.endsWith(u'`')
        || (text.size() >= 2 && text.startsWith(u' ') && text.endsWith(u' ') && !text.trimmed().isEmpty());
    const QString sp = pad ? QStringLiteral(" ") : QString();
    return fence + sp + text + sp + fence;
}

QString linkDest(const QString &href)
{
    const bool bracket = std::any_of(href.cbegin(), href.cend(), [](QChar c) {
        return c.isSpace() || c.unicode() < 0x20 || c == u'(' || c == u')' || c == u'<';
    });
    QString out;
    for (qsizetype i = 0; i < href.size(); ++i) {
        const QChar c = href[i];
        // A backslash that would escape what follows (or the closing ">") stays one.
        if ((c == u'\\' && (i + 1 == href.size() || isAsciiPunct(href[i + 1])))
            || (bracket && (c == u'<' || c == u'>')))
            out += u'\\';
        out += c;
    }
    if (bracket)
        return u'<' + out + u'>';
    return out;
}

void appendRun(QList<Run> &runs, const Run &r)
{
    if (r.text.isEmpty() && !(r.flags & Image))
        return;
    if (!runs.isEmpty() && runs.last().flags == r.flags && runs.last().href == r.href && !(r.flags & Image))
        runs.last().text += r.text;
    else
        runs.append(r);
}

// Moves whitespace at the edges of emphasised runs outside the delimiters,
// because "**word **" is not valid emphasis in Markdown.
QList<Run> normalizeRuns(const QList<Run> &in)
{
    QList<Run> r;
    for (const Run &x : in)
        appendRun(r, x);
    QList<Run> out;
    for (int i = 0; i < r.size(); ++i) {
        const Run &cur = r[i];
        const int emph = cur.flags & EmphasisMask;
        if (!emph || (cur.flags & (Code | Image | Raw))) {
            appendRun(out, cur);
            continue;
        }
        const int prevF = i > 0 ? r[i - 1].flags : 0;
        const int nextF = i + 1 < r.size() ? r[i + 1].flags : 0;
        int a = 0;
        while (a < cur.text.size() && cur.text[a].isSpace())
            ++a;
        int b = int(cur.text.size());
        while (b > a && cur.text[b - 1].isSpace())
            --b;
        const int base = cur.flags & ~EmphasisMask;
        if (a == cur.text.size()) {
            appendRun(out, {cur.text, base | (emph & prevF & nextF), cur.href});
            continue;
        }
        if (a > 0)
            appendRun(out, {cur.text.left(a), base | (emph & prevF), cur.href});
        appendRun(out, {cur.text.mid(a, b - a), cur.flags, cur.href});
        if (b < cur.text.size())
            appendRun(out, {cur.text.mid(b), base | (emph & nextF), cur.href});
    }
    return out;
}

QList<QList<Run>> splitLines(const QList<Run> &runs)
{
    QList<QList<Run>> parts(1);
    for (const Run &r : runs) {
        const QStringList pieces = r.text.split(QChar::LineSeparator);
        for (int i = 0; i < pieces.size(); ++i) {
            if (i > 0)
                parts.append(QList<Run>());
            appendRun(parts.last(), {pieces[i], r.flags, r.href});
        }
    }
    return parts;
}

bool isDelimiterRow(QStringView line, QList<int> *align);

// Markdown has no escape for a space. Where leading whitespace would be
// lost or would change a line's meaning, a no-break space (which looks the
// same) stands in front: it replaces a space, or goes before a tab, where the
// reader drops it again (see dropLead()).
QStringView dropLead(QStringView s)
{
    int i = 0;
    while (i < s.size() && s[i] == QChar(0x00A0))
        ++i;
    return i > 0 && i < s.size() && s[i] == u'\t' ? s.mid(1) : s;
}

// Keeps text that starts with no-break spaces and a tab as it is.
QString protectLead(const QString &s)
{
    return dropLead(s).size() != s.size() ? QChar(0x00A0) + s : s;
}

QString keepLeadingSpace(const QString &s)
{
    if (s.startsWith(u'\t'))
        return QChar(0x00A0) + s;
    QString r = s;
    if (r.startsWith(u' '))
        r[0] = QChar(0x00A0);
    return protectLead(r);
}

// Escapes the given characters of serialized Markdown outside code spans.
// With skipRaw, wiki links, footnotes and math stay as they are too.
QString escapeOutsideCode(const QString &line, QStringView chars, bool skipRaw = false)
{
    QString out;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        const int raw = skipRaw && (c == u'[' || c == u'$') ? rawSpanAt(line, i) : 0;
        if (c == u'\\' && i + 1 < line.size()) {
            out += c;
            out += line[++i];
        } else if (raw > 0) {
            out += QStringView(line).mid(i, raw);
            i += raw - 1;
        } else if (c == u'`') {
            int k = i;
            while (k < line.size() && line[k] == u'`')
                ++k;
            const int e = findCodeSpanEnd(line, k, k - i);
            const int stop = e >= 0 ? e + (k - i) : k;
            out += QStringView(line).mid(i, stop - i);
            i = stop - 1;
        } else {
            if (chars.contains(c))
                out += u'\\';
            out += c;
        }
    }
    return out;
}

QString escapeLineStart(const QString &line)
{
    int i = 0;
    while (i < line.size() && (line[i] == u' ' || line[i] == u'\t' || line[i] == QChar(0x00A0)))
        ++i;
    const QStringView c = QStringView(line).mid(i);
    if (c.isEmpty() || c[0] == u'\\')
        return line;
    int at = i;
    bool need = false;
    bool ordered;
    int number, markerLen, ts;
    if (c.trimmed() == u"$$") {
        need = true; // it would open a math block
    } else if (c[0] == u'#') {
        need = atxHeading(c, &ts) > 0;
    } else if (c[0] == u'>') {
        need = true;
    } else if (c[0] == u'-' || c[0] == u'+' || c[0] == u'*') {
        need = listMarker(c, &ordered, &number, &markerLen) || isRuleLine(c);
    } else if (isAsciiDigit(c[0])) {
        if (listMarker(c, &ordered, &number, &markerLen)) {
            at = i + markerLen - 1;
            need = true;
        }
    }
    // "| --- | --- |" under a line would turn that line into a table header.
    QList<int> align;
    if (!need && at == i && (c[0] == u'|' || c[0] == u'-' || c[0] == u':'))
        need = isDelimiterRow(c, &align);
    if (!need)
        return line;
    QString r = line;
    r.insert(at, u'\\');
    return r;
}

// --- tables ------------------------------------------------------------------

// Splits "| a | b \\| c |" into its cells; the outer pipes are optional.
QStringList splitTableRow(QStringView line)
{
    QStringView s = line.trimmed();
    if (s.startsWith(u'|'))
        s = s.mid(1);
    if (s.endsWith(u'|') && !(s.size() >= 2 && s[s.size() - 2] == u'\\'))
        s.chop(1);
    QStringList cells;
    QString cur;
    for (qsizetype i = 0; i < s.size(); ++i) {
        if (s[i] == u'\\' && i + 1 < s.size()) {
            cur += s[i];
            cur += s[++i];
        } else if (s[i] == u'|') {
            cells << cur.trimmed();
            cur.clear();
        } else {
            cur += s[i];
        }
    }
    cells << cur.trimmed();
    return cells;
}

// "| --- | :---: | ---: |" under a header: the alignment of each column.
// Whether s has a "|" outside escapes and code spans.
bool hasUnescapedPipe(QStringView s)
{
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] == u'\\') {
            ++i;
        } else if (const int raw = (s[i] == u'[' || s[i] == u'$') ? rawSpanAt(s, i) : 0) {
            i += raw - 1; // kept as written, see escapeOutsideCode()
        } else if (s[i] == u'`') {
            int k = i;
            while (k < s.size() && s[k] == u'`')
                ++k;
            const int e = findCodeSpanEnd(s, k, k - i);
            i = (e >= 0 ? e + (k - i) : k) - 1;
        } else if (s[i] == u'|') {
            return true;
        }
    }
    return false;
}

// A line that begins a list item, heading, code fence or rule (it ends a table).
bool startsBlock(QStringView content)
{
    bool ordered;
    int number, markerLen, ts;
    QChar fc;
    int fl;
    QString info;
    return listMarker(content, &ordered, &number, &markerLen) || atxHeading(content, &ts) > 0
        || fenceOpen(content, &fc, &fl, &info) || isRuleLine(content);
}

bool isDelimiterRow(QStringView line, QList<int> *align)
{
    if (!line.contains(u'|') || !line.contains(u'-'))
        return false;
    align->clear();
    for (const QString &c : splitTableRow(line)) {
        if (c.isEmpty())
            return false;
        const bool left = c.startsWith(u':'), right = c.endsWith(u':');
        const QStringView dashes = QStringView(c).mid(left ? 1 : 0, c.size() - (left ? 1 : 0) - (right ? 1 : 0));
        if (dashes.isEmpty())
            return false;
        for (QChar ch : dashes)
            if (ch != u'-')
                return false;
        align->append(left && right ? 2 : right ? 3 : left ? 1 : 0);
    }
    return true;
}

QList<Run> parseCell(const QString &raw)
{
    static const QRegularExpression br(QStringLiteral("<br\\s*/?>"), QRegularExpression::CaseInsensitiveOption);
    QString t = raw;
    t.replace(QStringLiteral("\\|"), QStringLiteral("|"));
    QList<Run> runs;
    const QStringList parts = t.split(br);
    for (int i = 0; i < parts.size(); ++i) {
        if (i > 0)
            runs.append({QString(QChar::LineSeparator)});
        runs += parseInline(parts[i]);
    }
    return runs;
}

QString cellText(const QList<Run> &runs)
{
    QStringList parts;
    for (const QList<Run> &p : splitLines(runs))
        parts << serializeInline(p);
    QString t = parts.join(QStringLiteral("<br>"));
    t.replace(u'|', QStringLiteral("\\|"));
    return t;
}

Qt::Alignment cellAlignment(int align)
{
    return align == 2 ? Qt::AlignHCenter : align == 3 ? Qt::AlignRight : Qt::AlignLeft;
}

// The runs of one fragment; an image is one U+FFFC with an image format.
void appendFragment(QList<Run> &runs, const QTextFragment &fr, bool boldAllowed)
{
    if (!fr.isValid())
        return;
    const QTextCharFormat cf = fr.charFormat();
    int flags = 0;
    if (isCodeFormat(cf))
        flags |= Code;
    // In headings and header cells everything is bold; only text that was
    // **marked** keeps its markers.
    if (boldAllowed ? cf.fontWeight() >= QFont::DemiBold : cf.boolProperty(BoldProp))
        flags |= Bold;
    if (cf.fontItalic())
        flags |= Italic;
    if (cf.fontStrikeOut())
        flags |= Strike;
    if (cf.boolProperty(RawProp))
        flags |= Raw;
    QString t = fr.text();
    if (cf.isImageFormat()) {
        const QTextImageFormat img = cf.toImageFormat();
        if (img.name().isEmpty())
            return;
        const QString alt = img.stringProperty(ImageAltProp);
        for (QChar ch : t)
            if (ch == QChar::ObjectReplacementCharacter)
                appendRun(runs, {alt, (flags & EmphasisMask) | Image, img.name()});
        return;
    }
    t.remove(QChar::ObjectReplacementCharacter);
    if (!t.isEmpty())
        appendRun(runs, {t, flags, cf.isAnchor() ? cf.anchorHref() : QString()});
}

QList<Run> cellRuns(const QTextTableCell &cell, bool header)
{
    QList<Run> runs;
    for (QTextBlock b = cell.firstCursorPosition().block(); b.isValid() && b.position() <= cell.lastPosition(); b = b.next()) {
        if (!runs.isEmpty())
            runs.append({QString(QChar::LineSeparator)});
        for (auto it = b.begin(); !it.atEnd(); ++it)
            appendFragment(runs, it.fragment(), !header);
    }
    return runs;
}

// The rows of a table, or nothing when it has merged cells Markdown cannot write.
QList<Block> tableRows(QTextTable *t)
{
    QList<Block> out;
    for (int r = 0; r < t->rows(); ++r) {
        Block b;
        b.kind = Block::TableRow;
        b.header = r == 0;
        for (int k = 0; k < t->columns(); ++k) {
            const QTextTableCell cell = t->cellAt(r, k);
            if (cell.rowSpan() != 1 || cell.columnSpan() != 1)
                return {};
            b.cells << cellRuns(cell, r == 0);
            if (r == 0)
                b.align << cell.firstCursorPosition().blockFormat().intProperty(ColumnAlignProp);
        }
        out << b;
    }
    return out;
}

Block blockFrom(const QTextBlock &blk)
{
    Block b;
    const QTextBlockFormat f = blk.blockFormat();
    b.quote = f.intProperty(QTextFormat::BlockQuoteLevel);
    if (f.boolProperty(CodeBlockProp)) {
        b.kind = Block::CodeLine;
        b.lang = f.stringProperty(CodeLangProp);
        b.fence = f.stringProperty(CodeFenceProp);
        QString t = blk.text();
        t.remove(QChar::ObjectReplacementCharacter);
        if (!t.isEmpty())
            b.runs.append({t});
        return b;
    }
    if (f.hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth)) {
        b.kind = Block::Rule;
        return b;
    }
    if (QTextList *l = blk.textList()) {
        b.kind = Block::ListItem;
        const QTextListFormat lf = l->format();
        b.level = qMax(1, lf.indent());
        b.ordered = isOrderedStyle(lf.style());
        b.number = listStart(l) + l->itemNumber(blk);
        if (!b.ordered) {
            if (f.marker() == QTextBlockFormat::MarkerType::Checked)
                b.task = 1;
            else if (f.marker() == QTextBlockFormat::MarkerType::Unchecked)
                b.task = 0;
        }
    } else if (f.headingLevel() > 0) {
        b.kind = Block::Heading;
        b.heading = qBound(1, f.headingLevel(), 6);
    }
    for (auto it = blk.begin(); !it.atEnd(); ++it)
        appendFragment(b.runs, it.fragment(), b.kind != Block::Heading);
    return b;
}

} // namespace


// --- HTML -------------------------------------------------------------------

namespace {

QString htmlInline(const QList<Run> &runs, const std::function<QString(const QString &)> &imageSource)
{
    QString out;
    for (const Run &r : runs) {
        if (r.flags & Image) {
            const QString src = imageSource ? imageSource(r.href) : r.href;
            QString img = QStringLiteral("<img src=\"") + src.toHtmlEscaped() + QStringLiteral("\" alt=\"") + r.text.toHtmlEscaped() + QStringLiteral("\">");
            if (r.flags & Bold)
                img = QStringLiteral("<strong>") + img + QStringLiteral("</strong>");
            out += img;
            continue;
        }
        QString t = r.text.toHtmlEscaped();
        t.replace(QChar::LineSeparator, QStringLiteral("<br>"));
        if (r.flags & Code)
            t = QStringLiteral("<code>") + t + QStringLiteral("</code>");
        if (r.flags & Strike)
            t = QStringLiteral("<s>") + t + QStringLiteral("</s>");
        if (r.flags & Italic)
            t = QStringLiteral("<em>") + t + QStringLiteral("</em>");
        if (r.flags & Bold)
            t = QStringLiteral("<strong>") + t + QStringLiteral("</strong>");
        if (!r.href.isEmpty())
            t = QStringLiteral("<a href=\"") + r.href.toHtmlEscaped() + QStringLiteral("\">") + t + QStringLiteral("</a>");
        out += t;
    }
    return out;
}

} // namespace

QString toHtml(const QList<Block> &blocks, const std::function<QString(const QString &)> &imageSource)
{
    QString out;
    struct List {
        bool ordered;
        bool itemOpen;
    };
    QList<List> lists;
    int quote = 0;
    bool inCode = false, inTable = false;
    auto closeLists = [&](int keep) {
        while (lists.size() > keep) {
            if (lists.last().itemOpen)
                out += QStringLiteral("</li>");
            out += lists.last().ordered ? QStringLiteral("</ol>\n") : QStringLiteral("</ul>\n");
            lists.removeLast();
        }
    };
    auto closeCode = [&] {
        if (inCode)
            out += QStringLiteral("</code></pre>\n");
        inCode = false;
    };
    auto closeTable = [&] {
        if (inTable)
            out += QStringLiteral("</tbody></table>\n");
        inTable = false;
    };
    auto alignStyle = [](int a) {
        return a == 2 ? QStringLiteral(" style=\"text-align:center\"")
             : a == 3 ? QStringLiteral(" style=\"text-align:right\"")
             : a == 1 ? QStringLiteral(" style=\"text-align:left\"") : QString();
    };
    QList<int> align;
    bool meta = false; // inside the front matter, which is not part of the page
    for (const Block &b : blocks) {
        if (b.kind == Block::CodeLine && (b.fence == u"---" || (meta && b.lang.isEmpty()))) {
            meta = true;
            continue;
        }
        meta = false;
        const bool code = b.kind == Block::CodeLine;
        if (!code || !b.lang.isEmpty())
            closeCode();
        if (b.kind != Block::TableRow || b.header)
            closeTable();
        if (b.kind != Block::ListItem || b.quote != quote)
            closeLists(0);
        while (quote < b.quote) {
            out += QStringLiteral("<blockquote>\n");
            ++quote;
        }
        while (quote > b.quote) {
            out += QStringLiteral("</blockquote>\n");
            --quote;
        }
        switch (b.kind) {
        case Block::Heading: {
            const QString n = QString::number(b.heading);
            out += QStringLiteral("<h") + n + u'>' + htmlInline(b.runs, imageSource) + QStringLiteral("</h") + n + QStringLiteral(">\n");
            break;
        }
        case Block::Rule:
            out += QStringLiteral("<hr>\n");
            break;
        case Block::CodeLine:
            if (!inCode) {
                out += b.lang.isEmpty() ? QStringLiteral("<pre><code>")
                                        : QStringLiteral("<pre><code class=\"language-") + b.lang.toHtmlEscaped() + QStringLiteral("\">");
                inCode = true;
            } else {
                out += u'\n';
            }
            out += b.plainText().toHtmlEscaped();
            break;
        case Block::TableRow:
            if (!inTable) {
                align = b.align;
                out += QStringLiteral("<table>\n<thead><tr>");
                for (int k = 0; k < b.cells.size(); ++k)
                    out += QStringLiteral("<th") + alignStyle(align.value(k)) + u'>' + htmlInline(b.cells[k], imageSource) + QStringLiteral("</th>");
                out += QStringLiteral("</tr></thead>\n<tbody>\n");
                inTable = true;
            } else {
                out += QStringLiteral("<tr>");
                for (int k = 0; k < b.cells.size(); ++k)
                    out += QStringLiteral("<td") + alignStyle(align.value(k)) + u'>' + htmlInline(b.cells[k], imageSource) + QStringLiteral("</td>");
                out += QStringLiteral("</tr>\n");
            }
            break;
        case Block::ListItem: {
            const int level = qMax(1, b.level);
            closeLists(level);
            if (lists.size() == level && lists.last().ordered != b.ordered)
                closeLists(level - 1);
            while (lists.size() < level) {
                const bool ordered = lists.size() == level - 1 ? b.ordered : false;
                out += ordered ? (b.number != 1 ? QStringLiteral("<ol start=\"%1\">").arg(b.number) : QStringLiteral("<ol>"))
                               : QStringLiteral("<ul>");
                lists.append({ordered, false});
            }
            if (lists.last().itemOpen)
                out += QStringLiteral("</li>\n");
            out += b.task >= 0 ? QStringLiteral("<li class=\"task\"><input type=\"checkbox\" disabled%1> ").arg(b.task ? QStringLiteral(" checked") : QString())
                               : QStringLiteral("<li>");
            out += htmlInline(b.runs, imageSource);
            lists.last().itemOpen = true;
            break;
        }
        case Block::Paragraph:
            out += b.runs.isEmpty() ? QStringLiteral("<p class=\"empty\"></p>\n")
                                    : QStringLiteral("<p>") + htmlInline(b.runs, imageSource) + QStringLiteral("</p>\n");
            break;
        }
    }
    closeCode();
    closeTable();
    closeLists(0);
    while (quote-- > 0)
        out += QStringLiteral("</blockquote>\n");
    return out;
}

// ============================================================================

QString Block::plainText() const
{
    QString s;
    for (const Run &r : runs)
        s += r.text;
    for (const QList<Run> &cell : cells) {
        if (!s.isEmpty())
            s += u'\t';
        for (const Run &r : cell)
            s += r.text;
    }
    return s;
}

bool isBareUrl(QStringView s)
{
    return !s.isEmpty() && matchUrlAt(s, 0) == s.size();
}

int matchUrlAt(QStringView s, int pos)
{
    const QStringView r = s.mid(pos);
    int pre = 0;
    if (r.startsWith(u"https://", Qt::CaseInsensitive))
        pre = 8;
    else if (r.startsWith(u"http://", Qt::CaseInsensitive))
        pre = 7;
    else if (r.startsWith(u"www.", Qt::CaseInsensitive))
        pre = 4;
    else if (r.startsWith(u"mailto:", Qt::CaseInsensitive))
        pre = 7;
    else
        return 0;
    int e = pre, par = 0;
    while (e < r.size()) {
        const QChar c = r[e];
        // A backslash ends it too: escapes written after a URL stay escapes.
        if (c.isSpace() || c == u'<' || c == u'>' || c == u'"' || c == u'`' || c == u'\\')
            break;
        if (c == u'(') {
            ++par;
        } else if (c == u')') {
            if (par == 0)
                break;
            --par;
        }
        ++e;
    }
    static constexpr QStringView trailing = u"?!.,:*_~;'\"";
    while (e > pre && trailing.contains(r[e - 1]))
        --e;
    return e > pre ? e : 0;
}

static QList<Run> parseInlineImpl(QStringView s, bool images);

QList<Run> parseInline(QStringView s)
{
    return parseInlineImpl(s, true);
}

// Images inside link text stay literal: a run has one href.
static QList<Run> parseInlineImpl(QStringView s, bool images)
{
    std::vector<Node> nodes;
    QString buf;
    auto flush = [&] {
        if (!buf.isEmpty()) {
            Node nd;
            nd.text = buf;
            nodes.push_back(std::move(nd));
            buf.clear();
        }
    };
    const int n = int(s.size());
    int i = 0;
    while (i < n) {
        const QChar c = s[i];
        if (c == u'\\' && i + 1 < n && isAsciiPunct(s[i + 1])) {
            buf += s[i + 1];
            i += 2;
            continue;
        }
        if (c == u'[' || c == u'$' || c == u'!') {
            if (const int len = rawSpanAt(s, i)) {
                flush();
                Node nd;
                nd.text = s.mid(i, len).toString();
                nd.flags = Raw;
                nodes.push_back(std::move(nd));
                i += len;
                continue;
            }
        }
        if (c == u'`') {
            int k = i;
            while (k < n && s[k] == u'`')
                ++k;
            const int ticks = k - i;
            const int e = findCodeSpanEnd(s, k, ticks);
            if (e >= 0) {
                flush();
                QString code = s.mid(k, e - k).toString();
                if (code.size() >= 2 && code.front() == u' ' && code.back() == u' ' && !code.trimmed().isEmpty())
                    code = code.mid(1, code.size() - 2);
                Node nd;
                nd.text = code;
                nd.flags = Code;
                nodes.push_back(std::move(nd));
                i = e + ticks;
                continue;
            }
            buf += s.mid(i, ticks);
            i = k;
            continue;
        }
        if (c == u'!' && i + 1 < n && s[i + 1] == u'[') {
            int ts, te;
            QString h;
            bool titled = false;
            const int end = parseLink(s, i + 1, &ts, &te, &h, &titled);
            // A title has nowhere to go, so a titled image stays as typed.
            if (end > 0 && images && !h.isEmpty() && !titled) {
                flush();
                Node nd;
                for (const Run &r : parseInlineImpl(s.mid(ts, te - ts), false))
                    nd.text += r.text;
                nd.flags = Image;
                nd.href = h;
                nodes.push_back(std::move(nd));
                i = end;
                continue;
            }
            if (end > 0 && titled) {
                flush();
                Node nd;
                nd.text = s.mid(i, end - i).toString();
                nd.flags = Raw;
                nodes.push_back(std::move(nd));
                i = end;
                continue;
            }
            if (end > 0) {
                buf += s.mid(i, end - i);
                i = end;
                continue;
            }
            buf += c;
            ++i;
            continue;
        }
        if (c == u'[') {
            int ts, te;
            QString h;
            bool titled = false;
            const int end = parseLink(s, i, &ts, &te, &h, &titled);
            if (end > 0 && titled) { // kept as typed, title included
                flush();
                Node nd;
                nd.text = s.mid(i, end - i).toString();
                nd.flags = Raw;
                nodes.push_back(std::move(nd));
                i = end;
                continue;
            }
            if (end > 0 && !h.isEmpty() && te > ts) {
                flush();
                const QList<Run> inner = parseInlineImpl(s.mid(ts, te - ts), false);
                for (const Run &r : inner) {
                    Node nd;
                    nd.text = r.text;
                    nd.flags = r.flags;
                    nd.href = h;
                    nodes.push_back(std::move(nd));
                }
                i = end;
                continue;
            }
            buf += c;
            ++i;
            continue;
        }
        if (c == u'<') {
            int e = i + 1;
            while (e < n && s[e] != u'>' && s[e] != u' ' && s[e] != u'<')
                ++e;
            if (e < n && s[e] == u'>') {
                const QStringView inner = s.mid(i + 1, e - i - 1);
                if (isBareUrl(inner)) {
                    flush();
                    Node nd;
                    nd.text = inner.toString();
                    nd.href = hrefFor(inner);
                    nodes.push_back(std::move(nd));
                    i = e + 1;
                    continue;
                }
            }
            buf += c;
            ++i;
            continue;
        }
        if ((c == u'h' || c == u'H' || c == u'w' || c == u'W' || c == u'm')
            && (i == 0 || !s[i - 1].isLetterOrNumber())) {
            const int len = matchUrlAt(s, i);
            if (len > 0) {
                flush();
                Node nd;
                nd.text = s.mid(i, len).toString();
                nd.href = hrefFor(nd.text);
                nodes.push_back(std::move(nd));
                i += len;
                continue;
            }
        }
        if (c == u'*' || c == u'_' || c == u'~') {
            int k = i;
            while (k < n && s[k] == c)
                ++k;
            const int cnt = k - i;
            if (c == u'~' && cnt != 2) {
                buf += s.mid(i, cnt);
                i = k;
                continue;
            }
            const QChar prev = i > 0 ? s[i - 1] : QChar(u' ');
            const QChar next = k < n ? s[k] : QChar(u' ');
            const bool nextWs = isWs(next), prevWs = isWs(prev);
            const bool nextP = isPunctOrSymbol(next), prevP = isPunctOrSymbol(prev);
            const bool left = !nextWs && (!nextP || prevWs || prevP);
            const bool right = !prevWs && (!prevP || nextWs || nextP);
            Node nd;
            nd.delim = true;
            nd.ch = c;
            nd.count = nd.orig = cnt;
            nd.text = s.mid(i, cnt).toString();
            if (c == u'_') {
                nd.canOpen = left && (!right || prevP);
                nd.canClose = right && (!left || nextP);
            } else {
                nd.canOpen = left;
                nd.canClose = right;
            }
            flush();
            nodes.push_back(std::move(nd));
            i = k;
            continue;
        }
        buf += c;
        ++i;
    }
    flush();
    processEmphasis(nodes);

    QList<Run> runs;
    for (const Node &nd : nodes)
        appendRun(runs, {nd.text, nd.flags, nd.href});
    return runs;
}

static QString renderInline(const QList<Run> &runs);

// Markdown cannot say everything the editor can (emphasis markers that touch
// each other merge, for one). What is written is read back and compared; when
// it would not come back the same, emphasis is dropped where it is ambiguous,
// then everywhere: formatting may go, the text never does.
QString serializeInline(const QList<Run> &input)
{
    const QList<Run> runs = normalizeRuns(input);
    // A lone "$" ("costs $5") stays as it is. With more dollars on the line,
    // the ones that are not math are escaped, so they never pair up into math
    // when read back.
    struct DollarMode {
        bool old = tEscapeDollars;
        ~DollarMode() { tEscapeDollars = old; }
    } restore;
    auto render = [](const QList<Run> &rs) {
        tEscapeDollars = false;
        QString o = renderInline(rs);
        if (o.count(u'$') >= 2) {
            tEscapeDollars = true;
            o = renderInline(rs);
        }
        return o;
    };
    QString out = render(runs);
    static const QString special = QStringLiteral("*_~`[]<>!\\&|");
    const bool plain = std::all_of(runs.cbegin(), runs.cend(), [](const Run &r) { return !r.flags && r.href.isEmpty(); });
    if (plain && std::none_of(out.cbegin(), out.cend(), [](QChar c) { return special.contains(c); }))
        return out;
    // Text kept as written (math, wiki links...) is the same text either way.
    auto noRaw = [](QList<Run> rs) {
        QList<Run> out;
        for (Run &r : rs) {
            r.flags &= ~Raw;
            appendRun(out, r);
        }
        return normalizeRuns(out);
    };
    auto comesBack = [&noRaw](const QString &md, const QList<Run> &expected) {
        return noRaw(parseInline(md)) == noRaw(expected);
    };
    if (comesBack(out, runs)) {
        // Read back, math may pair its dollars differently: write what will
        // be read back, so that the next save writes the same.
        for (int round = 0; round < 3; ++round) {
            const QList<Run> back = normalizeRuns(parseInline(out));
            if (back == runs)
                break;
            const QString again = render(back);
            if (again == out || !comesBack(again, runs))
                break;
            out = again;
        }
        return out;
    }
    QList<Run> simpler = runs;
    for (Run &r : simpler)
        if (std::none_of(r.text.cbegin(), r.text.cend(), [](QChar c) { return c.isLetterOrNumber(); }))
            r.flags &= ~EmphasisMask;
    simpler = normalizeRuns(simpler);
    out = renderInline(simpler);
    if (comesBack(out, simpler))
        return out;
    for (Run &r : simpler)
        r.flags &= ~EmphasisMask;
    simpler = normalizeRuns(simpler);
    out = renderInline(simpler);
    if (comesBack(out, simpler))
        return out;
    // Plain text, keeping the images.
    QList<Run> flat;
    for (const Run &r : runs) {
        if (r.flags & Image)
            flat.append({r.text, Image, r.href});
        else if (!flat.isEmpty() && !(flat.last().flags & Image))
            flat.last().text += r.text;
        else
            flat.append({r.text});
    }
    out = renderInline(flat);
    if (comesBack(out, normalizeRuns(flat)))
        return out;
    QString text;
    for (const Run &r : runs)
        text += (r.flags & Image) ? QString() : r.text;
    return renderInline({{text}});
}

static QString renderInline(const QList<Run> &runs)
{

    struct Seg {
        int first, last; // inclusive run indices
        QString href;
    };
    QList<Seg> segs;
    for (int i = 0; i < runs.size(); ++i) {
        if (!runs[i].href.isEmpty() && !(runs[i].flags & Image) && !segs.isEmpty() && segs.last().href == runs[i].href
            && segs.last().last == i - 1 && !(runs[i - 1].flags & Image))
            segs.last().last = i;
        else
            segs.append({i, i, runs[i].href});
    }

    QString out;
    QList<std::pair<int, int>> bare; // bare URLs written: position, length
    QVarLengthArray<int, 3> stack;
    auto closeTo = [&](int keep) {
        while (stack.size() > keep) {
            out += QLatin1String(markerFor(stack.last()));
            stack.removeLast();
        }
    };
    auto wantedOf = [&](const Seg &sg) {
        int w = EmphasisMask;
        for (int k = sg.first; k <= sg.last; ++k)
            w &= runs[k].flags;
        return w;
    };
    for (int si = 0; si < segs.size(); ++si) {
        const Seg &sg = segs[si];
        const int wanted = wantedOf(sg);
        int keep = 0;
        while (keep < stack.size() && (wanted & stack[keep]))
            ++keep;
        closeTo(keep);
        for (int f : {int(Strike), int(Bold), int(Italic)}) {
            if ((wanted & f) && !stack.contains(f)) {
                out += QLatin1String(markerFor(f));
                stack.append(f);
            }
        }
        const QChar before = out.isEmpty() ? QChar(u' ') : out.back();
        // What really follows this segment: a marker closed or opened before
        // the next one, or the next one's first character.
        QChar after = u' ';
        const int nextWanted = si + 1 < segs.size() ? wantedOf(segs[si + 1]) : 0;
        int nextKeep = 0;
        while (nextKeep < stack.size() && (nextWanted & stack[nextKeep]))
            ++nextKeep;
        int opened = 0;
        for (int f : {int(Strike), int(Bold), int(Italic)})
            if ((nextWanted & f) && !stack.contains(f) && !opened)
                opened = f;
        if (nextKeep < stack.size())
            after = QLatin1Char(markerFor(stack.last())[0]);
        else if (opened)
            after = QLatin1Char(markerFor(opened)[0]);
        else if (si + 1 < segs.size()) {
            const Run &nr = runs[segs[si + 1].first];
            if (nr.flags & Image)
                after = u'!';
            else if (!nr.href.isEmpty())
                after = u'[';
            else if (!nr.text.isEmpty())
                after = nr.text.front();
        }
        if (runs[sg.first].flags & Image) {
            // The alt text is read back as Markdown: escape it like any
            // text, and every bracket so none ends it early.
            const QString alt = escapeOutsideCode(serializeInline({{runs[sg.first].text}}), u"[]");
            out += QStringLiteral("![") + alt + QStringLiteral("](") + linkDest(sg.href) + u')';
        } else if (!sg.href.isEmpty()) {
            QList<Run> inner;
            QString plain;
            bool styled = false;
            for (int k = sg.first; k <= sg.last; ++k) {
                Run r = runs[k];
                r.flags &= ~wanted;
                r.href.clear();
                styled |= r.flags != 0;
                plain += r.text;
                inner.append(r);
            }
            if (!styled && isBareUrl(plain) && hrefFor(plain) == sg.href && before != u'\\' && !plain.contains(u'|')) {
                bare.append({int(out.size()), int(plain.size())});
                out += plain;
            } else
                out += u'[' + escapeOutsideCode(serializeInline(inner), u"[]") + QStringLiteral("](") + linkDest(sg.href) + u')';
        } else {
            const Run &r = runs[sg.first];
            if (r.flags & Code)
                out += codeSpan(r.text);
            else if (r.flags & Raw)
                out += r.text;
            else
                out += escapeText(r.text, before, after);
        }
    }
    closeTo(0);
    // A bare URL must read back as exactly itself: what follows it (an escaped
    // character, an emphasis marker) or a letter before it can change where
    // it ends or whether it is one. Those are written as <url> instead.
    for (int k = int(bare.size()) - 1; k >= 0; --k) {
        const auto [pos, len] = bare[k];
        const bool joined = pos > 0 && out[pos - 1].isLetterOrNumber();
        if (joined || matchUrlAt(out, pos) != len) {
            out.insert(pos + len, u'>');
            out.insert(pos, u'<');
        }
    }
    return out;
}

QList<Block> parse(QStringView input)
{
    // Old Mac line ends ("\r" alone) and paragraph separators end lines too.
    QString normalized;
    if (input.contains(u'\r') || input.contains(QChar::ParagraphSeparator)) {
        normalized = input.toString();
        normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        normalized.replace(u'\r', u'\n');
        normalized.replace(QChar::ParagraphSeparator, u'\n');
        input = normalized;
    }
    const QStringView text = input;
    QList<Block> out;
    struct Ctx {
        int markerCol, contentCol, level;
    };
    QVarLengthArray<Ctx, 8> stack;
    bool inCode = false, codeEmitted = false, lastWasList = false;
    int tableCols = 0; // columns of the table being read, 0 = none
    QChar fenceCh;
    int fenceLen = 0, fenceIndent = 0, fenceQuote = 0;
    QString lang, fenceText; // fenceText: "---" or "$$" instead of a code fence

    // The line after pos, without its line end.
    auto lineAt = [&text](qsizetype at) {
        const qsizetype e = text.indexOf(u'\n', at);
        QStringView l = e < 0 ? text.mid(at) : text.mid(at, e - at);
        if (l.endsWith(u'\r'))
            l.chop(1);
        return l;
    };
    // Is there a line that closes it (only its own text) further on?
    auto closedLater = [&text, &lineAt](qsizetype from, QStringView close, QStringView alt = {}) {
        for (qsizetype at = from; at >= 0 && at < text.size();) {
            QStringView l = lineAt(at).trimmed();
            while (l.startsWith(u'>'))
                l = l.mid(1).trimmed();
            if (l == close || (!alt.isEmpty() && l == alt))
                return true;
            const qsizetype e = text.indexOf(u'\n', at);
            at = e < 0 ? -1 : e + 1;
        }
        return false;
    };

    qsizetype pos = 0;
    // Front matter (YAML between "---" lines at the very top), as Jekyll,
    // Hugo, Obsidian and Pandoc write it: a code block that keeps its fences.
    if (lineAt(0).trimmed() == u"---" && text.indexOf(u'\n') > 0) {
        const qsizetype next = text.indexOf(u'\n') + 1;
        if (closedLater(next, u"---", u"...")) {
            inCode = true;
            fenceCh = u'-';
            fenceLen = 3;
            codeEmitted = false;
            lang = QStringLiteral("yaml");
            fenceText = QStringLiteral("---");
            pos = next;
        }
    }
    for (;;) {
        qsizetype nl = text.indexOf(u'\n', pos);
        bool last = nl < 0;
        QStringView line = nl < 0 ? text.mid(pos) : text.mid(pos, nl - pos);
        if (line.endsWith(u'\r'))
            line.chop(1);

        int q = 0;
        QStringView rest = line;
        for (;;) {
            // Inside a fence only its own quote markers are taken off.
            if (inCode && q == fenceQuote)
                break;
            int k = 0;
            while (k < rest.size() && k < 3 && rest[k] == u' ')
                ++k;
            if (k < rest.size() && rest[k] == u'>') {
                rest = rest.mid(k + 1);
                if (!rest.isEmpty() && rest[0] == u' ')
                    rest = rest.mid(1);
                ++q;
            } else {
                break;
            }
        }

        int chars;
        const int col = leadingColumns(rest, &chars);
        const QStringView content = rest.mid(chars);

        // Leaving the quote a fence was opened in ends the code block.
        if (inCode && q != fenceQuote) {
            if (!codeEmitted) {
                Block b;
                b.kind = Block::CodeLine;
                b.quote = fenceQuote;
                b.lang = lang;
                b.fence = fenceText;
                out.append(b);
            }
            inCode = false;
        }
        if (inCode) {
            if (col < 4 && (fenceClose(content, fenceCh, fenceLen) || (fenceText == u"---" && content.trimmed() == u"..."))) {
                if (!codeEmitted) {
                    Block b;
                    b.kind = Block::CodeLine;
                    b.quote = q;
                    b.lang = lang;
                    b.fence = fenceText;
                    out.append(b);
                }
                inCode = false;
            } else {
                int strip = 0;
                while (strip < fenceIndent && strip < rest.size() && rest[strip] == u' ')
                    ++strip;
                Block b;
                b.kind = Block::CodeLine;
                b.quote = q;
                if (!codeEmitted) {
                    b.lang = lang;
                    b.fence = fenceText;
                }
                const QString code = rest.mid(strip).toString();
                if (!code.isEmpty())
                    b.runs.append({code});
                out.append(b);
                codeEmitted = true;
            }
        } else if (content.isEmpty()) {
            Block b;
            b.quote = q;
            out.append(b);
            stack.clear();
            lastWasList = false;
            tableCols = 0;
        } else {
            bool handled = false;
            if (tableCols > 0 && q == 0 && hasUnescapedPipe(content) && !startsBlock(content)) {
                Block b;
                b.kind = Block::TableRow;
                QStringList cells = splitTableRow(content);
                cells.resize(tableCols);
                for (const QString &c : std::as_const(cells))
                    b.cells << parseCell(c);
                out.append(b);
                handled = true;
            } else {
                tableCols = 0;
            }
            const bool continues = lastWasList && !stack.isEmpty() && col >= stack.last().contentCol;
            if (!handled && q == 0 && col < 4 && !continues && hasUnescapedPipe(content) && !startsBlock(content) && !last) {
                // A header line followed by "| --- | --- |" starts a table.
                const qsizetype nl2 = text.indexOf(u'\n', nl + 1);
                QStringView next = nl2 < 0 ? text.mid(nl + 1) : text.mid(nl + 1, nl2 - nl - 1);
                if (next.endsWith(u'\r'))
                    next.chop(1);
                QList<int> align;
                const QStringList head = splitTableRow(content);
                int nc;
                leadingColumns(next, &nc);
                if (isDelimiterRow(next, &align) && align.size() == head.size() && !startsBlock(next.mid(nc))) {
                    Block b;
                    b.kind = Block::TableRow;
                    b.header = true;
                    b.align = align;
                    for (const QString &c : head)
                        b.cells << parseCell(c);
                    out.append(b);
                    tableCols = int(head.size());
                    stack.clear();
                    lastWasList = false;
                    handled = true;
                    nl = nl2; // the delimiter line is consumed
                    last = nl < 0;
                }
            }
            if (!handled && col < 4) {
                QChar fc;
                int fl;
                QString info;
                int ts;
                if (fenceOpen(content, &fc, &fl, &info)) {
                    inCode = true;
                    fenceCh = fc;
                    fenceLen = fl;
                    fenceIndent = col;
                    fenceQuote = q;
                    codeEmitted = false;
                    lang = info;
                    fenceText.clear();
                    stack.clear();
                    lastWasList = false;
                    handled = true;
                } else if (content.trimmed() == u"$$" && !last && closedLater(nl + 1, u"$$")) {
                    // A math block (LaTeX between "$$" lines) is kept as written.
                    inCode = true;
                    fenceCh = u'$';
                    fenceLen = 2;
                    fenceIndent = col;
                    fenceQuote = q;
                    codeEmitted = false;
                    lang = QStringLiteral("latex");
                    fenceText = QStringLiteral("$$");
                    stack.clear();
                    lastWasList = false;
                    handled = true;
                } else if (isRuleLine(content)) {
                    Block b;
                    b.kind = Block::Rule;
                    b.quote = q;
                    out.append(b);
                    stack.clear();
                    lastWasList = false;
                    handled = true;
                } else if (const int h = atxHeading(content, &ts)) {
                    QStringView t = content.mid(ts);
                    while (!t.isEmpty() && (t.back() == u' ' || t.back() == u'\t'))
                        t.chop(1);
                    if (t.endsWith(u'#')) {
                        int j = int(t.size());
                        while (j > 0 && t[j - 1] == u'#')
                            --j;
                        if (j == 0) {
                            t = {};
                        } else if (t[j - 1] == u' ') {
                            t = t.left(j);
                            while (!t.isEmpty() && t.back() == u' ')
                                t.chop(1);
                        }
                    }
                    t = dropLead(t);
                    Block b;
                    b.kind = Block::Heading;
                    b.heading = h;
                    b.quote = q;
                    b.runs = parseInline(t);
                    out.append(b);
                    stack.clear();
                    lastWasList = false;
                    handled = true;
                }
            }
            bool ordered;
            int number = 1, mlen;
            if (!handled && listMarker(content, &ordered, &number, &mlen)) {
                int after = mlen, sp = 0;
                while (after < content.size() && content[after] == u' ' && sp < 5) {
                    ++after;
                    ++sp;
                }
                if (sp > 4) {
                    after = mlen + 1;
                    sp = 1;
                }
                const int contentCol = col + mlen + qMax(sp, 1);
                while (!stack.isEmpty() && col < stack.last().contentCol)
                    stack.removeLast();
                const int level = stack.isEmpty() ? 1 : stack.last().level + 1;
                stack.append({col, contentCol, level});

                QStringView itemText = content.mid(qMin<qsizetype>(after, content.size()));
                Block b;
                b.kind = Block::ListItem;
                b.level = level;
                b.ordered = ordered;
                b.number = number;
                b.quote = q;
                if (!ordered && itemText.size() >= 3 && itemText[0] == u'[' && itemText[2] == u']'
                    && (itemText[1] == u' ' || itemText[1] == u'x' || itemText[1] == u'X')
                    && (itemText.size() == 3 || itemText[3] == u' ')) {
                    b.task = itemText[1] == u' ' ? 0 : 1;
                    itemText = itemText.mid(qMin<qsizetype>(4, itemText.size()));
                }
                b.runs = parseInline(itemText);
                out.append(b);
                lastWasList = true;
                handled = true;
            }
            if (!handled && lastWasList && !stack.isEmpty() && col >= stack.last().contentCol && out.last().quote == q) {
                Block &prev = out.last();
                prev.runs.append({QString(QChar::LineSeparator)});
                prev.runs += parseInline(content);
                handled = true;
            }
            if (!handled) {
                Block b;
                b.quote = q;
                b.runs = parseInline(dropLead(rest));
                out.append(b);
                stack.clear();
                lastWasList = false;
            }
        }

        if (last)
            break;
        pos = nl + 1;
    }
    if (inCode && !codeEmitted) {
        Block b;
        b.kind = Block::CodeLine;
        b.quote = fenceQuote;
        b.lang = lang;
        b.fence = fenceText;
        out.append(b);
    }
    return out;
}

QString serialize(const QList<Block> &blocks)
{
    QStringList lines;
    QVarLengthArray<QPair<int, int>, 8> st; // (level, content width)
    int listContentCol = 0;                  // where the last list item's text starts
    for (int i = 0; i < blocks.size(); ++i) {
        const Block &b = blocks[i];
        const QString qp = b.quote > 0 ? QStringLiteral("> ").repeated(b.quote) : QString();
        if (b.kind != Block::ListItem)
            st.clear();
        switch (b.kind) {
        case Block::CodeLine: {
            QStringList code;
            int j = i;
            while (j < blocks.size() && blocks[j].kind == Block::CodeLine && blocks[j].quote == b.quote
                   && (j == i || blocks[j].lang.isEmpty())) {
                QString t = blocks[j].plainText();
                t.replace(QChar::LineSeparator, u'\n');
                code += t.split(u'\n');
                ++j;
            }
            // A line like the fence itself would end the block early: such a
            // block is written as ordinary code instead.
            const bool fenceInside = std::any_of(code.cbegin(), code.cend(), [&b](const QString &l) {
                const QString t = l.trimmed();
                return t == b.fence || (b.fence == u"---" && t == u"...");
            });
            if (!b.fence.isEmpty() && !fenceInside) {
                // Front matter and math keep their own fences.
                lines << qp + b.fence;
                for (const QString &l : code)
                    lines << qp + l;
                lines << qp + b.fence;
                i = j - 1;
                break;
            }
            // A backtick fence cannot carry backticks in its language: "~~~" then.
            const QChar fc = b.lang.contains(u'`') ? u'~' : u'`';
            QString fence(3, fc);
            for (;;) {
                bool clash = false;
                for (const QString &l : code)
                    clash |= l.trimmed().startsWith(fence);
                if (!clash)
                    break;
                fence += fc;
            }
            // "~~~" + "~x" would read as a longer fence.
            lines << qp + fence + (b.lang.startsWith(fc) ? QStringLiteral(" ") : QString()) + b.lang;
            for (const QString &l : code)
                lines << qp + l;
            lines << qp + fence;
            i = j - 1;
            break;
        }
        case Block::Rule:
            lines << qp + QStringLiteral("---");
            break;
        case Block::Heading: {
            QList<Run> runs;
            for (const QList<Run> &part : splitLines(b.runs)) {
                if (!runs.isEmpty())
                    runs.append({QStringLiteral(" ")});
                runs += part;
            }
            QString t = serializeInline(runs);
            if (t.endsWith(u'#')) {
                // Only "#"s after a space (or alone) close a heading; elsewhere,
                // as at the end of a URL, they are text and stay unescaped.
                int j = int(t.size());
                while (j > 0 && t[j - 1] == u'#')
                    --j;
                if (j == 0 || t[j - 1] == u' ')
                    t.insert(j, u'\\');
            }
            // Spaces around a heading's text are not read back: keep them.
            if (t.endsWith(u' '))
                t[t.size() - 1] = QChar(0x00A0);
            else if (t.endsWith(u'\t'))
                t += QStringLiteral(" #");
            t = keepLeadingSpace(t);
            lines << qp + QString(b.heading, u'#') + (t.isEmpty() ? QString() : u' ' + t);
            break;
        }
        case Block::ListItem: {
            while (!st.isEmpty() && st.last().first >= b.level)
                st.removeLast();
            int indent = 0;
            for (const auto &p : st)
                indent += p.second;
            const QString marker = b.ordered ? QString::number(b.number) + u'.' : QStringLiteral("-");
            const QString task = b.task < 0 ? QString() : (b.task ? QStringLiteral("[x] ") : QStringLiteral("[ ] "));
            const QList<QList<Run>> parts = splitLines(b.runs);
            // "- ---" would be a rule and "- # a" a heading: the text after the
            // marker is escaped like the start of a line.
            QString first = task.isEmpty() ? escapeLineStart(serializeInline(parts[0])) : task + serializeInline(parts[0]);
            QString line = qp + QString(indent, u' ') + marker;
            if (!first.isEmpty())
                line += u' ' + first;
            lines << line;
            const int cont = indent + int(marker.size()) + 1;
            for (int k = 1; k < parts.size(); ++k)
                lines << qp + QString(cont, u' ') + escapeLineStart(serializeInline(parts[k]));
            st.append({b.level, int(marker.size()) + 1});
            listContentCol = cont;
            break;
        }
        case Block::Paragraph: {
            // Right under a list item, a line indented as far as the item's
            // text would join the item. Markdown has no escape for a space,
            // so the first one becomes a no-break space, which looks the same.
            const Block *prev = i > 0 ? &blocks[i - 1] : nullptr;
            const int contentCol = prev && prev->kind == Block::ListItem && prev->quote == b.quote ? listContentCol : -1;
            const bool afterTable = prev && prev->kind == Block::TableRow && prev->quote == b.quote;
            bool first = true;
            for (const QList<Run> &part : splitLines(b.runs)) {
                QString line = escapeLineStart(serializeInline(part));
                // A line with a "|" right under a table would be another row.
                if (first && afterTable)
                    line = escapeOutsideCode(line, u"|", true);
                int chars;
                // A line of only spaces would read back empty.
                const bool blank = !line.isEmpty() && leadingColumns(line, &chars) >= 0 && chars == line.size();
                if (blank || (first && contentCol >= 0 && !line.isEmpty() && leadingColumns(line, &chars) >= contentCol))
                    line = keepLeadingSpace(line);
                else
                    line = protectLead(line);
                first = false;
                lines << qp + line;
            }
            break;
        }
        case Block::TableRow: {
            // The rows up to the next header, padded so the pipes line up.
            int j = i;
            QList<QStringList> rows;
            int cols = int(b.align.size());
            while (j < blocks.size() && blocks[j].kind == Block::TableRow && (j == i || !blocks[j].header)) {
                QStringList cells;
                for (const QList<Run> &c : blocks[j].cells)
                    cells << cellText(c);
                cols = qMax(cols, int(cells.size()));
                rows << cells;
                ++j;
            }
            cols = qMax(cols, 1);
            // A header of "-" cells would itself read as the "| --- |" line.
            QList<int> dummy;
            if (isDelimiterRow(rows[0].join(u'|'), &dummy)) {
                for (QString &c : rows[0]) {
                    if (!c.isEmpty()) {
                        c.prepend(u'\\');
                        break;
                    }
                }
            }
            QList<int> width(cols, 3);
            for (QStringList &r : rows) {
                while (r.size() < cols)
                    r << QString();
                for (int k = 0; k < cols; ++k)
                    width[k] = qMax(width[k], int(r[k].size()));
            }
            auto row = [&](const QStringList &cells) {
                QString l = QStringLiteral("|");
                for (int k = 0; k < cols; ++k)
                    l += u' ' + cells[k].leftJustified(width[k]) + QStringLiteral(" |");
                return l;
            };
            lines << row(rows[0]);
            QString delim = QStringLiteral("|");
            for (int k = 0; k < cols; ++k) {
                const int a = b.align.value(k);
                const int w = width[k];
                QString d = a == 2 ? u':' + QString(w - 2, u'-') + u':'
                          : a == 3 ? QString(w - 1, u'-') + u':'
                          : a == 1 ? u':' + QString(w - 1, u'-')
                                   : QString(w, u'-');
                delim += u' ' + d + QStringLiteral(" |");
            }
            lines << delim;
            for (int r = 1; r < rows.size(); ++r)
                lines << row(rows[r]);
            i = j - 1;
            break;
        }
        }
    }
    // A rule on the first line, with another "---" further down, would read
    // back as front matter: "***" is the same rule.
    if (!blocks.isEmpty() && blocks[0].kind == Block::Rule && blocks[0].quote == 0 && !lines.isEmpty()) {
        const QStringList all = lines.mid(1).join(u'\n').split(u'\n');
        if (std::any_of(all.cbegin(), all.cend(), [](const QString &l) {
                QStringView t = QStringView(l).trimmed();
                while (t.startsWith(u'>'))
                    t = t.mid(1).trimmed();
                return t == u"---" || t == u"...";
            }))
            lines[0] = QStringLiteral("***");
    }
    return lines.join(u'\n');
}

// ============================================================================

QColor linkColor() { return QColor(0x3d, 0x86, 0xe6); }
QColor codeForeground() { return QColor(0xeb, 0x57, 0x57); }
QColor mathColor() { return QColor(0x9b, 0x6b, 0xd6); }

int headingSizeAdjustment(int level)
{
    static constexpr int adj[] = {3, 2, 1, 1, 0, 0};
    return adj[qBound(1, level, 6) - 1];
}

int headingTopMargin(int level)
{
    static constexpr int m[] = {14, 12, 10, 8, 6, 6};
    return m[qBound(1, level, 6) - 1];
}

bool isOrderedStyle(int style)
{
    return style <= QTextListFormat::ListDecimal && style >= QTextListFormat::ListUpperRoman;
}

int bulletStyleForLevel(int level)
{
    static constexpr QTextListFormat::Style styles[] = {
        QTextListFormat::ListDisc, QTextListFormat::ListCircle, QTextListFormat::ListSquare};
    return styles[(qMax(1, level) - 1) % 3];
}

int listStart(const QTextList *list)
{
    const QTextListFormat f = list->format();
    return f.hasProperty(kListStartProp) ? f.intProperty(kListStartProp) : 1;
}

void setListStart(QTextListFormat &f, int number)
{
    // Set by id: Qt 6.6 names it and draws it; older Qt still keeps it, so
    // the number survives saving there too.
    f.setProperty(kListStartProp, number);
}

QTextList *adjacentList(const QTextBlock &from, int level, bool ordered, bool forward)
{
    for (QTextBlock b = from; b.isValid(); b = forward ? b.next() : b.previous()) {
        QTextList *l = b.textList();
        if (!l)
            return nullptr;
        const int ind = l->format().indent();
        if (ind == level)
            return isOrderedStyle(l->format().style()) == ordered ? l : nullptr;
        if (ind < level)
            return nullptr;
    }
    return nullptr;
}

bool isCodeFormat(const QTextCharFormat &f)
{
    return f.boolProperty(InlineCodeProp) || f.fontFixedPitch();
}

QTextCharFormat headingCharFormat(int level)
{
    QTextCharFormat f;
    f.setProperty(QTextFormat::FontSizeAdjustment, headingSizeAdjustment(level));
    f.setFontWeight(level <= 4 ? QFont::Bold : QFont::DemiBold);
    return f;
}

QTextCharFormat codeCharFormat(const Style &style)
{
    QTextCharFormat f;
    if (!style.monoFamilies.isEmpty())
        f.setFontFamilies(style.monoFamilies);
    f.setFontFixedPitch(true);
    f.setFontStyleHint(QFont::Monospace);
    return f;
}

QTextCharFormat linkCharFormat(const QString &href)
{
    QTextCharFormat f;
    f.setAnchor(true);
    f.setAnchorHref(href);
    f.setFontUnderline(true);
    f.setForeground(linkColor());
    return f;
}

QTextCharFormat runFormat(const Run &run, const QTextCharFormat &base, const Style &style)
{
    QTextCharFormat f = base;
    if (run.flags & Bold) {
        f.setFontWeight(QFont::Bold);
        f.setProperty(BoldProp, true);
    }
    if (run.flags & Italic)
        f.setFontItalic(true);
    if (run.flags & Strike)
        f.setFontStrikeOut(true);
    if (run.flags & Raw) {
        f.setProperty(RawProp, true);
        RawKind kind;
        if (rawSpanAt(run.text, 0, &kind) == run.text.size() && kind != RawKind::None) {
            // Shown as what they are; only colour and underline, which are
            // not written as Markdown.
            f.setProperty(RawStyleProp, true);
            f.setForeground(kind == RawKind::Math ? mathColor() : linkColor());
            if (kind == RawKind::WikiLink)
                f.setFontUnderline(true);
        }
    }
    if (run.flags & Code) {
        f.merge(codeCharFormat(style));
        f.setProperty(InlineCodeProp, true);
        f.setForeground(codeForeground());
    }
    if (!run.href.isEmpty())
        f.merge(linkCharFormat(run.href));
    return f;
}

QTextImageFormat imageFormat(const QString &source, const QString &alt)
{
    QTextImageFormat f;
    f.setName(source);
    f.setProperty(ImageAltProp, alt);
    f.setToolTip(alt.isEmpty() ? source : alt);
    // Never wider than the page (Qt 6.8+; older versions ignore it).
    f.setProperty(0x5015 /* QTextFormat::ImageMaxWidth */, QTextLength(QTextLength::PercentageLength, 100));
    return f;
}

void insertRun(QTextCursor &cursor, const Run &run, const QTextCharFormat &base, const Style &style)
{
    if (!(run.flags & Image)) {
        cursor.insertText(run.text, runFormat(run, base, style));
        return;
    }
    QTextCharFormat f = runFormat({QString(), run.flags & EmphasisMask, QString()}, base, style);
    f.merge(imageFormat(run.href, run.text));
    cursor.insertImage(f.toImageFormat());
}

int lineHeightFor(const QTextBlock &block, int lineHeight)
{
    return block.text().contains(QChar::ObjectReplacementCharacter) ? qMin(lineHeight, 100) : lineHeight;
}

QTextBlockFormat blockFormat(const Block &b, const Style &style)
{
    QTextBlockFormat f;
    const bool image = std::any_of(b.runs.cbegin(), b.runs.cend(), [](const Run &r) { return r.flags & Image; });
    f.setLineHeight(image ? qMin(style.lineHeight, 100) : style.lineHeight, QTextBlockFormat::ProportionalHeight);
    switch (b.kind) {
    case Block::Heading:
        f.setHeadingLevel(b.heading);
        f.setTopMargin(headingTopMargin(b.heading));
        f.setBottomMargin(4);
        break;
    case Block::CodeLine:
        f.setProperty(CodeBlockProp, true);
        if (!b.lang.isEmpty())
            f.setProperty(CodeLangProp, b.lang);
        if (!b.fence.isEmpty())
            f.setProperty(CodeFenceProp, b.fence);
        f.setLineHeight(115, QTextBlockFormat::ProportionalHeight);
        break;
    case Block::Rule:
        f.setProperty(QTextFormat::BlockTrailingHorizontalRulerWidth,
                      QTextLength(QTextLength::PercentageLength, 100));
        break;
    case Block::ListItem:
        if (b.task >= 0)
            f.setMarker(b.task ? QTextBlockFormat::MarkerType::Checked : QTextBlockFormat::MarkerType::Unchecked);
        break;
    case Block::Paragraph:
    case Block::TableRow:
        break;
    }
    if (b.quote > 0) {
        f.setProperty(QTextFormat::BlockQuoteLevel, b.quote);
        // Arabic or Hebrew quotes are indented from the right, where they start.
        if (b.kind != Block::CodeLine && b.plainText().isRightToLeft())
            f.setRightMargin(18 * b.quote);
        else
            f.setLeftMargin(18 * b.quote);
    }
    if (b.kind == Block::CodeLine) {
        f.setLeftMargin(f.leftMargin() + 12);
        f.setRightMargin(12);
    }
    return f;
}

QTextCharFormat blockCharFormat(const Block &b, const Style &style)
{
    if (b.kind == Block::Heading)
        return headingCharFormat(b.heading);
    if (b.kind == Block::CodeLine)
        return codeCharFormat(style);
    return {};
}

QList<Block> extract(const QTextBlock &first, const QTextBlock &last)
{
    QList<Block> out;
    for (QTextBlock blk = first; blk.isValid(); blk = blk.next()) {
        if (QTextTable *t = tableAt(blk)) {
            const QList<Block> rows = tableRows(t);
            if (!rows.isEmpty()) {
                // The whole table at once; carry on after its last cell.
                out += rows;
                const QTextBlock end = t->document()->findBlock(t->lastPosition());
                const bool lastInside = last.position() >= t->firstPosition() && last.position() <= t->lastPosition();
                blk = end;
                if (lastInside)
                    break;
                if (blk == last)
                    break;
                continue;
            }
        }
        out.append(blockFrom(blk));
        if (blk == last)
            break;
    }
    return out;
}

QList<Block> extract(const QTextDocument *doc)
{
    QList<Block> out = extract(doc->firstBlock(), doc->lastBlock());
    // A table at the very start or end of the document always has an empty
    // line before or after it in a QTextDocument; it is not part of the text.
    const QTextBlock first = doc->firstBlock(), last = doc->lastBlock();
    if (out.size() > 1 && first.length() <= 1 && tableAt(first.next()) && out.first().kind == Block::Paragraph
        && out.first().runs.isEmpty() && out.first().quote == 0)
        out.removeFirst();
    if (out.size() > 1 && last.length() <= 1 && last.previous().isValid() && tableAt(last.previous()) && !tableAt(last)
        && out.last().kind == Block::Paragraph && out.last().runs.isEmpty() && out.last().quote == 0)
        out.removeLast();
    return out;
}

QTextTable *tableAt(const QTextBlock &block)
{
    return block.isValid() ? QTextCursor(block).currentTable() : nullptr;
}

bool isTableHeaderLine(QStringView line, QStringList *cells)
{
    const QStringView t = line.trimmed();
    if (t.size() < 3 || !t.startsWith(u'|') || !t.endsWith(u'|'))
        return false;
    const QStringList c = splitTableRow(t);
    bool any = false;
    for (const QString &x : c)
        any |= !x.isEmpty();
    if (!any)
        return false;
    if (cells)
        *cells = c;
    return true;
}

void formatTableCell(QTextTable *t, int row, int column, const Style &style)
{
    const QTextTableCell cell = t->cellAt(row, column);
    if (!cell.isValid())
        return;
    const int align = t->cellAt(0, column).firstCursorPosition().blockFormat().intProperty(ColumnAlignProp);
    QTextCharFormat cf;
    if (row == 0) {
        cf.setFontWeight(QFont::Bold);
        QTextTableCellFormat cellf = cell.format().toTableCellFormat();
        cellf.setBackground(QColor(128, 128, 128, 30));
        QTextTableCell(cell).setFormat(cellf);
    }
    for (QTextBlock b = cell.firstCursorPosition().block(); b.isValid() && b.position() <= cell.lastPosition(); b = b.next()) {
        QTextCursor c(b);
        QTextBlockFormat bf = blockFormat(Block(), style);
        bf.setAlignment(cellAlignment(align));
        if (row == 0)
            bf.setProperty(ColumnAlignProp, align);
        c.setBlockFormat(bf);
        c.setBlockCharFormat(cf);
    }
}

QTextTable *insertTable(QTextCursor &c, const QList<Block> &rows, const Style &style)
{
    if (rows.isEmpty())
        return nullptr;
    int cols = int(rows.first().align.size());
    for (const Block &r : rows)
        cols = qMax(cols, int(r.cells.size()));
    cols = qMax(cols, 1);
    QTextTableFormat tf;
    tf.setBorder(1);
    tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    tf.setBorderBrush(QColor(128, 128, 128, 110));
    tf.setBorderCollapse(true);
    tf.setCellPadding(6);
    tf.setCellSpacing(0);
    tf.setHeaderRowCount(1);
    tf.setTopMargin(6);
    tf.setBottomMargin(6);
    QTextTable *t = c.insertTable(int(rows.size()), cols, tf);
    for (int k = 0; k < cols; ++k) {
        QTextCursor h = t->cellAt(0, k).firstCursorPosition();
        QTextBlockFormat bf = h.blockFormat();
        bf.setProperty(ColumnAlignProp, rows.first().align.value(k));
        h.setBlockFormat(bf);
    }
    for (int r = 0; r < rows.size(); ++r) {
        for (int k = 0; k < cols; ++k) {
            formatTableCell(t, r, k, style);
            QTextCursor cc = t->cellAt(r, k).firstCursorPosition();
            const QTextCharFormat base = cc.blockCharFormat();
            for (const Run &run : rows[r].cells.value(k)) {
                if (run.text == QString(QChar::LineSeparator))
                    cc.insertText(run.text, base);
                else
                    insertRun(cc, run, base, style);
            }
        }
    }
    return t;
}

void build(QTextCursor &c, const QList<Block> &blocks, const Style &style, bool reuseCurrentBlock)
{
    if (blocks.isEmpty())
        return;
    QVarLengthArray<QTextList *, 8> lists; // index = level - 1
    const QTextBlock before = reuseCurrentBlock ? c.block().previous() : c.block();
    const QTextBlock afterBlk = c.block().next();
    bool contiguousFromStart = true;

    bool reuse = reuseCurrentBlock; // the block under the cursor takes the next block
    for (int i = 0; i < blocks.size(); ++i) {
        const Block &b = blocks[i];
        if (b.kind == Block::TableRow) {
            // A table goes in right after the current block; the empty block
            // Qt leaves after it takes whatever comes next.
            int j = i + 1;
            while (j < blocks.size() && blocks[j].kind == Block::TableRow && !blocks[j].header)
                ++j;
            if (reuse) {
                if (QTextList *l = c.currentList())
                    l->remove(c.block());
                c.setBlockFormat(blockFormat(Block(), style));
                c.setBlockCharFormat(QTextCharFormat());
            }
            c.movePosition(QTextCursor::EndOfBlock);
            QTextTable *t = insertTable(c, blocks.mid(i, j - i), style);
            c = t->lastCursorPosition();
            c.movePosition(QTextCursor::NextBlock);
            if (QTextList *l = c.currentList())
                l->remove(c.block());
            c.setBlockFormat(blockFormat(Block(), style));
            c.setBlockCharFormat(QTextCharFormat());
            reuse = true;
            lists.clear();
            contiguousFromStart = false;
            i = j - 1;
            continue;
        }
        const QTextBlockFormat bf = blockFormat(b, style);
        const QTextCharFormat cf = blockCharFormat(b, style);
        if (reuse) {
            if (QTextList *l = c.currentList())
                l->remove(c.block());
            c.setBlockFormat(bf);
            c.setBlockCharFormat(cf);
            reuse = false;
        } else {
            c.insertBlock(bf, cf);
        }
        if (b.kind == Block::ListItem) {
            const int L = qBound(1, b.level, 9);
            if (lists.size() > L)
                lists.resize(L);
            while (lists.size() < L)
                lists.append(nullptr);
            QTextList *&lst = lists[L - 1];
            if (lst && isOrderedStyle(lst->format().style()) == b.ordered) {
                lst->add(c.block());
            } else {
                QTextList *adj = !lst && contiguousFromStart ? adjacentList(before, L, b.ordered, false) : nullptr;
                if (adj) {
                    adj->add(c.block());
                    lst = adj;
                } else {
                    QTextListFormat lf;
                    lf.setStyle(QTextListFormat::Style(b.ordered ? int(QTextListFormat::ListDecimal) : bulletStyleForLevel(L)));
                    lf.setIndent(L);
                    if (b.ordered && b.number != 1)
                        setListStart(lf, b.number);
                    lst = c.createList(lf);
                }
            }
        } else {
            lists.clear();
            contiguousFromStart = false;
        }
        for (const Run &r : b.runs)
            insertRun(c, r, cf, style);
    }

    // Join a list that continues right after the inserted range.
    if (afterBlk.isValid()) {
        if (QTextList *nextL = afterBlk.textList()) {
            const int lvl = nextL->format().indent();
            if (lvl >= 1 && lvl <= lists.size() && lists[lvl - 1] && lists[lvl - 1] != nextL
                && isOrderedStyle(lists[lvl - 1]->format().style()) == isOrderedStyle(nextL->format().style())) {
                QTextList *into = lists[lvl - 1];
                QList<QTextBlock> items;
                for (int k = 0; k < nextL->count(); ++k)
                    items.append(nextL->item(k));
                for (const QTextBlock &it : items)
                    into->add(it);
            }
        }
    }
}

void load(QTextDocument *doc, QStringView markdown, const Style &style)
{
    const bool undo = doc->isUndoRedoEnabled();
    doc->setUndoRedoEnabled(false);
    doc->clear();
    QTextCursor c(doc);
    QList<Block> blocks = parse(markdown);
    if (blocks.isEmpty())
        blocks.append(Block());
    build(c, blocks, style, true);
    doc->setUndoRedoEnabled(undo);
    doc->setModified(false);
}

QString save(const QTextDocument *doc)
{
    return serialize(extract(doc));
}

void replaceBlocks(QTextDocument *doc, int firstBlock, int lastBlock, const QList<Block> &blocks, const Style &style)
{
    const QTextBlock first = doc->findBlockByNumber(firstBlock);
    const QTextBlock last = doc->findBlockByNumber(lastBlock);
    if (!first.isValid() || !last.isValid())
        return;
    QTextCursor c(doc);
    const QTextBlock prev = first.previous();
    if (prev.isValid()) {
        // Remove from the end of the previous block so the block after the
        // range keeps its own format.
        c.setPosition(prev.position() + prev.length() - 1);
        c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        build(c, blocks, style, false);
    } else {
        c.setPosition(first.position());
        c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        build(c, blocks.isEmpty() ? QList<Block>{Block()} : blocks, style, true);
    }
}

} // namespace md
