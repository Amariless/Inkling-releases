#include "editor.h"
#include "mdcodec.h"
#include "textops.h"
#include "spell.h"
#include "syntax.h"

#include <QTemporaryDir>
#include <QFile>
#include <QSignalSpy>
#include <QTextLayout>
#include <QTextDocumentFragment>

#include <QTest>
#include <QRandomGenerator>
#include <QScrollBar>
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QTextBlock>
#include <QTextList>
#include <QPlainTextDocumentLayout>
#include <QElapsedTimer>
#include <QTextTable>
#include <QFile>

class TestInkling : public QObject
{
    Q_OBJECT

    md::Style style;
    EditorConfig cfg;

    QTextDocument *newDoc(const QString &md = {})
    {
        auto *d = new QTextDocument(this);
        d->setDocumentMargin(20);
        md::load(d, md, style);
        return d;
    }
    RichEditor *newEditor(QTextDocument *d)
    {
        auto *e = new RichEditor(d);
        e->applyConfig(cfg);
        e->resize(500, 400);
        e->show();
        e->setFocus();
        return e;
    }
    static void type(QWidget *w, const QString &s) { QTest::keyClicks(w, s); }
    static void key(QWidget *w, Qt::Key k, Qt::KeyboardModifiers m = Qt::NoModifier) { QTest::keyClick(w, k, m); }

private Q_SLOTS:
    void initTestCase()
    {
        style.monoFamilies = {QStringLiteral("monospace")};
        cfg.style = style;
        cfg.font = QFont(QStringLiteral("Sans"), 11);
    }

    void pastingAListOnAListItem_data()
    {
        QTest::addColumn<QString>("doc");
        QTest::addColumn<bool>("atStart");
        QTest::addColumn<QString>("mime");
        QTest::addColumn<QString>("clip");
        QTest::addColumn<QString>("result");
        QTest::newRow("from Inkling") << "- uno\n- " << false << "text/markdown" << "- a\n- b" << "- uno\n- a\n- b";
        QTest::newRow("plain text") << "- uno\n- " << false << "text/plain" << "- a\n- b" << "- uno\n- a\n- b";
        QTest::newRow("blank line first") << "- uno\n- " << false << "text/plain" << "\n- a\n- b\n" << "- uno\n- a\n- b";
        QTest::newRow("numbered on a bullet") << "- uno\n- " << false << "text/plain" << "1. a\n2. b" << "- uno\n1. a\n2. b";
        QTest::newRow("web list") << "- uno\n- " << false << "text/html" << "<ul><li>a</li><li>b</li></ul>" << "- uno\n- a\n- b";
        QTest::newRow("after an item's text") << "- uno\n- dos" << false << "text/markdown" << "- a\n- b" << "- uno\n- dosa\n- b";
        QTest::newRow("inside a sentence") << "hola mundo" << true << "text/plain" << "- a" << "\\- ahola mundo";
        QTest::newRow("no markdown") << "hola" << false << "text/plain" << "5 * 3 = 15" << "hola5 * 3 = 15";
    }

    void pastingAListOnAListItem()
    {
        QFETCH(QString, doc);
        QFETCH(bool, atStart);
        QFETCH(QString, mime);
        QFETCH(QString, clip);
        QFETCH(QString, result);
        auto *d = newDoc(doc);
        auto *e = newEditor(d);
        QTextCursor c(d->lastBlock());
        if (!atStart)
            c.movePosition(QTextCursor::EndOfBlock);
        e->setTextCursor(c);
        auto *m = new QMimeData;
        if (mime == u"text/html") {
            m->setHtml(clip);
        } else {
            m->setText(clip);
            if (mime == u"text/markdown")
                m->setData(mime, clip.toUtf8());
        }
        QGuiApplication::clipboard()->setMimeData(m);
        e->paste();
        QCOMPARE(md::save(d), result);
        if (!atStart && doc.endsWith(u' ')) // the caret ends after what was pasted
            QCOMPARE(e->textCursor().position(), d->characterCount() - 1);
        delete e;
    }

    void tablesRoundTrip_data()
    {
        QTest::addColumn<QString>("source");
        QTest::addColumn<QString>("expected");
        QTest::newRow("padded") << QStringLiteral("| a | b |\n|---|---|\n| 1 | 2 |")
                                << QStringLiteral("| a   | b   |\n| --- | --- |\n| 1   | 2   |");
        QTest::newRow("alignment") << QStringLiteral("| x | y | z |\n|:--|:-:|--:|\n| 1 | 2 | 3 |")
                                   << QStringLiteral("| x   | y   | z   |\n| :-- | :-: | --: |\n| 1   | 2   | 3   |");
        QTest::newRow("escaped pipe") << QStringLiteral("| a \\| b | c |\n| --- | --- |\n| 1 | 2 |")
                                      << QStringLiteral("| a \\| b | c   |\n| ------ | --- |\n| 1      | 2   |");
        QTest::newRow("between text") << QStringLiteral("hola\n\n| a |\n| --- |\n| 1 |\n\nadios")
                                      << QStringLiteral("hola\n\n| a   |\n| --- |\n| 1   |\n\nadios");
    }

    void tablesRoundTrip()
    {
        QFETCH(QString, source);
        QFETCH(QString, expected);
        auto *d = newDoc(source);
        QVERIFY(md::tableAt(d->findBlockByNumber(1)) || md::tableAt(d->findBlockByNumber(3)));
        QCOMPARE(md::save(d), expected);
        QCOMPARE(md::save(newDoc(expected)), expected);
    }

    void tableKeys()
    {
        auto *d = newDoc(QStringLiteral("| a | b |\n|---|---|\n| 1 | 2 |"));
        auto *e = newEditor(d);
        e->setTextCursor(md::tableAt(d->findBlockByNumber(1))->cellAt(0, 0).lastCursorPosition());
        for (int i = 0; i < 4; ++i)
            key(e, Qt::Key_Tab); // the last Tab adds a row
        QTextTable *t = e->textCursor().currentTable();
        QVERIFY(t);
        QCOMPARE(t->rows(), 3);
        QCOMPARE(t->cellAt(e->textCursor()).row(), 2);
        type(e, QStringLiteral("x"));
        key(e, Qt::Key_Return);
        type(e, QStringLiteral("- y")); // no list inside a cell
        QCOMPARE(md::save(d), QStringLiteral("| a   | b   |\n| --- | --- |\n| 1   | 2   |\n| x   |     |\n| - y |     |"));
        key(e, Qt::Key_Return, Qt::ControlModifier);
        type(e, QStringLiteral("fuera"));
        QVERIFY(!e->textCursor().currentTable());
        QVERIFY(md::save(d).endsWith(QStringLiteral("|\nfuera")) || md::save(d).endsWith(QStringLiteral("|\n\nfuera")));
        delete e;
    }

