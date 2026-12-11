#include "syntax.h"
#include "mdcodec.h"
#include "spell.h"
#include "textops.h"

#include <QSet>
#include <QTextBlock>

namespace syntax {
namespace {

enum Engine { Generic, Markup, Css, Json, Yaml, Ini, Diff, Latex };

enum Flag : unsigned {
    NoCase = 1u << 0,         // keywords are case-insensitive
    HashPreproc = 1u << 1,    // "#include" lines
    PascalTypes = 1u << 2,    // Capitalised identifiers are types
    Annotations = 1u << 3,    // @Override, @decorator
    DollarVars = 1u << 4,     // $name, ${name}
    BacktickMulti = 1u << 5,  // `template` strings that span lines
    BacktickLine = 1u << 6,   // `quoted` on a single line
    Triple = 1u << 7,         // """text blocks"""
    TripleSingle = 1u << 8,   // '''text blocks'''
    NoSingleQuote = 1u << 9,  // ' does not start a string
    HashWordStart = 1u << 10, // # opens a comment only after whitespace
    RubyLike = 1u << 11,      // @ivar, :symbol
    PercentVars = 1u << 12,   // %name%, %%i
    DashIdents = 1u << 13,    // Get-ChildItem, -Force
    RustLike = 1u << 14,      // 'lifetime, macro!, #[attr]
    StringPrefix = 1u << 15,  // r"", f"", b"", @"", $""
    NoEscapes = 1u << 16,     // backslash does not escape
    PhpTags = 1u << 17,       // <?php ?>
};

struct Def {
    const char *id, *name, *aliases;
    Engine engine;
    unsigned flags;
    const char *keywords, *types, *constants, *builtins;
    const char *lineComments, *blockOpen, *blockClose;
};

constexpr unsigned CFamily = PascalTypes | StringPrefix;

const char kCKeywords[] = "auto break case const continue default do else enum extern for goto if inline register restrict "
                          "return sizeof static struct switch typedef union volatile while";
const char kCTypes[] = "char double float int long short signed unsigned void bool size_t ssize_t ptrdiff_t intptr_t uintptr_t "
                       "int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t wchar_t FILE _Bool _Complex";
const char kJsKeywords[] = "as async await break case catch class const continue debugger default delete do else export extends "
                           "finally for from function get if import in instanceof let new of return set static super switch "
                           "this throw try typeof var void while with yield";

// Sorted by display name: this is also the order of the language menu.
const Def kDefs[] = {
    {"bash", "Bash", "sh shell zsh fish shellscript console terminal", Generic, DollarVars | BacktickLine | HashWordStart,
     "if then else elif fi for while until do done case esac in function select time return local export readonly declare "
     "typeset unset shift break continue exit trap source alias",
     "", "true false",
     "echo printf cd pwd read test eval exec set ls cat grep sed awk find mkdir rm cp mv chmod chown sudo kill sleep "
     "curl wget tar git apt dnf pacman yay brew npm make",
     "#", "", ""},
    {"batch", "Batch", "bat cmd dos", Generic, NoCase | PercentVars | NoEscapes | NoSingleQuote,
     "echo set if else goto call exit for in do not exist defined errorlevel setlocal endlocal pause cls cd start shift "
     "equ neq lss leq gtr geq choice title",
     "", "on off nul", "", ":: rem", "", ""},
    {"c", "C", "h", Generic, HashPreproc | StringPrefix, kCKeywords, kCTypes, "NULL true false", "printf malloc free memcpy strlen", "//",
     "/*", "*/"},
    {"cpp", "C++", "c++ cc cxx hpp hh hxx h++ ino", Generic, HashPreproc | CFamily,
     "alignas alignof and asm auto break case catch class concept const consteval constexpr constinit const_cast continue "
     "co_await co_return co_yield decltype default delete do dynamic_cast else enum explicit export extern final for "
     "friend goto if inline mutable namespace new noexcept not operator or override private protected public register "
     "reinterpret_cast requires return sizeof static static_assert static_cast struct switch template this thread_local "
     "throw try typedef typeid typename union using virtual volatile while xor",
     "char char8_t char16_t char32_t double float int long short signed unsigned void bool size_t wchar_t int8_t int16_t "
     "int32_t int64_t uint8_t uint16_t uint32_t uint64_t std string vector map",
     "nullptr NULL true false", "cout cin cerr endl printf move make_unique make_shared", "//", "/*", "*/"},
    {"csharp", "C#", "cs c# dotnet", Generic, HashPreproc | CFamily | Triple,
     "abstract as async await base break case catch checked class const continue default delegate do else enum event "
     "explicit extern finally fixed for foreach get global goto if implicit in init interface internal is lock nameof "
     "namespace new operator out override params partial private protected public readonly record ref required return "
     "sealed set sizeof stackalloc static struct switch this throw try typeof unchecked unsafe using value var virtual "
     "volatile when where while with yield",
     "bool byte sbyte char decimal double float int uint nint nuint long ulong short ushort object string void dynamic",
     "true false null", "Console", "//", "/*", "*/"},
    {"css", "CSS", "scss less sass stylus", Css, 0, "", "", "", "", "", "", ""},
    {"dart", "Dart", "flutter", Generic, CFamily | Annotations | Triple | TripleSingle | DollarVars,
     "abstract as assert async await base break case catch class const continue covariant default deferred do else enum "
     "export extends extension external factory final finally for get hide if implements import in interface is late "
     "library mixin new on operator part required rethrow return sealed set show static super switch sync this throw try "
     "typedef var when while with yield",
     "int double num String bool List Map Set Future Stream Object dynamic void", "true false null", "print", "//", "/*",
     "*/"},
    {"diff", "Diff", "patch", Diff, 0, "", "", "", "", "", "", ""},
    {"dockerfile", "Dockerfile", "docker containerfile", Generic, NoCase | DollarVars,
     "from run cmd label expose env add copy entrypoint volume user workdir arg onbuild stopsignal healthcheck shell as "
     "maintainer",
     "", "", "", "#", "", ""},
    {"go", "Go", "golang", Generic, BacktickMulti,
     "break case chan const continue default defer else fallthrough for func go goto if import interface map package range "
     "return select struct switch type var",
     "bool byte complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string uint uint8 uint16 uint32 "
     "uint64 uintptr any",
     "true false nil iota", "append cap clear close copy delete len make max min new panic print println recover", "//",
     "/*", "*/"},
    {"html", "HTML", "htm xhtml vue svelte", Markup, 0, "", "", "", "", "", "", ""},
    {"ini", "INI / TOML", "toml cfg conf properties editorconfig desktop env", Ini, 0, "", "", "", "", "", "", ""},
    {"java", "Java", "jsp", Generic, CFamily | Annotations | Triple,
     "abstract assert break case catch class const continue default do else enum extends final finally for goto if "
     "implements import instanceof interface native new non-sealed package permits private protected public record return "
     "sealed static strictfp super switch synchronized this throw throws transient try var volatile while yield",
     "boolean byte char double float int long short void", "true false null", "System", "//", "/*", "*/"},
    {"javascript", "JavaScript", "js jsx mjs cjs node", Generic, PascalTypes | BacktickMulti, kJsKeywords, "",
     "true false null undefined NaN Infinity",
     "console window document Math JSON Object Array String Number Boolean Promise Date Map Set require module exports "
     "process",
     "//", "/*", "*/"},
    {"json", "JSON", "jsonc json5 geojson webmanifest", Json, 0, "", "", "", "", "", "", ""},
    {"kotlin", "Kotlin", "kt kts", Generic, CFamily | Annotations | Triple | DollarVars,
     "abstract actual annotation as break by catch class companion const constructor continue crossinline data do else "
     "enum expect external final finally for fun get if import in infix init inline inner interface internal is lateinit "
     "noinline object open operator out override package private protected public reified return sealed set super "
     "suspend tailrec this throw try typealias val var vararg when where while",
     "Int Long Short Byte Double Float Boolean Char String Unit Any Nothing", "true false null", "println print listOf "
     "mapOf setOf mutableListOf",
     "//", "/*", "*/"},
    {"latex", "LaTeX", "tex math katex", Latex, 0, "", "", "", "", "", "", ""},
    {"lua", "Lua", "luau", Generic, 0,
     "and break do else elseif end for function goto if in local not or repeat return then until while", "",
     "true false nil", "print pairs ipairs require table string math type tostring tonumber setmetatable pcall error",
     "--", "--[[", "]]"},
    {"php", "PHP", "php3 php4 php5 php8", Generic, DollarVars | PhpTags | PascalTypes,
     "abstract and array as break callable case catch class clone const continue declare default do echo else elseif "
     "empty enddeclare endfor endforeach endif endswitch endwhile enum extends final finally fn for foreach function "
     "global goto if implements include include_once instanceof insteadof interface isset list match namespace new or "
     "print private protected public readonly require require_once return static switch throw trait try unset use var "
     "while xor yield",
     "int float bool string void mixed object iterable never", "true false null TRUE FALSE NULL", "", "// #", "/*", "*/"},
    {"powershell", "PowerShell", "ps1 pwsh ps psm1 psd1", Generic, NoCase | DollarVars | DashIdents | NoEscapes,
     "begin break catch class continue data define do dynamicparam else elseif end enum exit filter finally for foreach "
     "from function hidden if in param process return static switch throw trap try until using var while",
     "", "", "", "#", "<#", "#>"},
    {"python", "Python", "py py3 python3 gyp pyw", Generic, PascalTypes | Annotations | Triple | TripleSingle | StringPrefix,
     "and as assert async await break case class continue def del elif else except finally for from global if import in "
     "is lambda match nonlocal not or pass raise return self try while with yield",
     "int float str bool list dict set tuple bytes object complex", "True False None",
     "print len range open type isinstance super enumerate zip map filter sorted sum min max abs input repr iter next "
     "getattr setattr hasattr",
     "#", "", ""},
    {"r", "R", "rscript", Generic, 0, "if else repeat while function for in next break return library require", "",
     "TRUE FALSE NULL NA Inf NaN", "print paste c list data.frame", "#", "", ""},
    {"ruby", "Ruby", "rb gemfile rake", Generic, RubyLike,
     "BEGIN END alias and begin break case class def defined do else elsif end ensure for if in module next not or redo "
     "rescue retry return self super then undef unless until when while yield",
     "", "true false nil", "puts print require require_relative attr_accessor attr_reader private protected public lambda "
     "proc raise",
     "#", "", ""},
    {"rust", "Rust", "rs", Generic, CFamily | RustLike,
     "as async await break const continue crate dyn else enum extern fn for if impl in let loop match mod move mut pub "
     "ref return self Self static struct super trait type unsafe use where while",
     "i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize f32 f64 bool char str", "true false None Some Ok Err", "", "//",
     "/*", "*/"},
    {"sql", "SQL", "mysql postgresql postgres psql sqlite plsql tsql mssql mariadb", Generic, NoCase | BacktickLine | NoEscapes,
     "add all alter and as asc begin between by case check column commit constraint create cross database declare default "
     "delete desc distinct drop else end exists foreign from full function group having if in index inner insert into is "
     "join key left like limit not null offset on or order outer primary procedure recursive references replace return "
     "returns right rollback select set table then top transaction trigger truncate union unique update use values view "
     "when where with",
     "int integer bigint smallint tinyint varchar nvarchar char text date datetime timestamp time boolean bool float real "
     "double decimal numeric serial blob uuid json jsonb",
     "true false", "count sum avg min max cast coalesce now concat lower upper length round", "--", "/*", "*/"},
    {"swift", "Swift", "", Generic, CFamily | Annotations | Triple,
     "actor any associatedtype async await break case catch class continue convenience default defer deinit do dynamic else "
     "enum extension fallthrough fileprivate final for func guard if import in init inout internal is lazy let mutating "
     "nonmutating open operator override private protocol public repeat required rethrows return self Self some static "
     "struct subscript super switch throw throws try typealias unowned var weak where while",
     "Int Double Float Bool String Character Array Dictionary Set Optional Void Any", "true false nil", "print", "//", "/*",
     "*/"},
    {"typescript", "TypeScript", "ts tsx mts cts deno", Generic, PascalTypes | BacktickMulti | Annotations,
     "abstract as async await break case catch class const continue debugger declare default delete do else enum export "
     "extends finally for from function get if implements import in infer instanceof interface is keyof let module "
     "namespace new of override private protected public readonly return satisfies set static super switch this throw "
     "try type typeof var void while with yield",
     "string number boolean any unknown never object symbol bigint", "true false null undefined NaN Infinity",
     "console window document Math JSON Object Array Promise Date Map Set Record Partial require process", "//", "/*",
     "*/"},
    {"xml", "XML", "svg xaml plist xsl xslt rss atom csproj axml resx", Markup, 0, "", "", "", "", "", "", ""},
    {"yaml", "YAML", "yml", Yaml, 0, "", "", "", "", "", "", ""},
};

struct Lang {
    QString id, name;
    QStringList aliases;
    Engine engine;
    unsigned flags;
    QSet<QString> keywords, types, constants, builtins;
    QStringList lineComments;
    QString blockOpen, blockClose;
};

QSet<QString> words(const char *s, bool lower)
{
    QSet<QString> out;
    for (const QString &w : QString::fromLatin1(s).split(u' ', Qt::SkipEmptyParts))
        out.insert(lower ? w.toLower() : w);
    return out;
}

const QList<Lang> &langs()
{
    static const QList<Lang> list = [] {
        QList<Lang> l;
        for (const Def &d : kDefs) {
            const bool lower = d.flags & NoCase;
            Lang g;
            g.id = QString::fromLatin1(d.id);
            g.name = QString::fromUtf8(d.name);
            g.aliases = QString::fromUtf8(d.aliases).split(u' ', Qt::SkipEmptyParts);
            g.engine = d.engine;
            g.flags = d.flags;
            g.keywords = words(d.keywords, lower);
            g.types = words(d.types, lower);
            g.constants = words(d.constants, lower);
            g.builtins = words(d.builtins, lower);
            g.lineComments = QString::fromLatin1(d.lineComments).split(u' ', Qt::SkipEmptyParts);
            g.blockOpen = QString::fromLatin1(d.blockOpen);
            g.blockClose = QString::fromLatin1(d.blockClose);
            l.append(g);
        }
        return l;
    }();
    return list;
}

// --- Scanning helpers --------------------------------------------------------

using Out = QList<Span>;

inline void add(Out *out, int a, int b, Kind k)
{
    if (b > a && k != Plain)
        out->append({a, b - a, k});
}

inline bool identStart(QChar c) { return c.isLetter() || c == u'_'; }
inline bool identChar(QChar c) { return c.isLetterOrNumber() || c == u'_'; }

// Index just past the closing quote, or -1 when the line ends first.
int scanString(QStringView s, int i, QChar q, bool escapes)
{
    for (int j = i + 1; j < s.size(); ++j) {
        if (escapes && s[j] == u'\\') {
            ++j;
            continue;
        }
        if (s[j] == q)
            return j + 1;
    }
    return -1;
}

// Index just past `delim` searching from `from`, or -1.
int findClose(QStringView s, int from, QStringView delim, bool escapes)
{
    for (int j = from; j + delim.size() <= s.size(); ++j) {
        if (escapes && s[j] == u'\\') {
            ++j;
            continue;
        }
        if (s.mid(j, delim.size()) == delim)
            return j + int(delim.size());
    }
    return -1;
}

int scanNumber(QStringView s, int i)
{
    const int n = int(s.size());
    int j = i;
    if (s[j] == u'0' && j + 1 < n && QStringView(u"xXbBoO").contains(s[j + 1])) {
        j += 2;
        while (j < n && (s[j].isLetterOrNumber() || s[j] == u'_'))
            ++j;
        return j;
    }
    while (j < n && (s[j].isDigit() || s[j] == u'_'))
        ++j;
    if (j + 1 < n && s[j] == u'.' && s[j + 1].isDigit()) {
        ++j;
        while (j < n && (s[j].isDigit() || s[j] == u'_'))
            ++j;
    }
    if (j < n && (s[j] == u'e' || s[j] == u'E')) {
        int k = j + 1;
        if (k < n && (s[k] == u'+' || s[k] == u'-'))
            ++k;
        if (k < n && s[k].isDigit()) {
            j = k;
            while (j < n && s[j].isDigit())
                ++j;
        }
    }
    while (j < n && s[j].isLetter()) // 1.5f, 10L, 2m, 3px...
        ++j;
    return j;
}

bool hasLower(QStringView w)
{
    for (QChar c : w)
        if (c.isLower())
            return true;
    return false;
}

bool isAllCaps(QStringView w)
{
    bool letter = false;
    for (QChar c : w) {
        if (c.isLower())
            return false;
        letter |= c.isLetter();
    }
    return letter;
}

bool isOperator(QChar c) { return QStringView(u"+-*/%=<>!&|^~?:").contains(c); }

const QString kDelims[] = {QStringLiteral("`"), QStringLiteral("\"\"\""), QStringLiteral("'''")};

// State values for the generic scanner.
enum { InComment = 1, InString = 2 };

int scanGeneric(const Lang &L, QStringView s, int state, Out *out)
{
    static const QSet<QString> fnDecl = {QStringLiteral("def"), QStringLiteral("fn"), QStringLiteral("func"),
                                         QStringLiteral("function"), QStringLiteral("fun"), QStringLiteral("sub")};
    static const QSet<QString> typeDecl = {QStringLiteral("class"), QStringLiteral("struct"), QStringLiteral("interface"),
                                           QStringLiteral("enum"), QStringLiteral("trait"), QStringLiteral("type"),
                                           QStringLiteral("record"), QStringLiteral("union"), QStringLiteral("protocol"),
                                           QStringLiteral("extension"), QStringLiteral("object"), QStringLiteral("module")};
    const int n = int(s.size());
    const bool esc = !(L.flags & NoEscapes);
    const auto cs = (L.flags & NoCase) ? Qt::CaseInsensitive : Qt::CaseSensitive;
    int i = 0;

    if (state == InComment) {
        const int e = findClose(s, 0, L.blockClose, false);
        if (e < 0) {
            add(out, 0, n, Comment);
            return InComment;
        }
        add(out, 0, e, Comment);
        i = e;
    } else if ((state & 0xf) == InString) {
        const int d = (state >> 4) & 3;
        const int e = findClose(s, 0, kDelims[d], esc);
        if (e < 0) {
            add(out, 0, n, String);
            return state;
        }
        add(out, 0, e, String);
        i = e;
    }

    int decl = 0; // 1: a function name follows, 2: a type name follows
    bool lineStart = i == 0;
    while (i < n) {
        const QChar c = s[i];
        if (c.isSpace()) {
            ++i;
            continue;
        }
        const QStringView rest = s.mid(i);
        if (!L.blockOpen.isEmpty() && rest.startsWith(L.blockOpen)) {
            const int e = findClose(s, i + int(L.blockOpen.size()), L.blockClose, false);
            if (e < 0) {
                add(out, i, n, Comment);
                return InComment;
            }
            add(out, i, e, Comment);
            i = e;
            continue;
        }
        bool comment = false;
        for (const QString &t : L.lineComments) {
            if (!rest.startsWith(t, cs))
                continue;
            if (t[0].isLetter() && ((i > 0 && identChar(s[i - 1])) || (i + t.size() < n && identChar(s[i + t.size()]))))
                continue;
            if (t == u"#" && (L.flags & HashWordStart) && i > 0 && !s[i - 1].isSpace())
                continue;
            comment = true;
            break;
        }
        if (comment) {
            add(out, i, n, Comment);
            return 0;
        }
        if (lineStart && c == u'#' && (L.flags & HashPreproc)) {
            add(out, i, n, Meta);
            return 0;
        }
        lineStart = false;

        if ((L.flags & PhpTags) && (rest.startsWith(u"<?php") || rest.startsWith(u"<?=") || rest.startsWith(u"?>"))) {
            const int len = rest.startsWith(u"<?php") ? 5 : rest.startsWith(u"<?=") ? 3 : 2;
            add(out, i, i + len, Meta);
            i += len;
            continue;
        }
        if ((L.flags & RustLike) && c == u'#' && i + 1 < n && (s[i + 1] == u'[' || s[i + 1] == u'!')) {
            const int close = int(s.indexOf(u']', i));
            const int e = close < 0 ? n : close + 1;
            add(out, i, e, Meta);
            i = e;
            continue;
        }
        if (((L.flags & Triple) && rest.startsWith(u"\"\"\"")) || ((L.flags & TripleSingle) && rest.startsWith(u"'''"))) {
            const int d = c == u'"' ? 1 : 2;
            const int e = findClose(s, i + 3, kDelims[d], esc);
            if (e < 0) {
                add(out, i, n, String);
                return InString | (d << 4);
            }
            add(out, i, e, String);
            i = e;
            continue;
        }
        if (c == u'`' && (L.flags & (BacktickMulti | BacktickLine))) {
            const int e = findClose(s, i + 1, kDelims[0], esc);
            if (e < 0) {
                add(out, i, n, String);
                return (L.flags & BacktickMulti) ? InString : 0;
            }
            add(out, i, e, String);
            i = e;
            continue;
        }
        if (c == u'\'' && (L.flags & RustLike) && !(i + 2 < n && s[i + 2] == u'\'') && !(i + 1 < n && s[i + 1] == u'\\')) {
            // 'a' and '\n' are characters; 'a with no closing quote is a lifetime.
            int e = i + 1;
            while (e < n && identChar(s[e]))
                ++e;
            add(out, i, e, Meta);
            i = e;
            continue;
        }
        if (c == u'"' || (c == u'\'' && !(L.flags & NoSingleQuote))) {
            int e = scanString(s, i, c, esc);
            if (e < 0)
                e = n;
            add(out, i, e, String);
            i = e;
            continue;
        }
        if ((L.flags & StringPrefix) && (c == u'@' || c == u'$')) {
            int q = i + 1;
            if (q < n && (s[q] == u'@' || s[q] == u'$') && s[q] != c)
                ++q;
            if (q < n && s[q] == u'"') {
                int e = scanString(s, q, u'"', !rest.left(q - i).contains(u'@'));
                if (e < 0)
                    e = n;
                add(out, i, e, String);
                i = e;
                continue;
            }
        }
        if (c.isDigit() || (c == u'.' && i + 1 < n && s[i + 1].isDigit())) {
            const int e = scanNumber(s, i);
            add(out, i, e, Number);
            i = e;
            continue;
        }
        if ((L.flags & DollarVars) && c == u'$' && i + 1 < n) {
            int e = i + 1;
            if (s[e] == u'{') {
                const int close = int(s.indexOf(u'}', e));
                e = close < 0 ? n : close + 1;
            } else if (identStart(s[e])) {
                while (e < n && identChar(s[e]))
                    ++e;
            } else if (s[e].isDigit() || QStringView(u"@#?*!$-").contains(s[e])) {
                ++e;
            }
            if (e > i + 1) {
                add(out, i, e, Variable);
                i = e;
                continue;
            }
        }
        if ((L.flags & PercentVars) && c == u'%' && i + 1 < n) {
            int e = -1;
            if (s[i + 1] == u'%' && i + 2 < n && identChar(s[i + 2])) {
                e = i + 3;
            } else if (s[i + 1].isDigit() || s[i + 1] == u'~') {
                e = i + 2;
                while (e < n && s[e].isLetterOrNumber())
                    ++e;
            } else {
                const int close = int(s.indexOf(u'%', i + 1));
                if (close > i + 1 && !s.mid(i + 1, close - i - 1).contains(u' '))
                    e = close + 1;
            }
            if (e > 0) {
                add(out, i, e, Variable);
                i = e;
                continue;
            }
        }
        if ((L.flags & RubyLike) && c == u'@') {
            int e = i + 1;
            if (e < n && s[e] == u'@')
                ++e;
            if (e < n && identStart(s[e])) {
                while (e < n && identChar(s[e]))
                    ++e;
                add(out, i, e, Variable);
                i = e;
                continue;
            }
        }
        if ((L.flags & RubyLike) && c == u':' && i + 1 < n && identStart(s[i + 1])
            && (i == 0 || (s[i - 1] != u':' && !identChar(s[i - 1])))) {
            int e = i + 1;
            while (e < n && identChar(s[e]))
                ++e;
            add(out, i, e, Constant);
            i = e;
            continue;
        }
        if ((L.flags & Annotations) && c == u'@' && i + 1 < n && identStart(s[i + 1])) {
            int e = i + 1;
            while (e < n && (identChar(s[e]) || s[e] == u'.'))
                ++e;
            add(out, i, e, Meta);
            i = e;
            continue;
        }
        const bool dashWord = (L.flags & DashIdents) && c == u'-' && i + 1 < n && s[i + 1].isLetter()
            && (i == 0 || s[i - 1].isSpace() || s[i - 1] == u'(');
        if (identStart(c) || dashWord) {
            int e = i + 1;
            while (e < n && (identChar(s[e]) || ((L.flags & DashIdents) && s[e] == u'-' && e + 1 < n && s[e + 1].isLetter())))
                ++e;
            const QStringView w = s.mid(i, e - i);
            if ((L.flags & StringPrefix) && e < n && (s[e] == u'"' || s[e] == u'\'') && w.size() <= 2) {
                bool prefix = true;
                for (QChar p : w)
                    prefix &= QStringView(u"rRbBfFuUL").contains(p);
                if (prefix) {
                    int se = scanString(s, e, s[e], esc && !w.contains(u'r', Qt::CaseInsensitive));
                    if (se < 0)
                        se = n;
                    add(out, i, se, String);
                    i = se;
                    continue;
                }
            }
            const QString key = (L.flags & NoCase) ? w.toString().toLower() : w.toString();
            Kind k = Plain;
            int nextDecl = 0;
            if (dashWord) {
                k = Operator; // PowerShell -eq, -Force
            } else if (L.keywords.contains(key)) {
                k = Keyword;
                nextDecl = fnDecl.contains(key) ? 1 : typeDecl.contains(key) ? 2 : 0;
            } else if (L.types.contains(key)) {
                k = Type;
            } else if (L.constants.contains(key)) {
                k = Constant;
            } else if (decl == 1) {
                k = Function;
            } else if (decl == 2) {
                k = Type;
            } else {
                int j = e;
                while (j < n && s[j] == u' ')
                    ++j;
                if (j < n && s[j] == u'(') {
                    k = Function;
                } else if ((L.flags & RustLike) && j < n && s[j] == u'!' && !(j + 1 < n && s[j + 1] == u'=')) {
                    k = Meta; // println!
                    e = j + 1;
                } else if (L.builtins.contains(key)) {
                    k = Function;
                } else if ((L.flags & DashIdents) && w.contains(u'-')) {
                    k = Function; // Get-ChildItem
                } else if ((L.flags & PascalTypes) && w[0].isUpper() && hasLower(w)) {
                    k = Type;
                } else if (w.size() > 1 && isAllCaps(w)) {
                    k = Constant;
                }
            }
            decl = nextDecl;
            add(out, i, e, k);
            i = e;
            continue;
        }
        decl = 0;
        if (isOperator(c))
            add(out, i, i + 1, Operator);
        ++i;
    }
    return 0;
}

// --- HTML / XML ------------------------------------------------------------------

enum { MText, MComment, MTag, MDouble, MSingle, MCdata };

int scanMarkup(QStringView s, int state, Out *out)
{
    const int n = int(s.size());
    int i = 0;
    while (i < n) {
        switch (state) {
        case MComment:
        case MCdata: {
            const int e = findClose(s, i, state == MComment ? u"-->" : u"]]>", false);
            const Kind k = state == MComment ? Comment : String;
            if (e < 0) {
                add(out, i, n, k);
                return state;
            }
            add(out, i, e, k);
            i = e;
            state = MText;
            break;
        }
        case MDouble:
        case MSingle: {
            const int e = int(s.indexOf(state == MDouble ? u'"' : u'\'', i));
            if (e < 0) {
                add(out, i, n, String);
                return state;
            }
            add(out, i, e + 1, String);
            i = e + 1;
            state = MTag;
            break;
        }
        case MTag: {
            const QChar c = s[i];
            if (c.isSpace() || c == u'=') {
                ++i;
            } else if (c == u'>') {
                ++i;
                state = MText;
            } else if ((c == u'/' || c == u'?') && i + 1 < n && s[i + 1] == u'>') {
                i += 2;
                state = MText;
            } else if (c == u'"' || c == u'\'') {
                const int e = int(s.indexOf(c, i + 1));
                if (e < 0) {
                    add(out, i, n, String);
                    return c == u'"' ? MDouble : MSingle;
                }
                add(out, i, e + 1, String);
                i = e + 1;
            } else {
                int e = i;
                while (e < n && !s[e].isSpace() && !QStringView(u"=>/\"'").contains(s[e]))
                    ++e;
                if (e == i)
                    e = i + 1;
                add(out, i, e, Attribute);
                i = e;
            }
            break;
        }
        default: {
            const QChar c = s[i];
            if (c == u'&') {
                int e = i + 1;
                while (e < n && e - i < 12 && (s[e].isLetterOrNumber() || s[e] == u'#'))
                    ++e;
                if (e < n && s[e] == u';') {
                    add(out, i, e + 1, Constant);
                    i = e + 1;
                } else {
                    ++i;
                }
            } else if (c == u'<') {
                const QStringView rest = s.mid(i);
                if (rest.startsWith(u"<!--")) {
                    const int e = findClose(s, i + 4, u"-->", false);
                    if (e < 0) {
                        add(out, i, n, Comment);
                        return MComment;
                    }
                    add(out, i, e, Comment);
                    i = e;
                } else if (rest.startsWith(u"<![CDATA[")) {
                    add(out, i, i + 9, Meta);
                    i += 9;
                    state = MCdata;
                } else if (rest.startsWith(u"<!") || rest.startsWith(u"<?")) {
                    int j = i + 2;
                    while (j < n && identChar(s[j]))
                        ++j;
                    add(out, i, j, Meta);
                    i = j;
                    state = MTag;
                } else {
                    int j = i + 1;
                    if (j < n && s[j] == u'/')
                        ++j;
                    if (j < n && identStart(s[j])) {
                        int e = j;
                        while (e < n && (identChar(s[e]) || s[e] == u':' || s[e] == u'-' || s[e] == u'.'))
                            ++e;
                        add(out, j, e, Tag);
                        i = e;
                        state = MTag;
                    } else {
                        ++i;
                    }
                }
            } else {
                ++i;
            }
        }
        }
    }
    return state;
}

// --- CSS, SCSS, Less -------------------------------------------------------------

int scanCss(QStringView s, int state, Out *out)
{
    const int n = int(s.size());
    int depth = (state >> 4) & 0xf;
    bool comment = state & 1;
    bool value = false, property = false;
    // A "{" later on the line means a selector, not a declaration.
    const bool selectorLine = s.contains(u'{');
    int i = 0;
    while (i < n) {
        if (comment) {
            const int e = findClose(s, i, u"*/", false);
            if (e < 0) {
                add(out, i, n, Comment);
                return 1 | (depth << 4);
            }
            add(out, i, e, Comment);
            i = e;
            comment = false;
            continue;
        }
        const QChar c = s[i];
        const QStringView rest = s.mid(i);
        if (c.isSpace()) {
            ++i;
        } else if (rest.startsWith(u"/*")) {
            comment = true;
            add(out, i, i + 2, Comment);
            i += 2;
        } else if (rest.startsWith(u"//")) {
            add(out, i, n, Comment);
            break;
        } else if (c == u'"' || c == u'\'') {
            int e = scanString(s, i, c, true);
            if (e < 0)
                e = n;
            add(out, i, e, String);
            i = e;
        } else if (c == u'{' || c == u'}' || c == u';') {
            if (c == u'{')
                depth = qMin(15, depth + 1);
            else if (c == u'}')
                depth = qMax(0, depth - 1);
            value = property = false;
            ++i;
        } else if (c == u'@' || c == u'!') {
            int e = i + 1;
            while (e < n && (identChar(s[e]) || s[e] == u'-'))
                ++e;
            add(out, i, e, Keyword);
            i = e;
        } else if (c == u'$' || (c == u'-' && i + 1 < n && s[i + 1] == u'-')) {
            int e = i + (c == u'$' ? 1 : 2);
            while (e < n && (identChar(s[e]) || s[e] == u'-'))
                ++e;
            add(out, i, e, Variable);
            property = !value;
            i = e;
        } else if (c == u'#') {
            int e = i + 1;
            while (e < n && (identChar(s[e]) || s[e] == u'-'))
                ++e;
            add(out, i, e, value ? Number : Type);
            i = e;
        } else if (c.isDigit() || ((c == u'.' || c == u'-' || c == u'+') && i + 1 < n && s[i + 1].isDigit() && value)) {
            int e = i + 1;
            while (e < n && (s[e].isDigit() || s[e] == u'.'))
                ++e;
            while (e < n && (s[e].isLetter() || s[e] == u'%'))
                ++e;
            add(out, i, e, Number);
            i = e;
        } else if (c == u'.' && !value && i + 1 < n && (identStart(s[i + 1]) || s[i + 1] == u'-')) {
            int e = i + 1;
            while (e < n && (identChar(s[e]) || s[e] == u'-'))
                ++e;
            add(out, i, e, Type);
            i = e;
        } else if (c == u':') {
            if (property && !value) {
                value = true;
                ++i;
                continue;
            }
            int e = i + 1;
            if (e < n && s[e] == u':')
                ++e;
            const int st = e;
            while (e < n && (identChar(s[e]) || s[e] == u'-'))
                ++e;
            add(out, i, e > st ? e : i + 1, e > st ? Meta : Plain);
            i = qMax(e, i + 1);
        } else if (identStart(c) || c == u'-') {
            int e = i + 1;
            while (e < n && (identChar(s[e]) || s[e] == u'-'))
                ++e;
            int j = e;
            while (j < n && s[j] == u' ')
                ++j;
            Kind k = Plain;
            if (j < n && s[j] == u'(') {
                k = Function;
            } else if (value) {
                k = Plain;
            } else if (depth > 0 && j < n && s[j] == u':' && !selectorLine) {
                k = Attribute;
                property = true;
            } else {
                k = Tag;
            }
            add(out, i, e, k);
            i = e;
        } else {
            ++i;
        }
    }
    return (comment ? 1 : 0) | (depth << 4);
}

// --- JSON ------------------------------------------------------------------------

int scanJson(QStringView s, int state, Out *out)
{
    const int n = int(s.size());
    int i = 0;
    if (state == InComment) {
        const int e = findClose(s, 0, u"*/", false);
        if (e < 0) {
            add(out, 0, n, Comment);
            return InComment;
        }
        add(out, 0, e, Comment);
        i = e;
    }
    while (i < n) {
        const QChar c = s[i];
        const QStringView rest = s.mid(i);
        if (rest.startsWith(u"//")) {
            add(out, i, n, Comment);
            break;
        }
        if (rest.startsWith(u"/*")) {
            const int e = findClose(s, i + 2, u"*/", false);
            if (e < 0) {
                add(out, i, n, Comment);
                return InComment;
            }
            add(out, i, e, Comment);
            i = e;
        } else if (c == u'"' || c == u'\'') {
            int e = scanString(s, i, c, true);
            if (e < 0)
                e = n;
            int j = e;
            while (j < n && s[j].isSpace())
                ++j;
            add(out, i, e, j < n && s[j] == u':' ? Attribute : String);
            i = e;
        } else if (c.isDigit() || (c == u'-' && i + 1 < n && s[i + 1].isDigit())) {
            const int e = scanNumber(s, c == u'-' ? i + 1 : i);
            add(out, i, e, Number);
            i = e;
        } else if (identStart(c)) {
            int e = i + 1;
            while (e < n && identChar(s[e]))
                ++e;
            const QStringView w = s.mid(i, e - i);
            add(out, i, e, (w == u"true" || w == u"false" || w == u"null") ? Constant : Plain);
            i = e;
        } else {
            ++i;
        }
    }
    return 0;
}

// --- YAML and INI / TOML: one line at a time ------------------------------------

bool isNumberWord(QStringView v)
{
    bool ok = false;
    (void)v.toDouble(&ok);
    if (!ok)
        (void)v.toLongLong(&ok, 0);
    return ok;
}

bool isConstantWord(QStringView v)
{
    static const QSet<QString> words = {
        QStringLiteral("true"), QStringLiteral("false"), QStringLiteral("yes"), QStringLiteral("no"),
        QStringLiteral("on"), QStringLiteral("off"), QStringLiteral("null"), QStringLiteral("~"),
        QStringLiteral("none"), QStringLiteral("nan"), QStringLiteral("inf")};
    return words.contains(v.toString().toLower());
}

// Scalar values after a key: strings, numbers, constants and trailing comments.
void scanValue(QStringView s, int i, Out *out, bool yaml, bool bareStrings)
{
    const int n = int(s.size());
    while (i < n) {
        const QChar c = s[i];
        if (c.isSpace() || QStringView(u"[]{},=").contains(c)) {
            ++i;
            continue;
        }
        if ((c == u'#' || (!yaml && c == u';')) && (i == 0 || s[i - 1].isSpace())) {
            add(out, i, n, Comment);
            return;
        }
        if (c == u'"' || c == u'\'') {
            int e = scanString(s, i, c, c == u'"');
            if (e < 0)
                e = n;
            add(out, i, e, String);
            i = e;
            continue;
        }
        if (yaml && (c == u'&' || c == u'*' || c == u'!') && i + 1 < n && !s[i + 1].isSpace()) {
            int e = i + 1;
            while (e < n && !s[e].isSpace())
                ++e;
            add(out, i, e, c == u'!' ? Meta : Variable);
            i = e;
            continue;
        }
        if (yaml && (c == u'|' || c == u'>')) {
            add(out, i, i + 1, Operator);
            ++i;
            continue;
        }
        int e = i;
        while (e < n && !(e > i && s[e] == u'#' && s[e - 1].isSpace()) && !QStringView(u",]}").contains(s[e])
               && !(!yaml && s[e].isSpace()))
            ++e;
        int t = e;
        while (t > i && s[t - 1].isSpace())
            --t;
        const QStringView v = s.mid(i, t - i);
        add(out, i, t, isNumberWord(v) ? Number : isConstantWord(v) ? Constant : bareStrings ? String : Plain);
        i = qMax(e, i + 1);
    }
}

int scanYaml(QStringView s, Out *out)
{
    const int n = int(s.size());
    if (s.startsWith(u"---") || s.startsWith(u"...")) {
        add(out, 0, n, Meta);
        return 0;
    }
    int i = 0;
    while (i < n && s[i].isSpace())
        ++i;
    while (i < n && s[i] == u'-' && (i + 1 == n || s[i + 1] == u' ')) {
        add(out, i, i + 1, Operator);
        ++i;
        while (i < n && s[i].isSpace())
            ++i;
    }
    if (i < n && s[i] == u'#') {
        add(out, i, n, Comment);
        return 0;
    }
    int keyEnd = -1;
    if (i < n && (s[i] == u'"' || s[i] == u'\'')) {
        const int e = scanString(s, i, s[i], s[i] == u'"');
        if (e > 0 && e < n && s[e] == u':')
            keyEnd = e;
    } else {
        for (int j = i; j < n; ++j) {
            if ((s[j] == u'#' && j > 0 && s[j - 1].isSpace()) || (j == i && QStringView(u"[]{}\"'|>&*!").contains(s[j])))
                break;
            if (s[j] == u':' && (j + 1 == n || s[j + 1].isSpace())) {
                keyEnd = j;
                break;
            }
        }
    }
    if (keyEnd > i) {
        add(out, i, keyEnd, Attribute);
        add(out, keyEnd, keyEnd + 1, Operator);
        i = keyEnd + 1;
    }
    scanValue(s, i, out, true, true);
    return 0;
}

int scanIni(QStringView s, Out *out)
{
    const int n = int(s.size());
    int i = 0;
    while (i < n && s[i].isSpace())
        ++i;
    if (i == n)
        return 0;
    if (s[i] == u';' || s[i] == u'#') {
        add(out, i, n, Comment);
        return 0;
    }
    if (s[i] == u'[') {
        const int close = int(s.lastIndexOf(u']'));
        const int e = close < i ? n : close + 1;
        add(out, i, e, Type);
        scanValue(s, e, out, false, false);
        return 0;
    }
    int eq = int(s.indexOf(u'=', i));
    if (eq < 0)
        eq = int(s.indexOf(u':', i));
    if (eq < 0) {
        scanValue(s, i, out, false, false); // continuation of a TOML array
        return 0;
    }
    int k = eq;
    while (k > i && s[k - 1].isSpace())
        --k;
    add(out, i, k, Attribute);
    add(out, eq, eq + 1, Operator);
    scanValue(s, eq + 1, out, false, false);
    return 0;
}

// LaTeX (math blocks): \commands, % comments, numbers, braces and ^ _.
int scanLatex(QStringView s, Out *out)
{
    const int n = int(s.size());
    for (int i = 0; i < n;) {
        const QChar c = s[i];
        if (c == u'%') {
            add(out, i, n, Comment);
            break;
        }
        if (c == u'\\') {
            int k = i + 1;
            while (k < n && s[k].isLetter())
                ++k;
            if (k == i + 1 && k < n)
                ++k; // \{ \, \\ ...
            add(out, i, k, Keyword);
            i = k;
        } else if (c.isDigit()) {
            int k = i;
            while (k < n && (s[k].isDigit() || s[k] == u'.'))
                ++k;
            add(out, i, k, Number);
            i = k;
        } else if (QStringView(u"{}[]^_&=+-<>").contains(c)) {
            add(out, i, i + 1, Operator);
            ++i;
        } else {
            ++i;
        }
    }
    return 0;
}

int scanDiff(QStringView s, Out *out)
{
    const int n = int(s.size());
    if (s.startsWith(u"+++") || s.startsWith(u"---") || s.startsWith(u"@@"))
        add(out, 0, n, Meta);
    else if (s.startsWith(u"diff ") || s.startsWith(u"index "))
        add(out, 0, n, Keyword);
    else if (s.startsWith(u'+') || s.startsWith(u'>'))
        add(out, 0, n, Inserted);
    else if (s.startsWith(u'-') || s.startsWith(u'<'))
        add(out, 0, n, Deleted);
    return 0;
}

} // namespace

Palette palette(bool dark)
{
    Palette p;
    auto set = [&p](Kind k, QRgb rgb) { p.colors[k] = QColor(rgb); };
    if (dark) {
        set(Keyword, 0xc678dd);
        set(Type, 0xe5c07b);
        set(String, 0x98c379);
        set(Number, 0xd19a66);
        set(Comment, 0x7f848e);
        set(Function, 0x61afef);
        set(Meta, 0x56b6c2);
        set(Constant, 0xd19a66);
        set(Variable, 0xe06c75);
        set(Tag, 0xe06c75);
        set(Attribute, 0xd19a66);
        set(Operator, 0x56b6c2);
        set(Inserted, 0x98c379);
        set(Deleted, 0xe06c75);
    } else {
        set(Keyword, 0xa626a4);
        set(Type, 0xa86c00);
        set(String, 0x408a3f);
        set(Number, 0x986801);
        set(Comment, 0x8e9099);
        set(Function, 0x3a6fd8);
        set(Meta, 0x0184bc);
        set(Constant, 0x986801);
        set(Variable, 0xd2413a);
        set(Tag, 0xd2413a);
        set(Attribute, 0x986801);
        set(Operator, 0x0184bc);
        set(Inserted, 0x408a3f);
        set(Deleted, 0xd2413a);
    }
    return p;
}

int languageCount() { return int(langs().size()); }

QString languageId(int lang)
{
    return lang >= 0 && lang < languageCount() ? langs()[lang].id : QString();
}

QString languageName(int lang)
{
    return lang >= 0 && lang < languageCount() ? langs()[lang].name : QString();
}

int findLanguage(QStringView fence)
{
    // Info strings may carry attributes: "python title=x", "{.js}".
    QStringView f = fence.trimmed();
    if (f.startsWith(u'{'))
        f = f.mid(1);
    if (f.startsWith(u'.'))
        f = f.mid(1);
    for (qsizetype k = 0; k < f.size(); ++k) {
        if (f[k].isSpace() || f[k] == u'{' || f[k] == u'}' || f[k] == u',') {
            f = f.left(k);
            break;
        }
    }
    if (f.isEmpty())
        return -1;
    const QList<Lang> &l = langs();
    for (int i = 0; i < l.size(); ++i) {
        if (f.compare(l[i].id, Qt::CaseInsensitive) == 0 || f.compare(l[i].name, Qt::CaseInsensitive) == 0)
            return i;
        for (const QString &a : l[i].aliases)
            if (f.compare(a, Qt::CaseInsensitive) == 0)
                return i;
    }
    return -1;
}

QString displayName(QStringView fence)
{
    const int i = findLanguage(fence);
    return i >= 0 ? languageName(i) : fence.trimmed().toString();
}

int highlightLine(int lang, QStringView line, int state, QList<Span> *out)
{
    if (lang < 0 || lang >= languageCount())
        return 0;
    const Lang &L = langs()[lang];
    switch (L.engine) {
    case Markup:
        return scanMarkup(line, state, out);
    case Css:
        return scanCss(line, state, out);
    case Json:
        return scanJson(line, state, out);
    case Yaml:
        return scanYaml(line, out);
    case Ini:
        return scanIni(line, out);
    case Diff:
        return scanDiff(line, out);
    case Latex:
        return scanLatex(line, out);
    case Generic:
        break;
    }
    return scanGeneric(L, line, state, out);
}

} // namespace syntax

