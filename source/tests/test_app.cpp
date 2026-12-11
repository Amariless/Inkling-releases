// End-to-end checks of the application layer: persistence, closing and
// reopening tabs, moving tabs between windows and external file changes.
#include "app.h"
#include "theme.h"
#include "commandpalette.h"
#include "docpage.h"
#include "document.h"
#include "editor.h"
#include "mainwindow.h"
#include "preferences.h"
#include "session.h"
#include "settings.h"
#include "tabbar.h"
#include "updates.h"
#include "platform.h"

#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QSyntaxHighlighter>
#include <QTest>
#include <QAction>
#include <QScrollBar>
#include <QMenuBar>
#include <QApplication>
#include <QFileInfo>
#include <QStandardPaths>
#include <QToolButton>
#include <QAbstractButton>
#include <QWheelEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include "historydialog.h"
#include <QCheckBox>
#include <QClipboard>
#include <QPlainTextEdit>
#include <QMimeData>
#include <QAbstractTextDocumentLayout>
#include <QTextBlock>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

static QString readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

static void writeFile(const QString &path, const QByteArray &data)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}

class TestApp : public QObject
{
    Q_OBJECT
public:
    QString dir;

private:
    MainWindow *win() const { return inkApp()->lastActiveWindow(); }

private Q_SLOTS:
    void initTestCase()
    {
        cfg().confirmClose = false;
        QVERIFY(win());
    }

    void typingIsPersisted()
    {
        MainWindow *w = win();
        QCOMPARE(w->tabCount(), 1);
        Editor *e = w->currentEditor();
        QVERIFY(e);
        QTest::keyClicks(e->widget(), QStringLiteral("# Hola mundo"));
        Session *s = inkApp()->session();
        s->flushNow(true);
        const QString id = w->currentDoc()->id();
        QCOMPARE(readFile(s->contentPath(id)), QStringLiteral("# Hola mundo"));
        const QJsonObject root = QJsonDocument::fromJson(readFile(s->root() + QStringLiteral("/session/session.json")).toUtf8()).object();
        QVERIFY(root.value(QStringLiteral("docs")).toObject().contains(id));
        QCOMPARE(w->currentDoc()->displayName(), QStringLiteral("Hola mundo"));
    }

    void closeAndReopen()
    {
        MainWindow *w = win();
        w->newTab();
        QCOMPARE(w->tabCount(), 2);
        QTest::keyClicks(w->currentEditor()->widget(), QStringLiteral("segunda nota"));
        const int closedBefore = int(inkApp()->session()->closed().size());
        QVERIFY(w->closeTab(1));
        QCOMPARE(w->tabCount(), 1);
        QCOMPARE(inkApp()->session()->closed().size(), closedBefore + 1);
        inkApp()->reopenClosed(w, 0);
        QCOMPARE(w->tabCount(), 2);
        QVERIFY(w->currentEditor());
        QCOMPARE(w->currentEditor()->document()->toPlainText(), QStringLiteral("segunda nota"));
    }

    void tearOffAndMerge()
    {
        MainWindow *w = win();
        QCOMPARE(w->tabCount(), 2);
        Document *d = w->currentDoc();
        const QString text = w->currentEditor()->document()->toPlainText();
        inkApp()->detachToNewWindow(d, w, QPoint(200, 200));
        QCOMPARE(inkApp()->windows().size(), 2);
        QCOMPARE(w->tabCount(), 1);
        MainWindow *w2 = inkApp()->windowOf(d);
        QVERIFY(w2 && w2 != w);
        QCOMPARE(w2->currentEditor()->document()->toPlainText(), text);
        inkApp()->moveDocument(d, w, -1);
        QCOMPARE(w->tabCount(), 2);
        QTRY_COMPARE(inkApp()->windows().size(), 1);
        QCOMPARE(w->currentEditor()->document()->toPlainText(), text);
    }

    void undoSurvivesMove()
    {
        MainWindow *w = win();
        Document *d = w->currentDoc();
        QTest::keyClicks(w->currentEditor()->widget(), QStringLiteral(" extra"));
        inkApp()->detachToNewWindow(d, w, QPoint(10, 10));
        MainWindow *w2 = inkApp()->windowOf(d);
        w2->currentEditor()->undo();
        QCOMPARE(d->text()->toPlainText(), QStringLiteral("segunda nota"));
        inkApp()->moveDocument(d, w, -1);
        QTRY_COMPARE(inkApp()->windows().size(), 1);
    }

    void savedFileTracksChanges()
    {
        MainWindow *w = win();
        Document *d = w->currentDoc();
        const QString path = dir + QStringLiteral("/nota.md");
        QString err;
        QVERIFY(d->saveToFile(path, &err));
        inkApp()->watch(d);
        QCOMPARE(readFile(path), d->contentText());
        QVERIFY(!d->isModified());
        QTest::keyClicks(w->currentEditor()->widget(), QStringLiteral("!"));
        QVERIFY(d->isModified());
        Session *s = inkApp()->session();
        s->flushNow(true);
        QVERIFY(QFile::exists(s->contentPath(d->id()))); // unsaved edits of a file are kept too
        d->setModified(false);
        s->touch(d);
        s->flushNow(true);
        QVERIFY(!QFile::exists(s->contentPath(d->id())));
    }

    void externalChangeReloads()
    {
        MainWindow *w = win();
        Document *d = w->currentDoc();
        QVERIFY(!d->isModified());
        QTest::qWait(1100); // make sure the modification time moves
        writeFile(d->path, "cambiado fuera\n");
        QTRY_COMPARE_WITH_TIMEOUT(d->text()->toPlainText(), QStringLiteral("cambiado fuera\n"), 4000);
        QVERIFY(!d->isModified());
    }

    void openReplacesPristineTab()
    {
        MainWindow *w = win();
        w->newTab();
        const int before = w->tabCount();
        const QString path = dir + QStringLiteral("/otra.txt");
        writeFile(path, "linea 1\r\nlinea 2\r\n");
        inkApp()->openFiles({path}, w);
        QCOMPARE(w->tabCount(), before); // the empty tab was replaced
        Document *d = w->currentDoc();
        QCOMPARE(d->mode, Document::Mode::Plain);
        QCOMPARE(d->eol, Document::Eol::CRLF);
        QCOMPARE(d->text()->toPlainText(), QStringLiteral("linea 1\nlinea 2\n"));
        QString err;
        QVERIFY(d->saveToFile(path, &err));
        QCOMPARE(readFile(path), QStringLiteral("linea 1\r\nlinea 2\r\n"));
        // Opening the same file again only focuses it.
        inkApp()->openFiles({path}, w);
        QCOMPARE(w->tabCount(), before);
    }