    void typingARowMakesATable()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("| a | b |"));
        key(e, Qt::Key_Return);
        QVERIFY(e->textCursor().currentTable());
        type(e, QStringLiteral("z"));
        QCOMPARE(md::save(d), QStringLiteral("| a   | b   |\n| --- | --- |\n| z   |     |"));
        e->undo();
        e->undo();
        QCOMPARE(md::save(d), QStringLiteral("| a | b |"));
        delete e;
    }

    void tableCommands()
    {
        auto *d = newDoc(QStringLiteral("hola"));
        auto *e = newEditor(d);
        QTextCursor c(d);
        c.movePosition(QTextCursor::End);
        e->setTextCursor(c);
        e->insertTable();
        type(e, QStringLiteral("h"));
        QCOMPARE(md::save(d), QStringLiteral("hola\n| h   |     |     |\n| --- | --- | --- |\n|     |     |     |"));
        delete e;

        d = newDoc(QStringLiteral("a\n\nb"));
        e = newEditor(d);
        e->setTextCursor(QTextCursor(d->findBlockByNumber(1)));
        e->insertTable(2, 2);
        QCOMPARE(md::tableAt(d->findBlockByNumber(1))->columns(), 2);
        e->tableInsertColumn(true);
        e->tableAlignColumn(3);
        e->tableInsertRow(true);
        QCOMPARE(md::save(d), QStringLiteral("a\n|     |     |     |\n| --- | --: | --- |\n|     |     |     |\n|     |     |     |\n\nb"));
        e->setTextCursor(md::tableAt(d->findBlockByNumber(1))->cellAt(0, 0).firstCursorPosition());
        e->tableRemoveRow(); // the next row becomes the header and keeps the alignment
        QTextCursor tc = e->textCursor();
        QVERIFY(tc.currentTable() && tc.currentTable()->cellAt(tc).isValid());
        e->tableRemoveColumn();
        QCOMPARE(md::save(d), QStringLiteral("a\n|     |     |\n| --: | --- |\n|     |     |\n\nb"));
        e->tableRemove();
        QCOMPARE(md::save(d), QStringLiteral("a\nb"));
        delete e;
    }

    void roundTrip_data()
    {
        QTest::addColumn<QString>("text");
        QTest::newRow("mixed") << QStringLiteral(
            "# Título\nTexto **negrita** y *cursiva* y ~~tachado~~ y `code`.\n- uno\n- dos\n  - anidado\n"
            "1. a\n2. b\n- [ ] tarea\n- [x] hecha\n> cita\n---\n```cpp\nint x;\n\n```\nfin [link](http://a.com) http://b.com");
        QTest::newRow("escapes") << QStringLiteral("\\# no heading\n\\- no list\n1\\. no ol\na\\*b");
        QTest::newRow("nested emphasis") << QStringLiteral("***bold italic*** **a *b* c**");
        QTest::newRow("empty") << QString();
        QTest::newRow("trailing newline") << QStringLiteral("linea\n");
        QTest::newRow("ordered start") << QStringLiteral("3. tres\n4. cuatro");
        QTest::newRow("deep list") << QStringLiteral("- a\n  - b\n    - c\n- d");
        QTest::newRow("mixed nesting") << QStringLiteral("1. a\n   - b\n2. c");
        QTest::newRow("quote list") << QStringLiteral("> - a\n> - b");
        QTest::newRow("snake") << QStringLiteral("2 * 3 snake_case_name");
        QTest::newRow("code with fence") << QStringLiteral("````\n```\n````");
        QTest::newRow("image") << QStringLiteral("Un ![gato gris](img/gato.png) aquí");
        QTest::newRow("two images") << QStringLiteral("![a](x.png)![a](x.png)");
        QTest::newRow("bold image") << QStringLiteral("**![a](x.png) y texto**");
        QTest::newRow("image path with spaces") << QStringLiteral("![](<mis fotos/a b.png>)");
        QTest::newRow("image alt brackets") << QStringLiteral("![a \\[1\\]](x.png)");
        QTest::newRow("titled image") << QStringLiteral("![a](x.png \"Un título\")");
        QTest::newRow("titled link") << QStringLiteral("[a](http://x.org \"t\") y más");
        QTest::newRow("not an image") << QStringLiteral("di!\\[no](x)");
        QTest::newRow("bang before link") << QStringLiteral("hey\\![link](http://a.com)");
        QTest::newRow("image in table") << QStringLiteral("| ![a](x.png) | b                         |\n| ----------- | ------------------------- |\n| c           | ![d](https://e.org/f.svg) |");
        QTest::newRow("headings") << QStringLiteral("## Dos\n###### Seis");
        QTest::newRow("bold in heading") << QStringLiteral("## Uno **dos** tres");
        QTest::newRow("bold in header cell") << QStringLiteral("| **a** b | c   |\n| ------- | --- |\n| d       | e   |");
        QTest::newRow("link with emphasis") << QStringLiteral("[**neg** y normal](https://x.org/a_b)");
        QTest::newRow("image source with <>") << QStringLiteral("a ![](<x\\<1\\>.png>) b");
        QTest::newRow("backslash in source") << QStringLiteral("![](C:\\fotos\\a\\\\_b.png)");
        QTest::newRow("delimiter row as text") << QStringLiteral("- uno\n  | a | b |\n\\| --- | :-: |");
    }
    void roundTrip()
    {
        QFETCH(QString, text);
        QTextDocument d;
        md::load(&d, text, style);
        QCOMPARE(md::save(&d), text);
    }

    void imagesAreObjects()
    {
        QTextDocument d;
        md::load(&d, u"a ![gato](img/g.png) b\n[![x](y.png)](http://l.org)", style);
        const QTextBlock b = d.firstBlock();
        QCOMPARE(b.text(), QStringLiteral("a \uFFFC b"));
        QTextCursor c(&d);
        c.setPosition(3);
        QVERIFY(c.charFormat().isImageFormat());
        QCOMPARE(c.charFormat().toImageFormat().name(), QStringLiteral("img/g.png"));
        // An image inside link text stays text: a link has one address.
        QVERIFY(!b.next().text().contains(QChar::ObjectReplacementCharacter));
        QVERIFY(b.next().text().startsWith(u"![x]"));

        // Deleting it removes the Markdown too.
        c.setPosition(2);
        c.setPosition(3, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        QVERIFY(md::save(&d).startsWith(u"a  b\n"));
    }

    void html()
    {
        const QString md = QStringLiteral(
            "# Título <x>\nTexto **negrita** y [enlace](http://a.org?a=1&b=2) ![gato](g.png)\n\n"
            "- uno\n  1. dos\n- [x] hecha\n> cita\n```cpp\nint a < b;\n```\n---\n"
            "| a | b |\n| :-: | --: |\n| 1 | 2 |");
        const QString html = md::toHtml(md::parse(md), [](const QString &src) { return QStringLiteral("data:") + src; });
        QCOMPARE(html, QStringLiteral(
            "<h1>Título &lt;x&gt;</h1>\n"
            "<p>Texto <strong>negrita</strong> y <a href=\"http://a.org?a=1&amp;b=2\">enlace</a> <img src=\"data:g.png\" alt=\"gato\"></p>\n"
            "<p class=\"empty\"></p>\n"
            "<ul><li>uno<ol><li>dos</li></ol>\n</li>\n<li class=\"task\"><input type=\"checkbox\" disabled checked> hecha</li></ul>\n"
            "<blockquote>\n<p>cita</p>\n</blockquote>\n"
            "<pre><code class=\"language-cpp\">int a &lt; b;</code></pre>\n<hr>\n"
            "<table>\n<thead><tr><th style=\"text-align:center\">a</th><th style=\"text-align:right\">b</th></tr></thead>\n<tbody>\n"
            "<tr><td style=\"text-align:center\">1</td><td style=\"text-align:right\">2</td></tr>\n</tbody></table>\n"));
    }

    void typingAfterVerbatimTextIsEscaped()
    {
        auto *d = newDoc(QStringLiteral("[a](http://x.org \"t\")"));
        auto *e = newEditor(d);
        QTextCursor c(d);
        c.movePosition(QTextCursor::End);
        e->setTextCursor(c);
        QVERIFY(!e->currentCharFormat().hasProperty(md::RawProp));
        type(e, QStringLiteral(" [b]"));
        QCOMPARE(md::save(d), QStringLiteral("[a](http://x.org \"t\") \\[b]"));
        delete e;
    }

    // Loading and saving again gives the same file and the same text.
    bool stableRoundTrip(const QString &text)
    {
        QTextDocument a;
        md::load(&a, text, style);
        const QString s1 = md::save(&a);
        QTextDocument b;
        md::load(&b, s1, style);
        const QString s2 = md::save(&b);
        if (s1 == s2 && a.toPlainText() == b.toPlainText())
            return true;
        qWarning().noquote() << "input:" << text.toUtf8().toPercentEncoding(" *_[]()!<>#-|`~\\") << "\nfirst: " << s1
                             << "\nsecond:" << s2 << "\nplain1:" << a.toPlainText() << "\nplain2:" << b.toPlainText();
        return false;
    }

    // Cases the fuzzer below once found, shrunk to their core.
    void trickyInputsAreStable_data()
    {
        QTest::addColumn<QString>("text");
        const char16_t *cases[] = {
            u"*  [mail@z.es\"t\"\n    | a | b |\n| --- | :-: |\n\t<|>) ",
            u"# ![](```<> )```cpp",
            u"\\www.y.com(\\---",
            u"\u00a0---| ",
            u"\t-\n\t#",
            u"a||\n-|-\n\\|",
            u"![[www.]](\U0001F600)",
            u"a\r ",
            u" *\n>   (",
            u"   -\n    #",
            u">```||\n-|-",
            u"    -\n\t >",
            u"~~~ ~`",
            u"# [[] ](~)",
            u"\u00a0\t",
            u"   -\n \t!",
            u" ```\n    >",
            u"a||\n-|-\n\t# http://|",
            u"|\n* |",
            u"[|![](]( )",
            u"![](<\t>)",
            u"www.`",
            u"#  \ta\t",
            u"-|-\u2029\\-|-\r-|-",
            u"-\u2029\ta||\n-|-\n-|-",
        };
        for (const char16_t *c : cases)
            QTest::newRow(QString::fromUtf16(c).toUtf8().constData()) << QString::fromUtf16(c);
    }
    void trickyInputsAreStable()
    {
        QFETCH(QString, text);
        QVERIFY(stableRoundTrip(text));
    }

    // Random Markdown-ish text: loading and saving must never crash, and the
    // second save must equal the first (nothing drifts or gets lost).
    void fuzzRoundTripIsStable()
    {
        static const QStringList pieces = {
            QStringLiteral("hola"), QStringLiteral(" "), QStringLiteral("  "), QStringLiteral("\n"), QStringLiteral("\n\n"),
            QStringLiteral("*"), QStringLiteral("**"), QStringLiteral("_"), QStringLiteral("__"), QStringLiteral("~~"), QStringLiteral("~"),
            QStringLiteral("`"), QStringLiteral("``"), QStringLiteral("```"), QStringLiteral("```cpp\n"), QStringLiteral("\\"),
            QStringLiteral("["), QStringLiteral("]"), QStringLiteral("("), QStringLiteral(")"), QStringLiteral("!["), QStringLiteral("]("),
            QStringLiteral("<"), QStringLiteral(">"), QStringLiteral("> "), QStringLiteral("# "), QStringLiteral("### "),
            QStringLiteral("- "), QStringLiteral("* "), QStringLiteral("1. "), QStringLiteral("- [ ] "), QStringLiteral("- [x] "),
            QStringLiteral("    "), QStringLiteral("\t"), QStringLiteral("---"), QStringLiteral("***"), QStringLiteral("|"),
            QStringLiteral("| a | b |\n| --- | :-: |\n"), QStringLiteral("https://x.org/a_b"), QStringLiteral("www.y.com"),
            QStringLiteral("mail@z.es"), QStringLiteral("\""), QStringLiteral("é"), QStringLiteral("😀"), QStringLiteral("\r\n"),
            QStringLiteral("\u00a0"), QStringLiteral("&amp;"), QStringLiteral("x.png"), QStringLiteral("\"t\""),
            QStringLiteral("~~~"), QStringLiteral("\r"), QStringLiteral(":"), QStringLiteral("-|-"), QStringLiteral("\u2029"),
            QStringLiteral("$"), QStringLiteral("$$"), QStringLiteral("$x$"), QStringLiteral("$$\n"), QStringLiteral("[["),
            QStringLiteral("]]"), QStringLiteral("[^1]"), QStringLiteral("[^"), QStringLiteral("---\n"), QStringLiteral("..."),
        };
        // INKLING_FUZZ=<iterations>[,<seed>] runs a longer search.
        const QStringList fuzz = qEnvironmentVariable("INKLING_FUZZ").split(u',');
        const int iterations = fuzz.value(0).toInt() > 0 ? fuzz.value(0).toInt() : 4000;
        QRandomGenerator rng(fuzz.size() > 1 ? fuzz[1].toUInt() : 20261118u);
        for (int iter = 0; iter < iterations; ++iter) {
            QString text;
            const int n = int(rng.bounded(1, 40));
            for (int k = 0; k < n; ++k)
                text += pieces[int(rng.bounded(pieces.size()))];
            if (!stableRoundTrip(text))
                QFAIL("round trip is not stable");
        }
    }

    void plainTextIsLiteral()
    {
        QTextDocument d;
        md::load(&d, u"2 * 3 * 4", style);
        QCOMPARE(d.toPlainText(), QStringLiteral("2 * 3 * 4"));
    }

    void typedHeading()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("## Hola"));
        QCOMPARE(d->firstBlock().blockFormat().headingLevel(), 2);
        QCOMPARE(d->firstBlock().text(), QStringLiteral("Hola"));
        key(e, Qt::Key_Return);
        type(e, QStringLiteral("x"));
        QCOMPARE(d->lastBlock().blockFormat().headingLevel(), 0);
        QCOMPARE(md::save(d), QStringLiteral("## Hola\nx"));
        delete e;
    }

    void typedListAndExit()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("- a"));
        key(e, Qt::Key_Return);
        type(e, QStringLiteral("b"));
        key(e, Qt::Key_Return);
        key(e, Qt::Key_Return); // empty item leaves the list
        type(e, QStringLiteral("c"));
        QCOMPARE(md::save(d), QStringLiteral("- a\n- b\nc"));
        delete e;
    }

    void undoRevertsAutoFormat()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("- "));
        QVERIFY(d->firstBlock().textList());
        e->undo();
        QVERIFY(!d->firstBlock().textList());
        QCOMPARE(d->toPlainText(), QStringLiteral("- "));
        delete e;
    }

    void undoIsPerWord()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("hola mundo bonito"));
        e->undo();
        QCOMPARE(d->toPlainText(), QStringLiteral("hola mundo"));
        e->undo();
        QCOMPARE(d->toPlainText(), QStringLiteral("hola"));
        delete e;
    }

    void inlineBold()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("a **neg** b *it* `c` ~~s~~ fin"));
        QCOMPARE(md::save(d), QStringLiteral("a **neg** b *it* `c` ~~s~~ fin"));
        QCOMPARE(d->toPlainText(), QStringLiteral("a neg b it c s fin"));
        delete e;
    }

    void typedLink()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("ver [sitio](https://x.org) y https://y.org ok"));
        QCOMPARE(d->toPlainText(), QStringLiteral("ver sitio y https://y.org ok"));
        QCOMPARE(md::save(d), QStringLiteral("ver [sitio](https://x.org) y https://y.org ok"));
        delete e;
    }

    void taskList()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("[ ] comprar"));
        key(e, Qt::Key_Return);
        type(e, QStringLiteral("pan"));
        QCOMPARE(md::save(d), QStringLiteral("- [ ] comprar\n- [ ] pan"));
        delete e;
    }

    void checkboxClickTogglesOnce()
    {
        auto *d = newDoc(QStringLiteral("- [ ] tarea"));
        auto *e = newEditor(d);
        QTest::qWait(20);
        const QRect r = e->QTextEdit::cursorRect(QTextCursor(d->firstBlock()));
        QTest::mouseClick(e->viewport(), Qt::LeftButton, {}, QPoint(r.left() - r.height() / 2 - 4, r.center().y()));
        QCOMPARE(md::save(d), QStringLiteral("- [x] tarea"));
        delete e;
    }

    void tabNestsList()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("- a"));
        key(e, Qt::Key_Return);
        key(e, Qt::Key_Tab);
        type(e, QStringLiteral("b"));
        key(e, Qt::Key_Return);
        key(e, Qt::Key_Backtab);
        type(e, QStringLiteral("c"));
        QCOMPARE(md::save(d), QStringLiteral("- a\n  - b\n- c"));
        delete e;
    }

    void backspaceRemovesBullet()
    {
        auto *d = newDoc(QStringLiteral("- a"));
        auto *e = newEditor(d);
        QTextCursor c(d->firstBlock());
        e->setTextCursor(c);
        key(e, Qt::Key_Backspace);
        QCOMPARE(md::save(d), QStringLiteral("a"));
        delete e;
    }

    void orderedContinues()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("1. uno"));
        key(e, Qt::Key_Return);
        type(e, QStringLiteral("dos"));
        QCOMPARE(md::save(d), QStringLiteral("1. uno\n2. dos"));
        delete e;
    }

    void moveLinesKeepsFormat()
    {
        auto *d = newDoc(QStringLiteral("# T\n**a**\n- b"));
        QTextCursor c(d->findBlockByNumber(1));
        ops::moveLines(c, true, true, style);
        QCOMPARE(md::save(d), QStringLiteral("**a**\n# T\n- b"));
        ops::moveLines(c, false, true, style);
        ops::moveLines(c, false, true, style);
        QCOMPARE(md::save(d), QStringLiteral("# T\n- b\n**a**"));
    }

    void sortAndDuplicate()
    {
        auto *d = newDoc(QStringLiteral("c\na\nb"));
        QTextCursor c(d);
        ops::sortLines(c, ops::SortMode::Ascending, true, style);
        QCOMPARE(md::save(d), QStringLiteral("a\nb\nc"));
        QTextCursor c2(d->firstBlock());
        ops::duplicateLines(c2, true, style);
        QCOMPARE(md::save(d), QStringLiteral("a\na\nb\nc"));
        ops::deleteLines(c2, true, style);
        QCOMPARE(md::save(d), QStringLiteral("a\nb\nc"));
    }

    // Notes from Obsidian, Hugo, Jekyll, Zettlr or Pandoc come back byte for
    // byte: front matter, footnotes, wiki links, embeds and math.
    void otherAppsMarkdownSurvives()
    {
        const QString note = QStringLiteral(
            "---\ntitle: Mi nota\ntags: [a, b]\naliases:\n  - \"x_y\"\n---\n\n# Hola\n\n"
            "Texto[^1] con **[[Otra nota|alias]]**, ![[foto.png]] y $E=mc^2$ o $\\{x\\}_1$.\n\n"
            "[^1]: Una nota al pie con [[enlace]].\n\n"
            "$$\n\\frac{a_1}{b_2} \\{ x \\}\n$$\n\n```mermaid\ngraph TD; A-->B\n```\n\nCuesta $5.");
        auto *d = newDoc(note);
        QCOMPARE(md::save(d), note);
        // The front matter is a block of its own, as YAML, not two rules.
        const QTextBlockFormat fm = d->firstBlock().blockFormat();
        QVERIFY(fm.boolProperty(md::CodeBlockProp));
        QCOMPARE(fm.stringProperty(md::CodeLangProp), QStringLiteral("yaml"));
        QCOMPARE(d->firstBlock().text(), QStringLiteral("title: Mi nota"));
        // ...and it is not part of an exported page.
        const QString html = md::toHtml(md::parse(note));
        QVERIFY(!html.contains(u"title: Mi nota"));
        QVERIFY(html.contains(u"[[Otra nota|alias]]"));

        // A rule drawn at the very top is not mistaken for front matter
        // once saved.
        md::Block rule;
        rule.kind = md::Block::Rule;
        md::Block text;
        text.runs = {{QStringLiteral("texto")}};
        const QString saved0 = md::serialize({rule, text, rule});
        QCOMPARE(saved0, QStringLiteral("***\ntexto\n---"));
        QCOMPARE(md::parse(saved0).first().kind, md::Block::Rule);
        // Typed by hand, they are written as they are too.
        auto *t = newDoc();
        QTextCursor c(t);
        c.insertText(QStringLiteral("ver [[nota]] y $a_b$ y [^2]"));
        QCOMPARE(md::save(t), QStringLiteral("ver [[nota]] y $a_b$ y [^2]"));
        // Loose dollars never pair up into math.
        auto *m = newDoc();
        QTextCursor c2(m);
        c2.insertText(QStringLiteral("de $5 a $10"));
        const QString saved = md::save(m);
        QCOMPARE(md::parse(saved).first().runs.size(), 1);
        QCOMPARE(md::parse(saved).first().plainText(), QStringLiteral("de $5 a $10"));
    }

    // Sorting follows the language: in Spanish "ñ" is a letter after "n" (the
    // AppImage carries collation data only for Inkling's own languages), and
    // numbers go by value.
    void rightToLeftQuotes()
    {
        QTextDocument *d = newDoc(QStringLiteral("> مرحبا بالعالم\n\n> English"));
        const QTextBlock ar = d->firstBlock();
        QCOMPARE(ar.blockFormat().rightMargin(), 18.0);
        QCOMPARE(ar.blockFormat().leftMargin(), 0.0);
        QVERIFY(ops::quoteFromRight(ar));
        QVERIFY(!ops::quoteFromRight(d->lastBlock()));
        QCOMPARE(md::save(d), QStringLiteral("> مرحبا بالعالم\n\n> English"));
        // Typing Arabic into an empty quote moves its margin over.
        QTextDocument *d2 = newDoc(QStringLiteral("> x"));
        RichEditor *e = newEditor(d2);
        e->moveCursor(QTextCursor::End);
        key(e, Qt::Key_Backspace);
        for (const QChar ch : QStringLiteral("שלום")) { // keyClicks only knows Latin letters
            QKeyEvent press(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, QString(ch));
            QCoreApplication::sendEvent(e, &press);
        }
        QVERIFY(ops::quoteFromRight(d2->firstBlock()));
        QCOMPARE(md::save(d2), QStringLiteral("> שלום"));
        delete e;
    }

    void focusWritingDimsTheRest()
    {
        QTextDocument *d = newDoc(QStringLiteral("Primera frase. Segunda frase. Tercera.\n\nOtro párrafo."));
        EditorConfig c = cfg;
        c.text = Qt::black;
        c.focusDim = 1;
        auto *e = new RichEditor(d);
        e->applyConfig(c);
        QTextCursor at(d);
        at.setPosition(20); // inside "Segunda frase."
        e->setTextCursor(at);
        auto dimmed = [e] {
            QStringList out;
            for (const QTextEdit::ExtraSelection &s : e->extraSelections())
                if (s.format.hasProperty(QTextFormat::ForegroundBrush))
                    out << s.cursor.selectedText();
            return out;
        };
        QCOMPARE(dimmed(), QStringList({QStringLiteral("Primera frase. "), QStringLiteral("Tercera.\u2029\u2029Otro párrafo.")}));
        c.focusDim = 2;
        e->applyConfig(c);
        QCOMPARE(dimmed(), QStringList({QStringLiteral("\u2029\u2029Otro párrafo.")}));
        c.focusDim = 0;
        e->applyConfig(c);
        QVERIFY(dimmed().isEmpty());

        // Typewriter scrolling: even the last line comes to the middle.
        QString many;
        for (int i = 0; i < 200; ++i)
            many += QStringLiteral("línea %1\n\n").arg(i);
        QTextDocument *d2 = newDoc(many);
        RichEditor *t = newEditor(d2);
        c.typewriter = true;
        t->applyConfig(c);
        t->moveCursor(QTextCursor::End);
        QTRY_VERIFY(qAbs(t->cursorRect().center().y() - t->viewport()->height() / 2) < 20);
        t->moveCursor(QTextCursor::Start);
        QTRY_COMPARE(t->verticalScrollBar()->value(), 0);
        delete t;
        delete e;
    }

    void diffFindsTheChangedLines()
    {
        using ops::DiffLine;
        auto show = [](const QList<DiffLine> &d) {
            QString out;
            for (const DiffLine &l : d)
                out += (l.kind == DiffLine::Same ? u' ' : l.kind == DiffLine::Added ? u'+' : u'-') + l.text + u'|';
            return out;
        };
        const QStringList a = QStringLiteral("uno dos tres cuatro cinco").split(u' ');
        const QStringList b = QStringLiteral("uno tres TRES cuatro seis cinco").split(u' ');
        QCOMPARE(show(ops::diffLines(a, b)), QStringLiteral(" uno|-dos| tres|+TRES| cuatro|+seis| cinco|"));
        QCOMPARE(show(ops::diffLines(QStringList(), QStringList{QStringLiteral("a")})), QStringLiteral("+a|"));
        QCOMPARE(show(ops::diffLines(QStringList{QStringLiteral("a")}, QStringList())), QStringLiteral("-a|"));
        QCOMPARE(show(ops::diffLines(a, a)).count(u'+') + show(ops::diffLines(a, a)).count(u'-'), 0);
        // Random edits: the result always rebuilds both sides.
        QRandomGenerator rng(7);
        for (int round = 0; round < 300; ++round) {
            QStringList x, y;
            for (int i = rng.bounded(40); i > 0; --i)
                x << QString::number(rng.bounded(6));
            for (const QString &l : std::as_const(x))
                if (rng.bounded(4))
                    y << (rng.bounded(5) ? l : QString::number(rng.bounded(6)));
            for (int i = rng.bounded(4); i > 0; --i)
                y.insert(rng.bounded(y.size() + 1), QString::number(rng.bounded(6)));
            QStringList rx, ry;
            for (const DiffLine &l : ops::diffLines(x, y)) {
                if (l.kind != DiffLine::Added)
                    rx << l.text;
                if (l.kind != DiffLine::Removed)
                    ry << l.text;
            }
            QCOMPARE(rx, x);
            QCOMPARE(ry, y);
        }
        // Huge rewrites stop searching and still come back whole.
        QStringList big, other;
        for (int i = 0; i < 20000; ++i) {
            big << QString::number(i);
            other << QString::number(i * 7 + 1);
        }
        QElapsedTimer t;
        t.start();
        const QList<DiffLine> d = ops::diffLines(big, other);
        QVERIFY(t.elapsed() < 3000);
        QCOMPARE(d.size(), 40000 - std::count_if(d.cbegin(), d.cend(), [](const DiffLine &l) { return l.kind == DiffLine::Same; }));
    }

    void sortFollowsTheLanguage()
    {
        const QLocale before;
        QLocale::setDefault(QLocale(QLocale::Spanish, QLocale::Spain));
        auto *d = newDoc(QStringLiteral("oso\nñandú\nnube\nÁrbol\nitem 10\nitem 2"));
        QTextCursor c(d);
        ops::sortLines(c, ops::SortMode::Ascending, false, style);
        QCOMPARE(d->toPlainText(), QStringLiteral("Árbol\nitem 2\nitem 10\nnube\nñandú\noso"));
        QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));
        auto *g = newDoc(QStringLiteral("Zebra\nÄpfel\nBirne\nApfel"));
        QTextCursor c2(g);
        ops::sortLines(c2, ops::SortMode::Ascending, false, style);
        QCOMPARE(g->toPlainText(), QStringLiteral("Apfel\nÄpfel\nBirne\nZebra"));
        QLocale::setDefault(before);
    }

    void fenceAndRule()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("```js"));
        key(e, Qt::Key_Return);
        type(e, QStringLiteral("x = 1"));
        key(e, Qt::Key_Return);
        key(e, Qt::Key_Return); // empty last line leaves the block
        type(e, QStringLiteral("---"));
        key(e, Qt::Key_Return);
        type(e, QStringLiteral("fin"));
        QCOMPARE(md::save(d), QStringLiteral("```js\nx = 1\n```\n---\nfin"));
        delete e;
    }

    void pasteHtmlIsSanitized()
    {
        QTextDocument tmp;
        tmp.setHtml(QStringLiteral("<h1 style='color:red'>Hi</h1><p><span style='font-size:30pt'><b>bold</b> text</span></p><ul><li>x</li></ul>"));
        QCOMPARE(md::serialize(md::extract(&tmp)), QStringLiteral("# Hi\n**bold** text\n- x"));
    }

    void plainListContinuation()
    {
        auto *d = new QTextDocument(this);
        d->setDocumentLayout(new QPlainTextDocumentLayout(d));
        auto *e = new PlainEditor(d);
        e->applyConfig(cfg);
        e->show();
        type(e, QStringLiteral("- a"));
        key(e, Qt::Key_Return);
        type(e, QStringLiteral("b"));
        key(e, Qt::Key_Return);
        key(e, Qt::Key_Return);
        type(e, QStringLiteral("9. x"));
        key(e, Qt::Key_Return);
        QCOMPARE(d->toPlainText(), QStringLiteral("- a\n- b\n9. x\n10. "));
        delete e;
    }

    void spellHighlighting()
    {
        if (!SpellChecker::compiledIn())
            QSKIP("built without Hunspell");
        QTemporaryDir dir;
        QFile aff(dir.filePath(QStringLiteral("xx_TEST.aff")));
        QVERIFY(aff.open(QIODevice::WriteOnly));
        aff.write("SET UTF-8\n");
        aff.close();
        QFile dic(dir.filePath(QStringLiteral("xx_TEST.dic")));
        QVERIFY(dic.open(QIODevice::WriteOnly));
        dic.write("3\nhola\nmundo\ncasa\n");
        dic.close();
        SpellChecker *sc = SpellChecker::instance();
        sc->setExtraSearchPath(dir.path());
        QVERIFY(sc->availableLanguages().contains(QStringLiteral("xx_TEST")));
        QSignalSpy ready(sc, &SpellChecker::dictionariesChanged);
        sc->setLanguages({QStringLiteral("xx_TEST")});
        QTRY_VERIFY(sc->isReady());
        QVERIFY(sc->check(QStringLiteral("hola")));
        QVERIFY(!sc->check(QStringLiteral("holq")));
        QVERIFY(sc->suggest(QStringLiteral("holq")).contains(QStringLiteral("hola")));

        auto *d = newDoc(QStringLiteral("hola mundoo `codee` https://x.org"));
        EditorConfig c = cfg;
        c.spellcheck = true;
        auto *e = new RichEditor(d);
        e->applyConfig(c);
        e->show();
        QTest::qWait(20);
        const QList<QTextLayout::FormatRange> fr = d->firstBlock().layout()->formats();
        QCOMPARE(fr.size(), 1); // only "mundoo": code and URLs are skipped
        QCOMPARE(fr.first().start, 5);
        QCOMPARE(fr.first().length, 6);
        // Highlighting must not count as an edit.
        QVERIFY(!d->isModified());
        delete e;
    }

    void centeredColumnFollowsWidth()
    {
        auto *d = newDoc(QStringLiteral("texto"));
        EditorConfig c = cfg;
        c.maxWidth = 600;
        auto *e = new RichEditor(d);
        e->applyConfig(c);
        e->resize(800, 400);
        e->show();
        QTest::qWait(20);
        const int small = e->viewport()->width();
        e->resize(1600, 400);
        QTest::qWait(20);
        // Wider window: wider column (side margins capped at 20%), still centred.
        QVERIFY(e->viewport()->width() > small);
        QVERIFY(qAbs(e->viewport()->x() - (1600 - e->viewport()->width()) / 2) < 20);
        delete e;
    }

    void shiftAndCtrlEnterInLists()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("- a"));
        key(e, Qt::Key_Return, Qt::ShiftModifier);
        type(e, QStringLiteral("b"));
        key(e, Qt::Key_Return, Qt::ControlModifier);
        type(e, QStringLiteral("c"));
        QCOMPARE(md::save(d), QStringLiteral("- a\n- b\nc"));
        delete e;
    }

    void dashesMakeARuleAndBackspaceUndoesIt()
    {
        auto *d = newDoc();
        auto *e = newEditor(d);
        type(e, QStringLiteral("----"));
        QVERIFY(ops::isRule(d->firstBlock()));
        type(e, QStringLiteral("x"));
        QCOMPARE(md::save(d), QStringLiteral("---\nx"));
        key(e, Qt::Key_Left);
        key(e, Qt::Key_Backspace);
        QCOMPARE(d->toPlainText(), QStringLiteral("---x"));
        QVERIFY(!ops::isRule(d->firstBlock()));
        delete e;
    }

    void deleteAllClearsFormatting()
    {
        auto *d = newDoc(QStringLiteral("- a\n  - b\n    - c"));
        auto *e = newEditor(d);
        e->selectAll();
        key(e, Qt::Key_Backspace);
        QCOMPARE(d->blockCount(), 1);
        QVERIFY(!d->firstBlock().textList());
        type(e, QStringLiteral("x"));
        QCOMPARE(md::save(d), QStringLiteral("x"));
        delete e;
    }

    void placeholderOnlyOnPlainLine()
    {
        auto *d = newDoc();
        EditorConfig c = cfg;
        c.placeholder = QStringLiteral("hint");
        auto *e = new RichEditor(d);
        e->applyConfig(c);
        QCOMPARE(e->placeholderText(), QStringLiteral("hint"));
        type(e, QStringLiteral("# "));
        QVERIFY(e->placeholderText().isEmpty());
        delete e;
    }

    void syntaxLanguages()
    {
        QCOMPARE(syntax::languageName(syntax::findLanguage(u"cs")), QStringLiteral("C#"));
        QCOMPARE(syntax::languageName(syntax::findLanguage(u"PY")), QStringLiteral("Python"));
        QCOMPARE(syntax::languageName(syntax::findLanguage(u"{.js}")), QStringLiteral("JavaScript"));
        QCOMPARE(syntax::languageName(syntax::findLanguage(u"python title=a.py")), QStringLiteral("Python"));
        QCOMPARE(syntax::findLanguage(u"klingon"), -1);
        QCOMPARE(syntax::displayName(u"klingon"), QStringLiteral("klingon"));
        QVERIFY(syntax::languageCount() >= 25);
    }

    void syntaxSpans()
    {
        auto spans = [](const char *lang, const QString &line, int state = 0, int *next = nullptr) {
            QList<syntax::Span> sp;
            const int r = syntax::highlightLine(syntax::findLanguage(QString::fromLatin1(lang)), line, state, &sp);
            if (next)
                *next = r;
            QHash<QString, int> m;
            for (const syntax::Span &x : sp)
                m.insert(line.mid(x.start, x.length), x.kind);
            return m;
        };
        const auto cs = spans("csharp", QStringLiteral("int x = 255; // byte"));
        QCOMPARE(cs.value(QStringLiteral("int")), int(syntax::Type));
        QCOMPARE(cs.value(QStringLiteral("255")), int(syntax::Number));
        QCOMPARE(cs.value(QStringLiteral("=")), int(syntax::Operator));
        QCOMPARE(cs.value(QStringLiteral("// byte")), int(syntax::Comment));

        const auto py = spans("python", QStringLiteral("def greet(name): return f\"hi {name}\""));
        QCOMPARE(py.value(QStringLiteral("def")), int(syntax::Keyword));
        QCOMPARE(py.value(QStringLiteral("greet")), int(syntax::Function));
        QCOMPARE(py.value(QStringLiteral("f\"hi {name}\"")), int(syntax::String));

        int st = 0;
        spans("javascript", QStringLiteral("const s = `multi"), 0, &st);
        QVERIFY(st != 0);
        const auto js = spans("javascript", QStringLiteral("line` + 1"), st, &st);
        QCOMPARE(js.value(QStringLiteral("line`")), int(syntax::String));
        QCOMPARE(st, 0);

        spans("cpp", QStringLiteral("/* open"), 0, &st);
        QCOMPARE(spans("cpp", QStringLiteral("still */ int"), st, &st).value(QStringLiteral("still */")), int(syntax::Comment));

        const auto html = spans("html", QStringLiteral("<a href=\"x\">t</a>"));
        QCOMPARE(html.value(QStringLiteral("a")), int(syntax::Tag));
        QCOMPARE(html.value(QStringLiteral("href")), int(syntax::Attribute));
        QCOMPARE(html.value(QStringLiteral("\"x\"")), int(syntax::String));

        const auto json = spans("json", QStringLiteral("{\"k\": 1, \"v\": true}"));
        QCOMPARE(json.value(QStringLiteral("\"k\"")), int(syntax::Attribute));
        QCOMPARE(json.value(QStringLiteral("1")), int(syntax::Number));
        QCOMPARE(json.value(QStringLiteral("true")), int(syntax::Constant));

        const auto css = spans("css", QStringLiteral("  color: #fff;"), 1 << 4);
        QCOMPARE(css.value(QStringLiteral("color")), int(syntax::Attribute));
        QCOMPARE(css.value(QStringLiteral("#fff")), int(syntax::Number));

        const auto yaml = spans("yaml", QStringLiteral("name: Inkling # app"));
        QCOMPARE(yaml.value(QStringLiteral("name")), int(syntax::Attribute));
        QCOMPARE(yaml.value(QStringLiteral("# app")), int(syntax::Comment));
    }

    void codeBlockLanguage()
    {
        auto *d = newDoc(QStringLiteral("```python\ndef f():\n    return 1\n```"));
        auto *h = new Highlighter(d);
        const syntax::Palette pal = syntax::palette(true);
        h->setOptions(false, pal);
        const QTextBlock b = d->findBlockByNumber(1);
        bool keyword = false;
        for (const QTextLayout::FormatRange &r : b.layout()->formats())
            keyword |= b.text().mid(r.start, r.length) == u"return" && r.format.foreground().color() == pal.colors[syntax::Keyword];
        QVERIFY(keyword); // the second line knows the language of the first

        ops::setCodeLanguage(d->firstBlock(), QStringLiteral("rust"));
        QCOMPARE(md::save(d), QStringLiteral("```rust\ndef f():\n    return 1\n```"));
        d->undo();
        QCOMPARE(md::save(d), QStringLiteral("```python\ndef f():\n    return 1\n```"));
        ops::setCodeLanguage(d->firstBlock(), QString());
        QCOMPARE(md::save(d), QStringLiteral("```\ndef f():\n    return 1\n```"));
        delete h;
    }

    void inlineCodeHasNoSquareBackground()
    {
        auto *d = newDoc(QStringLiteral("a `b` c"));
        QTextCursor c(d);
        c.setPosition(3);
        QVERIFY(c.charFormat().boolProperty(md::InlineCodeProp));
        QVERIFY(!c.charFormat().hasProperty(QTextFormat::BackgroundBrush));
    }

    void joiningAnEmptyListItemKeepsTheList()
    {
        auto *d = newDoc(QStringLiteral("- a\n- \nb"));
        auto *e = newEditor(d);
        e->setTextCursor(QTextCursor(d->findBlockByNumber(2)));
        key(e, Qt::Key_Backspace);
        QCOMPARE(md::save(d), QStringLiteral("- a\n- b"));
        QVERIFY(e->textCursor().block().textList());
        QCOMPARE(e->textCursor().positionInBlock(), 0);
        delete e;

        d = newDoc(QStringLiteral("- \nb")); // a list with one empty item
        e = newEditor(d);
        QTextCursor c(d->firstBlock());
        e->setTextCursor(c);
        key(e, Qt::Key_Delete);
        QCOMPARE(md::save(d), QStringLiteral("- b"));
        delete e;

        d = newDoc(QStringLiteral("> cita\n> \n"));
        e = newEditor(d);
        e->setTextCursor(QTextCursor(d->lastBlock()));
        key(e, Qt::Key_Backspace);
        QCOMPARE(ops::quoteLevel(e->textCursor().block()), 1);
        delete e;
    }

    void backspaceOnTheEmptyFirstLinePullsTheNextUp()
    {
        auto *d = newDoc(QStringLiteral("\n\n\n# Hola\ntexto"));
        auto *e = newEditor(d);
        e->setTextCursor(QTextCursor(d));
        for (int i = 0; i < 3; ++i)
            key(e, Qt::Key_Backspace);
        QCOMPARE(md::save(d), QStringLiteral("# Hola\ntexto"));
        key(e, Qt::Key_Backspace); // a heading at the top turns into a paragraph
        key(e, Qt::Key_Backspace); // and then nothing more happens
        QCOMPARE(md::save(d), QStringLiteral("Hola\ntexto"));
        delete e;

        auto *pd = new QTextDocument(this);
        pd->setDocumentLayout(new QPlainTextDocumentLayout(pd));
        pd->setPlainText(QStringLiteral("\n\nHola"));
        auto *pe = new PlainEditor(pd);
        pe->show();
        pe->setTextCursor(QTextCursor(pd));
        key(pe, Qt::Key_Backspace);
        key(pe, Qt::Key_Backspace);
        key(pe, Qt::Key_Backspace);
        QCOMPARE(pd->toPlainText(), QStringLiteral("Hola"));
        delete pe;
    }

    void arrowsAtTheEdgesJumpToTheEnds()
    {
        auto *d = newDoc(QStringLiteral("primera linea\nsegunda\nultima linea"));
        auto *e = newEditor(d);
        QTextCursor c(d);
        c.setPosition(5);
        e->setTextCursor(c);
        key(e, Qt::Key_Up);
        QCOMPARE(e->textCursor().position(), 0);
        c.setPosition(d->lastBlock().position() + 3);
        e->setTextCursor(c);
        key(e, Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(e->textCursor().position(), d->characterCount() - 1);
        QCOMPARE(e->textCursor().anchor(), d->lastBlock().position() + 3);
        c.setPosition(d->findBlockByNumber(1).position() + 2);
        e->setTextCursor(c);
        key(e, Qt::Key_Up); // a normal move in the middle
        QCOMPARE(e->textCursor().block().blockNumber(), 0);
        delete e;
    }

    void wrapWidthFollowsMarginsWhileHidden()
    {
        auto *d = newDoc(QStringLiteral("palabra ").repeated(300));
        EditorConfig c = cfg;
        c.maxWidth = 600;
        auto *e = new RichEditor(d);
        e->applyConfig(c);
        e->resize(1400, 500); // margins change before the first show
        e->show();
        QTest::qWait(20);
        QCOMPARE(qRound(d->pageSize().width()), e->viewport()->width());
        delete e;
    }

    void copyPasteAddsNoLines()
    {
        struct Case { const char *doc; int from, to, at; const char *expect; };
        const Case cases[] = {
            {"hola mundo\notra linea", 0, 4, 15, "hola mundo\notrahola linea"},
            {"hola mundo\notra linea", 0, 10, 22, "hola mundo\notra lineahola mundo"},
            {"hola **mundo**\nfin", 5, 10, 14, "hola **mundo**\nfin**mundo**"},
            {"# Titulo\nfin", 2, 6, 10, "# Titulo\nfintulo"},
            {"```\ncodigo\n```\nfin", 0, 3, 10, "```\ncodigo\n```\nfincod"},
        };
        for (const Case &k : cases) {
            auto *d = newDoc(QString::fromUtf8(k.doc));
            auto *e = newEditor(d);
            QTextCursor c(d);
            c.setPosition(k.from);
            c.setPosition(k.to, QTextCursor::KeepAnchor);
            e->setTextCursor(c);
            e->copy();
            c.setPosition(qMin(k.at, d->characterCount() - 1));
            e->setTextCursor(c);
            e->paste();
            QCOMPARE(md::save(d), QString::fromUtf8(k.expect));
            delete e;
        }
    }

    void pasteDropsStrayLineBreaks()
    {
        auto pasteAt = [this](const QString &doc, int at, QMimeData *m) {
            auto *d = newDoc(doc);
            auto *e = newEditor(d);
            QTextCursor c(d);
            c.setPosition(at);
            e->setTextCursor(c);
            QGuiApplication::clipboard()->setMimeData(m);
            e->paste();
            const QString out = md::save(d);
            delete e;
            return out;
        };
        auto html = [](const char *h) {
            auto *m = new QMimeData;
            m->setHtml(QString::fromUtf8(h));
            m->setText(QStringLiteral("hola"));
            return m;
        };
        auto mdata = [](const char *t) {
            auto *m = new QMimeData;
            m->setText(QString::fromUtf8(t));
            m->setData(QStringLiteral("text/markdown"), t);
            return m;
        };
        auto plain = [](const char *t) {
            auto *m = new QMimeData;
            m->setText(QString::fromUtf8(t));
            return m;
        };
        // A copied line with its break: mid-line and on an empty line it stays inline...
        QCOMPARE(pasteAt(QStringLiteral("otra linea"), 4, mdata("hola mundo\n")), QStringLiteral("otrahola mundo linea"));
        QCOMPARE(pasteAt(QStringLiteral("a\n\nb"), 2, mdata("hola\n")), QStringLiteral("a\nhola\nb"));
        // ...and at the start of a line it is a whole line above.
        QCOMPARE(pasteAt(QStringLiteral("otra linea"), 0, mdata("hola\n")), QStringLiteral("hola\notra linea"));
        QCOMPARE(pasteAt(QStringLiteral("otra linea"), 4, plain("hola\n")), QStringLiteral("otrahola linea"));
        // Web pages wrapping the text in <br>s.
        QCOMPARE(pasteAt(QStringLiteral("otra linea"), 4, html("<br>hola<br>")), QStringLiteral("otrahola linea"));
        QCOMPARE(pasteAt(QStringLiteral("otra linea"), 4, html("<p>uno</p><p>dos</p>")), QStringLiteral("otrauno\ndos linea"));
    }

    void tripleClickSelectsOnlyTheLine()
    {
        auto *d = newDoc(QStringLiteral("hola mundo\notra linea"));
        auto *e = newEditor(d);
        const QPoint p = e->QTextEdit::cursorRect(QTextCursor(d)).center() + QPoint(20, 0);
        QTest::mouseDClick(e->viewport(), Qt::LeftButton, Qt::NoModifier, p);
        QTest::mouseClick(e->viewport(), Qt::LeftButton, Qt::NoModifier, p);
        QCOMPARE(e->textCursor().selectedText(), QStringLiteral("hola mundo"));
        QCOMPARE(e->textCursor().block().blockNumber(), 0); // the caret stays on the line
        delete e;
    }

    void rightClickAndMarginWheel()
    {
        auto *d = newDoc(QStringLiteral("linea\n").repeated(200));
        EditorConfig c = cfg;
        c.maxWidth = 300;
        auto *e = new RichEditor(d);
        e->applyConfig(c);
        e->resize(900, 300);
        e->show();
        QTest::qWait(20);
        QVERIFY(e->viewport()->x() > 50); // there are side margins
        // A right press the viewport ignores used to bounce back and forth until the stack overflowed.
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(e->viewport()->width() / 2, 20), e->viewport()->mapToGlobal(QPointF(10, 20)),
                          Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QCoreApplication::sendEvent(e->viewport(), &press);
        QMouseEvent marginPress(QEvent::MouseButtonPress, QPointF(10, 20), e->mapToGlobal(QPointF(10, 20)),
                                Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QCoreApplication::sendEvent(e, &marginPress);
        // The wheel over a margin scrolls the text.
        QWheelEvent wheel(QPointF(10, 100), e->mapToGlobal(QPointF(10, 100)), QPoint(), QPoint(0, -120), Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(e, &wheel);
        QVERIFY(e->verticalScrollBar()->value() > 0);
        delete e;
    }

    void caseChange()
    {
        auto *d = newDoc(QStringLiteral("hola **mundo** feliz"));
        QTextCursor c(d);
        c.select(QTextCursor::Document);
        ops::changeCase(c, ops::CaseMode::Title);
        QCOMPARE(md::save(d), QStringLiteral("Hola **Mundo** Feliz"));
    }
};

QTEST_MAIN(TestInkling)
#include "test_inkling.moc"