// ============================================================================

Highlighter::Highlighter(QTextDocument *doc)
    : QSyntaxHighlighter(doc)
{
}

void Highlighter::setOptions(bool spell, const syntax::Palette &palette)
{
    bool changed = spell != m_spell;
    for (int k = 0; k < syntax::KindCount; ++k)
        changed |= m_colors[k] != palette.colors[k];
    if (!changed)
        return;
    m_spell = spell;
    for (int k = 0; k < syntax::KindCount; ++k) {
        m_colors[k] = palette.colors[k];
        QTextCharFormat f;
        if (m_colors[k].isValid())
            f.setForeground(m_colors[k]);
        if (k == syntax::Comment)
            f.setFontItalic(true);
        m_formats[k] = f;
    }
    rehighlight();
}

void Highlighter::highlightBlock(const QString &text)
{
    const QTextBlock blk = currentBlock();
    const QTextBlockFormat bf = blk.blockFormat();
    if (!bf.boolProperty(md::CodeBlockProp)) {
        setCurrentBlockState(-1);
        if (m_spell && !text.isEmpty()) {
            QTextCharFormat bad;
            bad.setUnderlineStyle(QTextCharFormat::SpellCheckUnderline);
            bad.setUnderlineColor(QColor(0xe0, 0x40, 0x40));
            for (const auto &[start, len] : SpellChecker::instance()->misspelled(blk, text))
                setFormat(start, len, bad);
        }
        return;
    }

    // Block state: language + 2 in the high bits, the scanner state below.
    int lang, inner = 0;
    const int prev = previousBlockState();
    if (ops::continuesCodeGroup(blk) && prev >= 0x10000) {
        lang = (prev >> 16) - 2;
        inner = prev & 0xffff;
    } else {
        lang = syntax::findLanguage(bf.stringProperty(md::CodeLangProp));
    }
    int next = 0;
    if (lang >= 0) {
        QList<syntax::Span> spans;
        next = syntax::highlightLine(lang, text, inner, &spans);
        for (const syntax::Span &sp : std::as_const(spans))
            setFormat(sp.start, sp.length, m_formats[sp.kind]);
    }
    setCurrentBlockState(((lang + 2) << 16) | (next & 0xffff));
}