    void encodingRoundTrip()
    {
        const QString path = dir + QStringLiteral("/latin1.txt");
        writeFile(path, QByteArray("ma\xf1" "ana caf\xe9"));
        MainWindow *w = win();
        inkApp()->openFiles({path}, w);
        Document *d = w->currentDoc();
        QCOMPARE(d->enc, Document::Enc::Latin1);
        QCOMPARE(d->text()->toPlainText(), QStringLiteral("mañana café"));
        QString err;
        QVERIFY(d->saveToFile(path, &err));
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("ma\xf1" "ana caf\xe9"));
    }

    void formattingCountsAsEdit()
    {
        Document *d = inkApp()->createDocument(Document::Mode::Rich);
        QTextCursor c(d->text());
        c.insertText(QStringLiteral("hola mundo"));
        const quint64 afterTyping = d->serial;
        QVERIFY(afterTyping > 1);
        c.select(QTextCursor::Document);
        QTextCharFormat b;
        b.setFontWeight(QFont::Bold);
        c.mergeCharFormat(b);
        QVERIFY(d->serial > afterTyping);
        // A highlighter re-laying out text must not count.
        struct H : QSyntaxHighlighter {
            using QSyntaxHighlighter::QSyntaxHighlighter;
            void highlightBlock(const QString &t) override
            {
                QTextCharFormat f;
                f.setFontUnderline(true);
                setFormat(0, int(t.size()), f);
            }
        };
        const quint64 before = d->serial;
        auto *h = new H(d->text());
        h->rehighlight();
        QCOMPARE(d->serial, before);
        delete h;
        inkApp()->closeDocument(d, false);
    }

    void historySnapshot()
    {
        MainWindow *w = win();
        Document *d = w->currentDoc();
        Session *s = inkApp()->session();
        s->snapshot(d, QStringLiteral("versión A"));
        s->flushNow(true);
        const QList<Session::Snapshot> h = s->history(d->id());
        QVERIFY(!h.isEmpty());
        QCOMPARE(s->readSnapshot(d->id(), h.first()), QStringLiteral("versión A"));

        // The dialog can show what changed since then.
        QTextCursor all(d->text());
        all.select(QTextCursor::Document);
        all.insertText(QStringLiteral("versión B"));
        HistoryDialog dlg(s, d, w);
        auto *compare = dlg.findChild<QCheckBox *>();
        auto *preview = dlg.findChild<QTextEdit *>();
        QVERIFY(compare && preview);
        compare->setChecked(true);
        const QString shown = preview->toPlainText();
        QVERIFY2(shown.contains(QStringLiteral("\u2212 versión A")), qPrintable(shown));
        QVERIFY2(shown.contains(QStringLiteral("+ versión B")), qPrintable(shown));
        compare->setChecked(false);
        QCOMPARE(preview->toPlainText(), QStringLiteral("versión A"));
        d->text()->undo();
    }

    void suggestedNameHasNoEllipsis()
    {
        Document *d = inkApp()->createDocument(Document::Mode::Rich);
        QTextCursor(d->text()).insertText(QStringLiteral("Una primera linea bastante larga que sigue y sigue mas alla de cuarenta caracteres"));
        const QString name = d->suggestedFileName();
        QVERIFY(name.endsWith(QStringLiteral(".md")));
        QVERIFY(!name.contains(QStringLiteral("…")));
        QVERIFY(!name.contains(QStringLiteral("..")));
        inkApp()->closeDocument(d, false);
    }

    void fileModeIsRemembered()
    {
        const QString path = dir + QStringLiteral("/marcado.txt");
        writeFile(path, "hola");
        QCOMPARE(Document::modeForPath(path, 4), Document::Mode::Plain);
        inkApp()->rememberFileMode(path, Document::Mode::Rich);
        QCOMPARE(Document::modeForPath(path, 4), Document::Mode::Rich);
    }

    void duplicateTab()
    {
        MainWindow *w = win();
        const int before = w->tabCount();
        const QString text = w->currentEditor()->document()->toPlainText();
        QVERIFY(w->findChild<QAction *>(QStringLiteral("file.duplicate")));
        w->findChild<QAction *>(QStringLiteral("file.duplicate"))->trigger();
        QCOMPARE(w->tabCount(), before + 1);
        QVERIFY(w->currentDoc()->isUntitled());
        QCOMPARE(w->currentEditor()->document()->toPlainText(), text);
    }

    void missingFileComesBack()
    {
        MainWindow *w = win();
        const QString path = dir + QStringLiteral("/vuelve.txt");
        writeFile(path, "contenido");
        inkApp()->openFiles({path}, w);
        Document *d = w->currentDoc();
        QCOMPARE(d->path, path);
        QFile::rename(path, path + QStringLiteral(".bak"));
        QTRY_VERIFY_WITH_TIMEOUT(d->isModified(), 4000); // noticed the file is gone
        QFile::rename(path + QStringLiteral(".bak"), path);
        QTRY_VERIFY_WITH_TIMEOUT(!d->isModified(), 4000); // same content back: linked again
        QCOMPARE(d->path, path);
    }

    void manyTabsShareTheRoom()
    {
        MainWindow *w = win();
        w->resize(900, 600);
        const int before = w->tabCount();
        const QStringList names = {QStringLiteral("Hoy"), QStringLiteral("Un nombre de nota bastante largo que no cabe"),
                                   QStringLiteral("Ideas"), QStringLiteral("Otra nota con un nombre muy largo tambien")};
        for (int round = 0; round < 3; ++round)
            for (const QString &n : names) {
                w->newTab();
                QTest::keyClicks(w->currentEditor()->widget(), n);
            }
        QCoreApplication::processEvents();
        auto *bar = w->findChild<TabBar *>();
        QVERIFY(bar);
        const QFontMetrics fm(bar->font());
        int shortWidth = 0, longWidth = 0;
        for (int i = before; i < bar->count(); ++i) {
            const int width = bar->tabRect(i).width();
            if (bar->tabText(i).size() <= 5) {
                // Short names are never squeezed out of sight...
                QVERIFY2(width >= fm.horizontalAdvance(bar->tabText(i)) + 50, qPrintable(bar->tabText(i)));
                shortWidth = width;
            } else {
                // ...while the long ones share what is left evenly.
                if (longWidth)
                    QCOMPARE(width, longWidth);
                longWidth = width;
            }
        }
        QVERIFY(longWidth >= 96);
        QVERIFY(longWidth < fm.horizontalAdvance(names[1]));
        QVERIFY(shortWidth < longWidth + 1);
        while (w->tabCount() > before)
            w->closeTab(w->tabCount() - 1);
    }

    void newLinesScrollToTheBottom()
    {
        MainWindow *w = win();
        w->resize(900, 400);
        w->newTab();
        QWidget *ed = w->currentEditor()->widget();
        auto *area = qobject_cast<QAbstractScrollArea *>(ed);
        QVERIFY(area);
        for (int i = 0; i < 40; ++i) {
            QTest::keyClicks(ed, QStringLiteral("linea %1").arg(i));
            QTest::keyClick(ed, Qt::Key_Return);
            QCoreApplication::processEvents();
            QScrollBar *sb = area->verticalScrollBar();
            if (sb->maximum() > 0)
                QCOMPARE(sb->value(), sb->maximum());
        }
        QVERIFY(area->verticalScrollBar()->maximum() > 0);
        // Up in the text, the view only follows the caret.
        QTest::keyClick(ed, Qt::Key_Home, Qt::ControlModifier);
        QCoreApplication::processEvents();
        QCOMPARE(area->verticalScrollBar()->value(), 0);
        w->closeTab(w->tabCount() - 1);
    }

    void tabsScrollWhenTheyOverflow()
    {
        MainWindow *w = win();
        w->resize(700, 500);
        const int before = w->tabCount();
        QCoreApplication::processEvents();
        const int maxBefore = w->findChild<TabStrip *>()->maxOffset();
        for (int i = 0; i < 14; ++i) {
            w->newTab();
            QTest::keyClicks(w->currentEditor()->widget(), QStringLiteral("Una nota con nombre largo %1").arg(i));
        }
        QCoreApplication::processEvents();
        auto *strip = w->findChild<TabStrip *>();
        QVERIFY(strip);
        TabBar *bar = strip->tabBar();
        QVERIFY(strip->maxOffset() > 0);
        // The bar never scrolls by itself: the strip moves it.
        QCOMPARE(bar->tabRect(0).left(), 0);
        auto visible = [&](int i) {
            const QRect r = bar->tabRect(i).translated(bar->pos());
            return r.left() >= 0 && r.right() < strip->width();
        };
        // The new tab, last, is in view; the earlier ones are behind the left edge.
        QTRY_VERIFY(visible(bar->count() - 1));
        QVERIFY(strip->offset() > 0);
        auto *left = strip->findChildren<QAbstractButton *>(Qt::FindDirectChildrenOnly).value(0);
        QVERIFY(left && left->isVisible());

        // The wheel scrolls back without switching tabs.
        const int current = bar->currentIndex();
        for (int i = 0; i < 60 && strip->offset() > 0; ++i) {
            QWheelEvent wheel(QPointF(50, 10), strip->mapToGlobal(QPointF(50, 10)), QPoint(), QPoint(0, 120), Qt::NoButton,
                              Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(bar, &wheel);
            QTest::qWait(30);
        }
        QTRY_COMPARE(strip->offset(), 0);
        QCOMPARE(bar->currentIndex(), current);
        QVERIFY(!left->isVisible());

        // Choosing a hidden tab brings it into view.
        w->setCurrentIndex(bar->count() - 2);
        QTRY_VERIFY(visible(bar->count() - 2));
        while (w->tabCount() > before)
            w->closeTab(w->tabCount() - 1);
        QTRY_COMPARE(strip->maxOffset(), maxBefore);
        QTRY_VERIFY(strip->offset() <= strip->maxOffset());
        QCOMPARE(strip->tabBar()->pos().x(), -strip->offset());
    }

    void settingsSurviveARestart()
    {
        // The first group used to be written as [%General] and read back
        // under another name, so it always came back with its defaults.
        Settings &s = cfg();
        const Settings before = s;
        s.language = QStringLiteral("de");
        s.closedMax = 33;
        s.save();
        Settings loaded;
        loaded.load();
        QCOMPARE(loaded.language, QStringLiteral("de"));
        QCOMPARE(loaded.closedMax, 33);
        s = before;
        s.save();

        // A settings file carries preferences to another computer, not its recent files.
        Settings mine = before;
        mine.fontSize = 17;
        mine.shortcuts.insert(QStringLiteral("edit.find"), QStringLiteral("Ctrl+J"));
        mine.recentFiles = {QStringLiteral("/secreto.md")};
        const QString file = dir + QStringLiteral("/ajustes.ini");
        QVERIFY(mine.exportTo(file));
        QVERIFY(!readFile(file).contains(QStringLiteral("secreto")));
        Settings other = before;
        other.recentFiles = {QStringLiteral("/mio.md")};
        QVERIFY(other.importFrom(file));
        QCOMPARE(other.fontSize, 17.0);
        QCOMPARE(other.shortcuts.value(QStringLiteral("edit.find")), QStringLiteral("Ctrl+J"));
        QCOMPARE(other.recentFiles, QStringList{QStringLiteral("/mio.md")});
        writeFile(dir + QStringLiteral("/vacio.ini"), "");
        QVERIFY(!other.importFrom(dir + QStringLiteral("/vacio.ini")));
        s = before;
        s.save();
    }

    void languageChangesAtOnce()
    {
        MainWindow *w = win();
        auto menuTitle = [w] { return w->findChild<QMenuBar *>()->actions().value(0)->text(); };
        cfg().language = QStringLiteral("es");
        inkApp()->applySettings();
        QCOMPARE(menuTitle(), QStringLiteral("&Archivo"));
        QCOMPARE(w->findChild<QAction *>(QStringLiteral("file.newTab"))->text(), QStringLiteral("Nueva pestaña"));
        cfg().language = QStringLiteral("en");
        inkApp()->applySettings();
        QCOMPARE(menuTitle(), QStringLiteral("&File"));
        QCOMPARE(w->findChild<QAction *>(QStringLiteral("file.newTab"))->text(), QStringLiteral("New tab"));
        // Every menu still works after the rebuild.
        QVERIFY(w->findChild<QMenuBar *>()->actions().size() >= 5);
        const QList<QPair<QString, QString>> others{{QStringLiteral("pt"), QStringLiteral("Nova aba")},
                                                    {QStringLiteral("fr"), QStringLiteral("Nouvel onglet")},
                                                    {QStringLiteral("de"), QStringLiteral("Neuer Tab")},
                                                    {QStringLiteral("it"), QStringLiteral("Nuova scheda")}};
        for (const auto &[code, text] : others) {
            cfg().language = code;
            inkApp()->applySettings();
            QCOMPARE(w->findChild<QAction *>(QStringLiteral("file.newTab"))->text(), text);
        }

        // An open Preferences window is rebuilt in the new language, on the same page.
        inkApp()->showPreferences(w, 4);
        cfg().language = QStringLiteral("es");
        inkApp()->applySettings();
        QTRY_VERIFY([] {
            for (QWidget *t : QApplication::topLevelWidgets())
                if (auto *p = qobject_cast<PreferencesDialog *>(t); p && p->isVisible() && p->windowTitle() == u"Preferencias")
                    return p->currentPage() == 4;
            return false;
        }());
        for (QWidget *t : QApplication::topLevelWidgets())
            if (qobject_cast<PreferencesDialog *>(t))
                t->close();
        cfg().language = QStringLiteral("en");
        inkApp()->applySettings();
    }

#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    void desktopIntegration()
    {
        qputenv("INKLING_DESKTOP_TEST", "1");
        const QString data = dir + QStringLiteral("/data"), config = dir + QStringLiteral("/config");

        // recently-used.xbel: created, then updated in place without touching other apps' entries.
        const QString xbel = data + QStringLiteral("/recently-used.xbel");
        QDir().mkpath(data);
        {
            QFile f(xbel);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xbel version=\"1.0\" "
                    "xmlns:bookmark=\"http://www.freedesktop.org/standards/desktop-bookmarks\" "
                    "xmlns:mime=\"http://www.freedesktop.org/standards/shared-mime-info\">\n"
                    "<bookmark href=\"file:///otra/foto.png\" added=\"2026-01-01T00:00:00Z\" modified=\"2026-01-01T00:00:00Z\" "
                    "visited=\"2026-01-01T00:00:00Z\"><info><metadata owner=\"http://freedesktop.org\">"
                    "<mime:mime-type type=\"image/png\"/><bookmark:applications><bookmark:application name=\"Gwenview\" "
                    "exec=\"&apos;gwenview %u&apos;\" modified=\"2026-01-01T00:00:00Z\" count=\"3\"/>"
                    "</bookmark:applications></metadata></info></bookmark>\n</xbel>\n");
        }
        const QString note = dir + QStringLiteral("/con espacio.md");
        QVERIFY(QFile(note).open(QIODevice::WriteOnly));
        platform::addRecentDocument(note);
        platform::addRecentDocument(note);
        QFile f(xbel);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(f.readAll());
        QVERIFY(text.contains(u"file:///otra/foto.png"));
        QVERIFY(text.contains(u"name=\"Gwenview\""));
        QVERIFY(text.contains(u"con%20espacio.md"));
        QCOMPARE(text.count(u"con%20espacio.md"), 1);
        QVERIFY(text.contains(u"type=\"text/markdown\""));
        QVERIFY(text.contains(u"name=\"inkling\""));
        QVERIFY(text.contains(u"count=\"2\""));

        // The template goes into XDG_TEMPLATES_DIR, never into the home folder.
        QDir().mkpath(config);
        QFile dirs(config + QStringLiteral("/user-dirs.dirs"));
        QVERIFY(dirs.open(QIODevice::WriteOnly));
        dirs.write(QStringLiteral("XDG_TEMPLATES_DIR=\"%1/Plantillas\"\n").arg(dir).toUtf8());
        dirs.close();
        QVERIFY(!platform::installTemplate(QStringLiteral("Documento Markdown"))); // the folder does not exist
        QDir().mkpath(dir + QStringLiteral("/Plantillas"));
        QVERIFY(platform::installTemplate(QStringLiteral("Documento Markdown")));
        QVERIFY(QFileInfo::exists(dir + QStringLiteral("/Plantillas/Documento Markdown.md")));

        // One-shot autostart entry: written when the session ends, gone at the next start.
        const QString autostart = config + QStringLiteral("/autostart/inkling-reopen.desktop");
        platform::rememberForNextLogin();
        QFile a(autostart);
        QVERIFY(a.open(QIODevice::ReadOnly));
        const QString entry = QString::fromUtf8(a.readAll());
        a.close();
        QVERIFY(entry.contains(QStringLiteral("Exec=\"") + QCoreApplication::applicationFilePath() + QStringLiteral("\" --restore-session")));
        platform::startup(true);
        QVERIFY(!QFileInfo::exists(autostart));
        qunsetenv("INKLING_DESKTOP_TEST");
    }

    void adoptsDataFromAnOldName()
    {
        // The Flatpak's notes under its old name come along once, into an
        // empty folder, and never over what is already there.
        QTemporaryDir tmp;
        const QString from = tmp.path() + QStringLiteral("/old"), to = tmp.path() + QStringLiteral("/new");
        QVERIFY(!platform::adoptData(from, to)); // nothing to adopt
        QDir().mkpath(from + QStringLiteral("/session/docs"));
        auto write = [](const QString &path, const QByteArray &data) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(data);
        };
        write(from + QStringLiteral("/session/docs/a.txt"), "nota sin guardar");
        write(from + QStringLiteral("/session/session.json"), "{}");
        write(from + QStringLiteral("/instance.lock"), "123");
        QVERIFY(platform::adoptData(from, to));
        QFile a(to + QStringLiteral("/session/docs/a.txt"));
        QVERIFY(a.open(QIODevice::ReadOnly));
        QCOMPARE(a.readAll(), QByteArray("nota sin guardar"));
        QVERIFY(QFileInfo::exists(to + QStringLiteral("/session/session.json")));
        QVERIFY(!QFileInfo::exists(to + QStringLiteral("/instance.lock")));
        QVERIFY(QFileInfo::exists(from + QStringLiteral("/session/docs/a.txt"))); // copied, not moved

        write(from + QStringLiteral("/session/docs/b.txt"), "otra");
        QVERIFY(!platform::adoptData(from, to)); // only into an empty folder
        QVERIFY(!QFileInfo::exists(to + QStringLiteral("/session/docs/b.txt")));
    }
#endif

    void encodingsThatLoseCharacters()
    {
        QVERIFY(Document::canEncode(QStringLiteral("año, café"), Document::Enc::Latin1));
        QVERIFY(!Document::canEncode(QStringLiteral("€ and 日本"), Document::Enc::Latin1));
        QVERIFY(Document::canEncode(QStringLiteral("€ and 日本"), Document::Enc::Utf8));
        QVERIFY(Document::canEncode(QStringLiteral("€ and 日本"), Document::Enc::Utf16LE));
    }

    void warnsWhenNotesCannotBeWritten()
    {
#ifdef Q_OS_UNIX
        if (::geteuid() == 0)
            QSKIP("root writes into read-only folders");
#endif
        MainWindow *w = win();
        auto *bar = w->findChild<QLabel *>(QStringLiteral("Banner"));
        QVERIFY(bar);
        QVERIFY(!bar->isVisibleTo(w));
        const QString docs = inkApp()->session()->root() + QStringLiteral("/session/docs");
        QFile::setPermissions(docs, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        w->newTab();
        QTest::keyClicks(w->currentEditor()->widget(), QStringLiteral("no space"));
        inkApp()->session()->flushNow(true);
        QTRY_VERIFY(bar->isVisibleTo(w));
        QVERIFY(bar->text().contains(QDir::toNativeSeparators(inkApp()->session()->root())));
        QFile::setPermissions(docs, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        // Retried on its own, without typing again.
        QTRY_VERIFY_WITH_TIMEOUT(!bar->isVisibleTo(w), 10000);
        QCOMPARE(inkApp()->session()->readContent(w->currentDoc()->id()), QStringLiteral("no space"));
        w->closeTab(w->tabCount() - 1);
    }

    void versionsCompare()
    {
        QVERIFY(Updates::isNewer(QStringLiteral("v1.0.1"), QStringLiteral("1.0.0")));
        QVERIFY(Updates::isNewer(QStringLiteral("1.10.0"), QStringLiteral("1.9.9")));
        QVERIFY(Updates::isNewer(QStringLiteral("v2"), QStringLiteral("1.9")));
        QVERIFY(!Updates::isNewer(QStringLiteral("v1.0.0"), QStringLiteral("1.0.0")));
        QVERIFY(!Updates::isNewer(QStringLiteral("1.0"), QStringLiteral("1.0.0")));
        QVERIFY(!Updates::isNewer(QStringLiteral("v0.9.9"), QStringLiteral("1.0.0")));
        QVERIFY(!Updates::isNewer(QStringLiteral("v1.0.0-beta"), QStringLiteral("1.0.0")));
    }

    // [[links]] between notes open them; footnotes go to what they say.
    void noteLinksAndFootnotes()
    {
        MainWindow *w = win();
        const QString a = dir + QStringLiteral("/vault/a.md");
        QDir().mkpath(dir + QStringLiteral("/vault/sub"));
        writeFile(dir + QStringLiteral("/vault/sub/Otra nota.md"), "# Otra\n");
        writeFile(a, "Ver [[Otra nota|la otra]] y un dato[^1].\n\n[^1]: Fuente.\n");
        inkApp()->openFiles({a}, w);
        auto *e = qobject_cast<RichEditor *>(w->currentEditor()->widget());
        QVERIFY(e);
        QCOMPARE(w->currentDoc()->path, a);
        auto pointAt = [e](int position) {
            QTextCursor c(e->document());
            c.setPosition(position);
            const QRect r = e->QTextEdit::cursorRect(c);
            return QPoint(r.left() + 3, r.center().y());
        };
        const QString text = e->document()->toPlainText();
        // The footnote mark goes to its line...
        QTest::mouseClick(e->viewport(), Qt::LeftButton, Qt::ControlModifier, pointAt(int(text.indexOf(u"[^1]")) + 1));
        QCOMPARE(e->textCursor().block().text(), QStringLiteral("[^1]: Fuente."));
        // ...and the wiki link opens the note, found in a folder below.
        QTest::qWait(QApplication::doubleClickInterval() + 50); // not a double click
        QTest::mouseClick(e->viewport(), Qt::LeftButton, Qt::ControlModifier, pointAt(int(text.indexOf(u"[[")) + 3));
        QTRY_COMPARE(w->currentDoc()->path, dir + QStringLiteral("/vault/sub/Otra nota.md"));

        // Typed by hand, it is shown and saved as a link too.
        inkApp()->openFiles({a}, w);
        e = qobject_cast<RichEditor *>(w->currentEditor()->widget());
        QTextCursor end(e->document());
        end.movePosition(QTextCursor::End);
        e->setTextCursor(end);
        QTest::keyClicks(e, QStringLiteral(" [[tercera]] y $x_1$"));
        end.movePosition(QTextCursor::End);
        QTextCursor in(e->document());
        in.setPosition(end.position() - 10);
        QVERIFY(in.charFormat().boolProperty(md::RawProp));
        QVERIFY(md::save(e->document()).endsWith(u"[^1]: Fuente.\n [[tercera]] y $x_1$"));
    }

    void severalCursors()
    {
        MainWindow *w = win();
        const QString path = dir + QStringLiteral("/cursores.txt");
        writeFile(path, "uno\ndos\ntres\n");
        inkApp()->openFiles({path}, w);
        Editor *e = w->currentEditor();
        auto *p = qobject_cast<QPlainTextEdit *>(e->widget());
        QVERIFY(p);
        QTRY_VERIFY(p->isVisible());
        p->setFocus();
        p->moveCursor(QTextCursor::Start);
        e->addCursorVertically(1);
        e->addCursorVertically(1);
        QCOMPARE(e->cursorCount(), 3);
        QTest::keyClicks(p, QStringLiteral("- "));
        QCOMPARE(p->toPlainText(), QStringLiteral("- uno\n- dos\n- tres\n"));
        QTest::keyClick(p, Qt::Key_End);
        QTest::keyClick(p, Qt::Key_Backspace);
        QCOMPARE(p->toPlainText(), QStringLiteral("- un\n- do\n- tre\n"));
        p->undo();
        QCOMPARE(p->toPlainText(), QStringLiteral("- uno\n- dos\n- tres\n"));
        QTest::keyClick(p, Qt::Key_Escape);
        QCOMPARE(e->cursorCount(), 1);

        // Alt and a drag pick a column: the same stretch of each line.
        p->setPlainText(QStringLiteral("abcde\nabcde\nabcde\n"));
        auto pointAt = [p](int block, int column) {
            QTextCursor c(p->document()->findBlockByNumber(block));
            c.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, column);
            const QRect r = p->cursorRect(c);
            return QPoint(r.left(), r.center().y());
        };
        auto send = [p](QEvent::Type type, QPoint at, Qt::MouseButtons buttons) {
            QMouseEvent ev(type, at, p->viewport()->mapToGlobal(at), Qt::LeftButton, buttons, Qt::AltModifier);
            QApplication::sendEvent(p->viewport(), &ev);
        };
        send(QEvent::MouseButtonPress, pointAt(0, 1), Qt::LeftButton);
        send(QEvent::MouseMove, pointAt(1, 3), Qt::LeftButton);
        send(QEvent::MouseMove, pointAt(2, 3), Qt::LeftButton);
        send(QEvent::MouseButtonRelease, pointAt(2, 3), Qt::NoButton);
        QCOMPARE(e->cursorCount(), 3);
        e->copy();
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("bc\nbc\nbc"));
        // One copied line goes to each cursor.
        QGuiApplication::clipboard()->setText(QStringLiteral("1\n2\n3"));
        e->paste();
        QCOMPARE(p->toPlainText(), QStringLiteral("a1de\na2de\na3de\n"));

        // Every place with the same word, changed at once.
        QTest::keyClick(p, Qt::Key_Escape);
        p->setPlainText(QStringLiteral("gato perro gato\ngato"));
        p->moveCursor(QTextCursor::Start);
        e->selectAllOccurrences();
        QCOMPARE(e->cursorCount(), 3);
        QTest::keyClicks(p, QStringLiteral("loro"));
        QCOMPARE(p->toPlainText(), QStringLiteral("loro perro loro\nloro"));
        // A plain click goes back to one cursor.
        QTest::mouseClick(p->viewport(), Qt::LeftButton, Qt::NoModifier, pointAt(0, 1));
        QCOMPARE(e->cursorCount(), 1);
    }

    // Screen readers need a name for every button, even icon-only ones.
    void buttonsHaveNames()
    {
        MainWindow *w = win();
        QStringList missing;
        for (QAbstractButton *b : w->findChildren<QAbstractButton *>())
            if (b->text().isEmpty() && b->accessibleName().isEmpty() && !b->isHidden()
                && !b->objectName().startsWith(u"qt_") && !b->inherits("QLineEditIconButton")) // Qt's own
                missing << QString::fromLatin1(b->metaObject()->className()) + u' ' + b->objectName() + u' ' + QString::fromLatin1(b->parentWidget()->metaObject()->className()) + u'/' + b->parentWidget()->objectName();
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral("; "))));
        QVERIFY(!w->currentEditor()->widget()->accessibleName().isEmpty());
    }

    void splitView()
    {
        MainWindow *w = win();
        w->show();
        w->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(w));
        w->newTab();
        Document *left = w->currentDoc();
        w->newTab();
        Document *right = w->currentDoc();
        w->setCurrentIndex(w->documents().indexOf(left));
        w->showBeside(right);
        QCOMPARE(w->besideDoc(), right);
        QCOMPARE(w->currentDoc(), left);
        DocPage *lp = w->pageFor(left), *rp = w->pageFor(right);
        QVERIFY(lp && rp && rp->editor());
        QTRY_VERIFY(lp->isVisible() && rp->isVisible());
        // Typing on the right makes its tab the current one.
        rp->editor()->widget()->setFocus();
        QTRY_COMPARE(w->currentDoc(), right);
        QTest::keyClicks(rp->editor()->widget(), QStringLiteral("derecha"));
        QCOMPARE(right->contentText(), QStringLiteral("derecha"));
        QVERIFY(lp->isVisible());
        // Closing the tab on the right ends the split.
        QVERIFY(w->closeTab(w->documents().indexOf(right)));
        QCOMPARE(w->besideDoc(), nullptr);
        QCOMPARE(w->currentPage()->isVisible(), true);
        // Showing the current tab beside moves a neighbour to the left.
        w->showBeside(left);
        QCOMPARE(w->besideDoc(), left);
        QVERIFY(w->currentDoc() != left);
        w->closeSplit();
        QCOMPARE(w->besideDoc(), nullptr);
        QVERIFY(w->closeTab(w->documents().indexOf(left)));
    }

    void updateNoticeShows()
    {
        MainWindow *w = inkApp()->lastActiveWindow();
        QVERIFY(w);
        QToolButton *b = w->findChild<QToolButton *>(QStringLiteral("UpdateNotice"));
        QVERIFY(b);
        QVERIFY(!b->isVisibleTo(w));
        if (qEnvironmentVariableIsEmpty("INKLING_NETWORK_TESTS"))
            QSKIP("Set INKLING_NETWORK_TESTS=1 to ask GitHub");
        const QString version = QCoreApplication::applicationVersion();
        QCoreApplication::setApplicationVersion(QStringLiteral("0.0.1"));
        inkApp()->updates()->check();
        QTRY_VERIFY_WITH_TIMEOUT(b->isVisibleTo(w), 20000);
        qInfo() << b->text() << inkApp()->updates()->url();
#ifdef Q_OS_LINUX
        // An AppImage replaces itself with the verified download.
        const QString appImage = dir + QStringLiteral("/Inkling-old.AppImage");
        writeFile(appImage, "old");
        qputenv("APPIMAGE", appImage.toUtf8());
        qputenv("INKLING_UPDATE_TEST", "1");
        Updates *u = inkApp()->updates();
        QCOMPARE(Updates::kind(), Updates::Kind::AppImage);
        QVERIFY(u->canInstall());
        u->install(w);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(appImage).size() > 1000000, 120000);
        QVERIFY(QFileInfo(appImage).isExecutable());
        const auto leftovers = [](const QString &where) {
            return QDir(where).entryList({QStringLiteral(".inkling-update-*")}, QDir::Hidden | QDir::Dirs);
        };
        QTRY_VERIFY(leftovers(dir).isEmpty());

        // The same by itself: nothing is asked, and the notice says it is ready.
        writeFile(appImage, "old");
        QVERIFY(!u->isReady());
        u->check(true);
        QTRY_VERIFY_WITH_TIMEOUT(u->isReady(), 120000);
        QVERIFY(QFileInfo(appImage).size() > 1000000);
        QVERIFY(QFileInfo(appImage).isExecutable());
        QVERIFY(leftovers(dir).isEmpty());
        qunsetenv("APPIMAGE");

        // A .deb or .rpm is downloaded, checked and named for its package
        // manager (the tests stop before the password prompt).
        for (const char *kindName : {"deb", "rpm"}) {
            qputenv("INKLING_UPDATE_TEST_KIND", kindName);
            const Updates::Kind k = Updates::kind();
            QVERIFY(k == Updates::Kind::Deb || k == Updates::Kind::Rpm);
            QVERIFY(u->canInstall());
            const QString tmp = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
            const QString name = Updates::assetName(k, u->latest());
            u->install(w);
            const auto size = [&] {
                qint64 n = 0;
                for (const QString &d : leftovers(tmp))
                    n = qMax(n, QFileInfo(tmp + u'/' + d + u'/' + name).size());
                return n;
            };
            QTRY_VERIFY_WITH_TIMEOUT(size() > 300000, 120000);
        }
        qunsetenv("INKLING_UPDATE_TEST_KIND");
        qunsetenv("INKLING_UPDATE_TEST");
#endif
        QCoreApplication::setApplicationVersion(version);
    }

    void switchingModeRenamesTheFileOnSave()
    {
        MainWindow *w = win();
        const QString txt = dir + QStringLiteral("/lista.txt");
        writeFile(txt, "uno\ndos\n");
        inkApp()->openFiles({txt}, w);
        Document *d = w->currentDoc();
        QCOMPARE(d->mode, Document::Mode::Plain);
        QAction *rich = w->findChild<QAction *>(QStringLiteral("format.richMode"));
        rich->setChecked(false);
        rich->trigger(); // toggles it on
        QCOMPARE(d->mode, Document::Mode::Rich);
        QVERIFY(d->isModified()); // so that saving it is offered
        QVERIFY(w->saveDocument(d, false));
        const QString md = dir + QStringLiteral("/lista.md");
        QCOMPARE(d->path, md);
        QVERIFY(QFileInfo::exists(md));
        QVERIFY(!QFileInfo::exists(txt));
        QCOMPARE(readFile(md), QStringLiteral("uno\ndos\n"));
        QCOMPARE(Document::modeForPath(md, 10), Document::Mode::Rich);

        // And back: Markdown to plain text becomes a .txt again.
        rich->setChecked(true);
        rich->trigger(); // toggles it off
        QCOMPARE(d->mode, Document::Mode::Plain);
        QVERIFY(w->saveDocument(d, false));
        QCOMPARE(d->path, txt);
        QVERIFY(!QFileInfo::exists(md));
        w->closeTab(w->currentIndex());
    }

    void imagesInNotes()
    {
        QDir(dir).mkpath(QStringLiteral("pics"));
        QImage red(40, 20, QImage::Format_RGB32);
        red.fill(Qt::red);
        QVERIFY(red.save(dir + QStringLiteral("/pics/red.png")));
        const QString path = dir + QStringLiteral("/fotos.md");
        writeFile(path, "Mira ![rojo](pics/red.png) y ![falta](pics/no.png)\n");
        MainWindow *w = win();
        inkApp()->openFiles({path}, w);
        Document *d = w->currentDoc();
        QCOMPARE(d->path, path);
        QTextDocument *td = d->text();
        const QImage shown = td->resource(QTextDocument::ImageResource, QUrl(QStringLiteral("pics/red.png"))).value<QImage>();
        QCOMPARE(shown.size(), QSize(40, 20));
        QCOMPARE(shown.pixelColor(5, 5), QColor(Qt::red));
        // A missing one shows a box with its name instead of nothing.
        QVERIFY(!td->resource(QTextDocument::ImageResource, QUrl(QStringLiteral("pics/no.png"))).value<QImage>().isNull());
        QVERIFY(td->documentLayout()->blockBoundingRect(td->firstBlock()).height() >= 20);
        {
            // Printing and PDF export work on a copy.
            std::unique_ptr<QTextDocument> copy(td->clone());
            QCOMPARE(copy->resource(QTextDocument::ImageResource, QUrl(QStringLiteral("pics/red.png"))).value<QImage>().size(), QSize(40, 20));
        }

        // A pasted picture is stored next to the note.
        Editor *e = w->currentEditor();
        QTextCursor c = e->textCursor();
        c.movePosition(QTextCursor::End);
        e->setTextCursor(c);
        auto *m = new QMimeData;
        QImage blue(10, 10, QImage::Format_RGB32);
        blue.fill(Qt::blue);
        m->setImageData(blue);
        QGuiApplication::clipboard()->setMimeData(m);
        e->paste();
        const QStringList saved = QDir(dir + QStringLiteral("/images")).entryList({QStringLiteral("*.png")});
        QCOMPARE(saved.size(), 1);
        QVERIFY(d->contentText().contains(QStringLiteral("![](images/") + saved.first() + u')'));
        QCOMPARE(QImage(dir + QStringLiteral("/images/") + saved.first()).pixelColor(1, 1), QColor(Qt::blue));
        QString err;
        QVERIFY(d->saveToFile(path, &err));
        QVERIFY(readFile(path).startsWith(QStringLiteral("Mira ![rojo](pics/red.png) y ![falta](pics/no.png)\n![](images/")));

        // A note that was never saved keeps them in the data folder.
        w->newTab();
        QGuiApplication::clipboard()->setMimeData(m = new QMimeData);
        m->setImageData(blue);
        w->currentEditor()->paste();
        const QString text = w->currentDoc()->contentText();
        QVERIFY2(text.startsWith(QStringLiteral("![](") + Settings::dataDir() + QStringLiteral("/images/image-")), qPrintable(text));
        w->closeTab(w->currentIndex());
    }

    void exportsHtml()
    {
        QDir(dir).mkpath(QStringLiteral("web"));
        QImage green(4, 4, QImage::Format_RGB32);
        green.fill(Qt::green);
        QVERIFY(green.save(dir + QStringLiteral("/web/g.png")));
        const QString path = dir + QStringLiteral("/web/pagina.md");
        writeFile(path, "# Hola\n**negrita** ![verde](g.png) ![fuera](https://e.org/x.png)\n");
        MainWindow *w = win();
        inkApp()->openFiles({path}, w);
        const QString out = dir + QStringLiteral("/pagina.html");
        QVERIFY(w->exportHtml(w->currentDoc(), out));
        const QString html = readFile(out);
        QVERIFY(html.startsWith(QStringLiteral("<!DOCTYPE html>")));
        QVERIFY(html.contains(QStringLiteral("<title>pagina.md</title>")));
        QVERIFY(html.contains(QStringLiteral("<h1>Hola</h1>")));
        QVERIFY(html.contains(QStringLiteral("<img src=\"data:image/png;base64,")));
        QVERIFY(html.contains(QStringLiteral("<img src=\"https://e.org/x.png\" alt=\"fuera\">")));
        w->closeTab(w->currentIndex());
    }

    void exportsWithPandoc()
    {
#ifdef Q_OS_UNIX
        // A stand-in for pandoc: records its arguments and what it was given.
        const QString fake = dir + QStringLiteral("/fake-pandoc");
        writeFile(fake, "#!/bin/sh\n"
                        "case \"$2\" in *wikilinks*) echo 'Unknown extension: wikilinks_title_after_pipe' >&2; exit 23;; esac\n"
                        "echo \"$@\" > \"$0.args\"\n"
                        "while [ \"$1\" != --output ]; do shift; done\n"
                        "cat > \"$2\"\n");
        QFile::setPermissions(fake, QFile::permissions(fake) | QFile::ExeOwner);
        qputenv("INKLING_PANDOC", fake.toUtf8());
        const QString path = dir + QStringLiteral("/web/pandoc.md");
        writeFile(path, "# Título\n\nVer [[otra]].\n");
        MainWindow *w = win();
        inkApp()->openFiles({path}, w);
        const QString out = dir + QStringLiteral("/salida.docx");
        QVERIFY(w->exportPandoc(w->currentDoc(), out));
        QCOMPARE(readFile(out), QStringLiteral("# Título\n\nVer [[otra]].\n"));
        // Older pandoc without wiki links: plain Markdown the second time.
        QVERIFY(readFile(fake + QStringLiteral(".args")).startsWith(QStringLiteral("--from markdown --standalone")));
        qunsetenv("INKLING_PANDOC");
        w->closeTab(w->currentIndex());
#else
        QSKIP("Uses a shell script as pandoc");
#endif
    }

    void systemAccent()
    {
        const QString before = cfg().accent;
        cfg().accent = QStringLiteral("system");
        inkApp()->applyTheme();
        QVERIFY(theme::systemAccent().isValid());
        QCOMPARE(theme::current().accent, theme::systemAccent());
        cfg().accent = QStringLiteral("#ff0000");
        inkApp()->applyTheme();
        QCOMPARE(theme::current().accent, QColor(Qt::red));
        cfg().accent = before;
        inkApp()->applyTheme();
    }

    void findInAllTabs()
    {
        MainWindow *w = win();
        w->newTab();
        QTest::keyClicks(w->currentEditor()->widget(), QStringLiteral("una aguja en el pajar"));
        Document *target = w->currentDoc();
        w->newTab();
        QTest::keyClicks(w->currentEditor()->widget(), QStringLiteral("nada que ver"));

        w->findInAllTabs();
        auto *palette = w->findChild<CommandPalette *>();
        QVERIFY(palette && palette->isVisible());
        auto *edit = palette->findChild<QLineEdit *>();
        auto *list = palette->findChild<QListWidget *>();
        QTest::keyClicks(edit, QStringLiteral("AGUJA"));
        QTRY_VERIFY(list->count() >= 1);
        QCOMPARE(list->item(0)->text(), QStringLiteral("una aguja en el pajar"));
        QTest::keyClick(edit, Qt::Key_Return);
        QVERIFY(!palette->isVisible());
        QCOMPARE(w->currentDoc(), target);
        QCOMPARE(w->currentEditor()->textCursor().selectedText(), QStringLiteral("aguja"));
        QCOMPARE(w->currentEditor()->textCursor().selectionStart(), 4);
        w->closeTab(w->currentIndex());
        w->closeTab(w->currentIndex());
    }

    void zzLeaveTwoWindows()
    {
        // Runs last: quitting with two windows must keep both in the session.
        MainWindow *w = win();
        QVERIFY(w->tabCount() >= 2);
        inkApp()->detachToNewWindow(w->currentDoc(), w, QPoint(50, 50));
        QCOMPARE(inkApp()->windows().size(), 2);
    }
};

int main(int argc, char **argv)
{
    QTemporaryDir tmp;
    // INKLING_TEST_DIR keeps the session around so a real launch can be checked afterwards.
    const QString base = qEnvironmentVariableIsSet("INKLING_TEST_DIR") ? qEnvironmentVariable("INKLING_TEST_DIR") : tmp.path();
    qputenv("XDG_DATA_HOME", (base + QStringLiteral("/data")).toUtf8());
    qputenv("XDG_CONFIG_HOME", (base + QStringLiteral("/config")).toUtf8());
    qputenv("INKLING_SKIP_WELCOME", "1");
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    App app(argc, argv);
    if (!app.start({}, false))
        return 1;
    TestApp t;
    t.dir = base;
    const int r = QTest::qExec(&t, argc, argv);
    app.quitApp();
    return r;
}

#include "test_app.moc"
