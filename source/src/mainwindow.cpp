#include "mainwindow.h"
#include "actions.h"
#include "app.h"
#include "commandpalette.h"
#include "dialogs.h"
#include "docpage.h"
#include "document.h"
#include "editor.h"
#include "findbar.h"
#include "formatbar.h"
#include "header.h"
#include "historydialog.h"
#include "icons.h"
#include "updates.h"
#include "outline.h"
#include "session.h"
#include "images.h"
#include "settings.h"
#include "statusbar.h"
#include "tabbar.h"
#include "textops.h"
#include "theme.h"
#include "winframe.h"
#include "framedialog.h"

#include <QActionGroup>
#include <QBoxLayout>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDirIterator>
#include <QDir>
#include <QDrag>
#include <QFileDialog>
#include <QImageReader>
#include <QMimeDatabase>
#include <QSaveFile>
#include <QStringDecoder>
#include <QFileInfo>
#include <QJsonArray>
#include <QAbstractButton>
#include <QLabel>
#include <QJsonObject>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QPageLayout>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextList>
#include <QToolButton>
#include <QWindow>

namespace {
const QString kTabMime = QStringLiteral("application/x-inkling-tab");

int countWords(QStringView s)
{
    int n = 0;
    bool in = false;
    for (QChar c : s) {
        const bool w = c.isLetterOrNumber() || ((c == u'\'' || c == u'’' || c == u'-') && in);
        if (w && !in)
            ++n;
        in = w;
    }
    return n;
}

QHash<QString, Icon> actionIcons()
{
    const QList<QPair<const char *, Icon>> list = {
        {"file.newTab", Icon::NewFile}, {"file.newWindow", Icon::NewWindow}, {"file.open", Icon::Open},
        {"file.reopenClosed", Icon::History}, {"file.save", Icon::Save}, {"file.saveAs", Icon::SaveAs},
        {"file.saveAll", Icon::SaveAll}, {"file.duplicate", Icon::Duplicate}, {"file.reload", Icon::Reload},
        {"file.rename", Icon::Rename}, {"file.history", Icon::History}, {"file.print", Icon::Print},
        {"file.exportPdf", Icon::Pdf}, {"file.exportHtml", Icon::Code}, {"file.showInFolder", Icon::Folder}, {"file.copyPath", Icon::CopyPath},
        {"file.closeTab", Icon::Close}, {"file.closeWindow", Icon::Window}, {"file.quit", Icon::Quit},
        {"edit.undo", Icon::Undo}, {"edit.redo", Icon::Redo}, {"edit.cut", Icon::Cut}, {"edit.copy", Icon::Copy},
        {"edit.paste", Icon::Paste}, {"edit.pastePlain", Icon::PastePlain}, {"edit.selectAll", Icon::SelectAll},
        {"edit.find", Icon::Search}, {"edit.findNext", Icon::ArrowDown}, {"edit.findPrev", Icon::ArrowUp},
        {"edit.replace", Icon::Replace}, {"edit.findAll", Icon::Search}, {"edit.gotoLine", Icon::GotoLine}, {"edit.duplicateLine", Icon::Duplicate},
        {"edit.deleteLine", Icon::Trash}, {"edit.moveUp", Icon::ArrowUp}, {"edit.moveDown", Icon::ArrowDown},
        {"edit.sortAsc", Icon::Sort}, {"edit.sortDesc", Icon::Sort}, {"edit.unique", Icon::Sort},
        {"edit.upper", Icon::Case}, {"edit.lower", Icon::Case}, {"edit.title", Icon::Case},
        {"edit.insertDate", Icon::Calendar}, {"edit.preferences", Icon::Gear},
        {"format.paragraph", Icon::Paragraph}, {"format.h1", Icon::Heading}, {"format.h2", Icon::Heading},
        {"format.h3", Icon::Heading}, {"format.h4", Icon::Heading}, {"format.h5", Icon::Heading}, {"format.h6", Icon::Heading},
        {"format.bold", Icon::Bold}, {"format.italic", Icon::Italic}, {"format.strike", Icon::Strike},
        {"format.code", Icon::Code}, {"format.link", Icon::Link}, {"format.bullets", Icon::ListBullet},
        {"format.numbers", Icon::ListNumber}, {"format.tasks", Icon::ListTask}, {"format.indent", Icon::Indent},
        {"format.outdent", Icon::Outdent}, {"format.quote", Icon::Quote}, {"format.codeBlock", Icon::CodeBlock},
        {"format.rule", Icon::Rule}, {"format.table", Icon::Table}, {"format.image", Icon::Image}, {"format.clear", Icon::ClearFormat}, {"format.richMode", Icon::Markdown},
        {"view.zoomIn", Icon::ZoomIn}, {"view.zoomOut", Icon::ZoomOut}, {"view.zoomReset", Icon::ZoomReset},
        {"view.wordWrap", Icon::Wrap}, {"view.lineNumbers", Icon::LineNumbers}, {"view.readingWidth", Icon::Indent}, {"view.outline", Icon::Outline},
        {"view.fullscreen", Icon::Fullscreen}, {"view.focus", Icon::Focus}, {"view.onTop", Icon::Pin},
        {"view.palette", Icon::Terminal}, {"tabs.next", Icon::TabNext}, {"tabs.prev", Icon::TabPrev},
        {"tabs.pin", Icon::Pin}, {"help.shortcuts", Icon::Keyboard}, {"help.about", Icon::Info}, {"help.updates", Icon::Update},
    };
    QHash<QString, Icon> out;
    for (const auto &p : list)
        out.insert(QLatin1String(p.first), p.second);
    return out;
}
} // namespace

MainWindow::MainWindow()
    : QWidget(nullptr)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_AlwaysShowToolTips);
    setProperty("inklingResizable", true);
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setWindowIcon(icons::appIcon());
    setAcceptDrops(true);
    setMinimumSize(460, 320);
    resize(1040, 720);

    m_header = new Header(this);
    m_tabs = m_header->tabBar();
    m_format = new FormatBar(this);
    m_body = new QWidget(this);
    m_split = new QSplitter(m_body);
    m_split->setChildrenCollapsible(false);
    m_split->setObjectName(QStringLiteral("Split"));
    m_split->setHandleWidth(1);
    m_stack = new QStackedWidget(m_split);
    m_side = new QWidget(m_split);
    auto *sl = new QVBoxLayout(m_side);
    sl->setContentsMargins(0, 0, 0, 0);
    m_split->addWidget(m_stack);
    m_split->addWidget(m_side);
    m_side->hide();
    m_outline = new Outline(m_body);
    auto *bh = new QHBoxLayout(m_body);
    bh->setContentsMargins(0, 0, 0, 0);
    bh->setSpacing(0);
    bh->addWidget(m_split, 1);
    bh->addWidget(m_outline);
    m_outline->hide();
    m_find = new FindBar(m_body);
    m_status = new StatusBar(this);
    m_palette = new CommandPalette(this);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(1, 1, 1, 1);
    v->setSpacing(0);
    v->addWidget(m_header);
    m_storage = new QLabel(this);
    m_storage->setObjectName(QStringLiteral("Banner"));
    m_storage->setAttribute(Qt::WA_StyledBackground);
    m_storage->setWordWrap(true);
    m_storage->setContentsMargins(14, 8, 14, 8);
    m_storage->hide();
    v->addWidget(m_storage);
    v->addWidget(m_format);
    v->addWidget(m_body, 1);
    v->addWidget(m_status);

    buildActions();
    buildMenus();
    m_format->build(m_act);

    connect(m_header, &Header::minimizeRequested, this, &QWidget::showMinimized);
    connect(m_header, &Header::maximizeRequested, this, [this] {
        if (isFullScreen())
            return;
        isMaximized() ? showNormal() : showMaximized();
    });
    connect(m_header, &Header::closeRequested, this, &QWidget::close);
    connect(m_header->newTabButton(), &QToolButton::clicked, this, &MainWindow::newTab);
    connect(m_header->updateButton(), &QToolButton::clicked, this, [this] { inkApp()->updates()->offer(this); });
    connect(m_header->tabArea(), &DragArea::doubleClicked, this, &MainWindow::newTab);
    connect(m_tabs, &QTabBar::currentChanged, this, &MainWindow::currentChanged);
    connect(m_tabs, &QTabBar::tabCloseRequested, this, [this](int i) { closeTab(i); });
    connect(m_tabs, &QTabBar::tabMoved, this, [] { inkApp()->session()->metaChanged(); });
    connect(m_tabs, &TabBar::tearOff, this, &MainWindow::startTabDrag);
    connect(m_tabs, &TabBar::renameRequested, this, &MainWindow::renameTab);
    connect(m_tabs, &TabBar::contextMenuRequested, this, &MainWindow::tabContextMenu);

    connect(m_find, &FindBar::changed, this, [this] { runSearch(true, 0); });
    connect(m_find, &FindBar::next, this, [this] { runSearch(true, 1); });
    connect(m_find, &FindBar::prev, this, [this] { runSearch(true, -1); });
    connect(m_find, &FindBar::replaceOne, this, [this] { replace(false); });
    connect(m_find, &FindBar::replaceAll, this, [this] { replace(true); });
    connect(m_find, &FindBar::closed, this, [this] {
        m_matches.clear();
        if (Editor *e = currentEditor()) {
            e->setSearchSelections({});
            e->widget()->setFocus();
        }
    });
    connect(m_outline, &Outline::jump, this, [this](int block) {
        Editor *e = currentEditor();
        if (!e)
            return;
        QTextCursor c(e->document()->findBlockByNumber(block));
        e->setTextCursor(c);
        e->centerOnCursor();
        e->widget()->setFocus();
    });

    m_countTimer.setSingleShot(true);
    m_countTimer.setInterval(300);
    connect(&m_countTimer, &QTimer::timeout, this, &MainWindow::updateCounts);
    m_outlineTimer.setSingleShot(true);
    m_outlineTimer.setInterval(400);
    connect(&m_outlineTimer, &QTimer::timeout, this, [this] {
        if (m_outline->isVisible())
            m_outline->rebuild(currentEditor() ? currentEditor()->document() : nullptr);
    });
    m_searchTimer.setSingleShot(true);
    m_searchTimer.setInterval(200);
    connect(&m_searchTimer, &QTimer::timeout, this, [this] { runSearch(false, 0); });

    // Status bar menus.
    connect(m_status->zoom(), &ZoomButton::stepRequested, this, [this](int steps) {
        if (Editor *e = currentEditor())
            e->setZoom(e->zoom() + steps * 10);
    });
    connect(m_status->zoom(), &ZoomButton::resetRequested, this, [this] {
        if (Editor *e = currentEditor())
            e->setZoom(100);
    });
    connect(m_status->widthButton(), &QToolButton::clicked, this, [this] { act("view.readingWidth")->trigger(); });
    m_status->mode()->setPopupMode(QToolButton::DelayedPopup);
    connect(m_status->mode(), &QToolButton::clicked, this, [this] {
        if (Document *d = currentDoc())
            switchMode(d->mode != Document::Mode::Rich);
    });
    auto *eolMenu = new QMenu(this);
    for (int i = 0; i < 3; ++i) {
        QAction *a = eolMenu->addAction(Document::eolName(Document::Eol(i)));
        connect(a, &QAction::triggered, this, [this, i] {
            if (Document *d = currentDoc(); d && d->eol != Document::Eol(i)) {
                d->eol = Document::Eol(i);
                if (!d->isUntitled())
                    d->setModified(true);
                updateStatusFile();
                inkApp()->session()->metaChanged();
            }
        });
    }
    m_status->eol()->setMenu(eolMenu);
    auto *encMenu = new QMenu(this);
    m_saveWith = encMenu->addMenu(QString());
    m_reopenWith = encMenu->addMenu(QString());
    QMenu *saveWith = m_saveWith, *reopenWith = m_reopenWith;
    const QList<QPair<Document::Enc, bool>> encs = {{Document::Enc::Utf8, false}, {Document::Enc::Utf8, true},
                                                     {Document::Enc::Utf16LE, true}, {Document::Enc::Utf16BE, true},
                                                     {Document::Enc::Latin1, false}, {Document::Enc::System, false}};
    for (const auto &e : encs) {
        const QString name = Document::encName(e.first, e.second);
        connect(saveWith->addAction(name), &QAction::triggered, this, [this, e] {
            if (Document *d = currentDoc()) {
                d->enc = e.first;
                d->bom = e.second;
                if (!d->isUntitled())
                    d->setModified(true);
                updateStatusFile();
                inkApp()->session()->metaChanged();
            }
        });
        connect(reopenWith->addAction(name), &QAction::triggered, this, [this, e] {
            Document *d = currentDoc();
            if (!d || d->isUntitled())
                return;
            if (d->isModified() && !dialogs::confirm(this, tr("Reopen"), tr("Discard your changes and reopen the file?"), tr("Reopen")))
                return;
            QFile f(d->path);
            if (!f.open(QIODevice::ReadOnly))
                return;
            QString text;
            const QByteArray raw = f.readAll();
            QStringConverter::Encoding qe = QStringConverter::Utf8;
            switch (e.first) {
            case Document::Enc::Utf8: qe = QStringConverter::Utf8; break;
            case Document::Enc::Utf16LE: qe = QStringConverter::Utf16LE; break;
            case Document::Enc::Utf16BE: qe = QStringConverter::Utf16BE; break;
            case Document::Enc::Latin1: qe = QStringConverter::Latin1; break;
            case Document::Enc::System: qe = QStringConverter::System; break;
            }
            QStringDecoder dec(qe);
            text = dec(raw);
            text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
            d->enc = e.first;
            d->bom = e.second;
            d->setContent(text, d->mode, inkApp()->style(), false);
            d->refreshDiskStamp();
            updateStatusFile();
        });
    }
    m_status->encoding()->setMenu(encMenu);

    auto *esc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    esc->setContext(Qt::WindowShortcut);
    connect(esc, &QShortcut::activated, this, &MainWindow::escape);

    applyTexts();
    applySettings();
    themeChanged();
    updateChrome();
}

MainWindow::~MainWindow() = default;

// Texts set once when the window is built, outside actions and menus.
void MainWindow::applyTexts()
{
    m_header->newTabButton()->setToolTip(tr("New tab") + QStringLiteral(" (Ctrl+N)"));
    m_status->zoom()->setToolTip(tr("Zoom. Drag up or down to change it; click to go back to 100%."));
    m_saveWith->setTitle(tr("Save with encoding"));
    m_reopenWith->setTitle(tr("Reopen with encoding"));
    m_header->retranslate();
    updateNotice();
    // Buttons that only show an icon are named after their tooltip for screen readers.
    for (QAbstractButton *b : findChildren<QAbstractButton *>())
        if (b->text().isEmpty() && !b->toolTip().isEmpty())
            b->setAccessibleName(b->toolTip());
    showStorageError(inkApp()->session() ? inkApp()->session()->storageError() : QString());
}

void MainWindow::showStorageError(const QString &error)
{
    m_storage->setVisible(!error.isEmpty());
    if (!error.isEmpty())
        m_storage->setText(tr("Inkling cannot keep a copy of your notes in %1 (%2). Your text is still here: save the notes you need "
                              "as files until there is free space or the folder can be written again.")
                               .arg(QDir::toNativeSeparators(inkApp()->session()->root()), error));
}

void MainWindow::updateNotice()
{
    Updates *u = inkApp()->updates();
    QToolButton *b = m_header->updateButton();
    b->setVisible(u && u->hasUpdate());
    if (!b->isVisible())
        return;
    b->setText(tr("Inkling %1").arg(u->latest()));
    b->setToolTip(u->isReady()      ? tr("Inkling %1 is installed. Click to open it now.").arg(u->latest())
                  : u->canInstall() ? tr("A new version of Inkling is available. Click to update.")
                                  : tr("A new version of Inkling is available. Click to open the download page."));
}

void MainWindow::retranslate()
{
    for (const ActionDef &def : actions::all())
        if (QAction *a = act(def.id))
            a->setText(tr(def.text));
    applyShortcuts();
    QMenuBar *mb = m_header->menuBar();
    const QList<QMenu *> old = mb->findChildren<QMenu *>(Qt::FindDirectChildrenOnly);
    mb->clear();
    qDeleteAll(old);
    buildMenus();
    applyTexts();
    m_find->retranslate();
    m_palette->retranslate();
    for (Document *d : documents())
        updateTabText(d);
    if (m_outline->isVisible())
        m_outline->rebuild(currentEditor() ? currentEditor()->document() : nullptr);
    if (m_find->isVisible())
        runSearch(false, 0);
    updateTitle();
    updatePosition();
    updateCounts();
    updateFormatState();
    updateStatusFile();
    updateChrome();
}

// --- actions and menus ----------------------------------------------------------

QAction *MainWindow::act(const char *id) const
{
    return m_act.value(QLatin1String(id));
}

void MainWindow::buildActions()
{
    for (const ActionDef &def : actions::all()) {
        const QString id = QLatin1String(def.id);
        auto *a = new QAction(tr(def.text), this);
        a->setObjectName(id);
        a->setCheckable(def.checkable);
        a->setShortcutContext(Qt::WindowShortcut);
        addAction(a);
        connect(a, &QAction::triggered, this, [this, id] { onAction(id); });
        m_act.insert(id, a);
    }
    applyShortcuts();
}

void MainWindow::applyShortcuts()
{
    for (auto it = m_act.cbegin(); it != m_act.cend(); ++it) {
        const QList<QKeySequence> keys = actions::shortcuts(it.key());
        it.value()->setShortcuts(keys);
        QString tip = it.value()->text();
        if (tip.endsWith(QStringLiteral("…")))
            tip.chop(1);
        if (it.key() == u"format.code")
            tip += u'\n' + tr("For a few words inside a sentence, like a file name or a command.");
        else if (it.key() == u"format.codeBlock")
            tip += u'\n' + tr("For several lines of code: shown in a box and kept exactly as typed.");
        if (!keys.isEmpty())
            tip += QStringLiteral(" (") + keys.first().toString(QKeySequence::NativeText) + u')';
        it.value()->setToolTip(tip);
    }
}

void MainWindow::buildMenus()
{
    QMenuBar *mb = m_header->menuBar();
    auto add = [this](QMenu *m, std::initializer_list<const char *> ids) {
        for (const char *id : ids) {
            if (!*id)
                m->addSeparator();
            else
                m->addAction(act(id));
        }
    };

    QMenu *file = mb->addMenu(tr("&File"));
    add(file, {"file.newTab", "file.newWindow", "file.open"});
    m_recentMenu = file->addMenu(tr("Open recent"));
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::buildRecentMenu);
    add(file, {"", "file.save", "file.saveAs", "file.saveAll", "file.duplicate", "file.reload", "file.rename", "", "file.reopenClosed"});
    m_closedMenu = file->addMenu(tr("Recently closed"));
    connect(m_closedMenu, &QMenu::aboutToShow, this, &MainWindow::buildClosedMenu);
    add(file, {"file.history", "", "file.print", "file.exportPdf", "file.exportHtml", "file.exportPandoc", "", "file.showInFolder", "file.copyPath", "",
               "file.closeTab", "file.closeWindow", "file.quit"});

    QMenu *edit = mb->addMenu(tr("&Edit"));
    add(edit, {"edit.undo", "edit.redo", "", "edit.cut", "edit.copy", "edit.paste", "edit.pastePlain", "edit.selectAll", "",
               "edit.find", "edit.findNext", "edit.findPrev", "edit.replace", "edit.findAll", ""});
    QMenu *lines = edit->addMenu(tr("Lines"));
    add(lines, {"edit.duplicateLine", "edit.deleteLine", "edit.moveUp", "edit.moveDown", "", "edit.sortAsc", "edit.sortDesc", "edit.unique"});
    QMenu *cursors = edit->addMenu(tr("Cursors"));
    add(cursors, {"edit.addCursorAbove", "edit.addCursorBelow", "edit.selectOccurrences"});
    QMenu *cases = edit->addMenu(tr("Change case"));
    add(cases, {"edit.upper", "edit.lower", "edit.title"});
    add(edit, {"edit.insertDate", "", "edit.preferences"});

    QMenu *format = mb->addMenu(tr("F&ormat"));
    auto *headings = new QActionGroup(format);
    for (const char *id : {"format.paragraph", "format.h1", "format.h2", "format.h3", "format.h4", "format.h5", "format.h6"})
        headings->addAction(act(id));
    add(format, {"format.paragraph", "format.h1", "format.h2", "format.h3"});
    QMenu *more = format->addMenu(tr("More headings"));
    add(more, {"format.h4", "format.h5", "format.h6"});
    add(format, {"", "format.bold", "format.italic", "format.strike", "format.code", "format.link", "",
                 "format.bullets", "format.numbers", "format.tasks", "format.indent", "format.outdent", "",
                 "format.quote", "format.codeBlock", "format.rule", "format.table", "format.image", "", "format.clear", "", "format.richMode"});

    QMenu *view = mb->addMenu(tr("&View"));
    m_themeMenu = view->addMenu(tr("Theme"));
    auto *themes = new QActionGroup(m_themeMenu);
    auto addTheme = [&](const QString &id, const QString &name) {
        QAction *a = m_themeMenu->addAction(name);
        a->setCheckable(true);
        a->setData(id);
        themes->addAction(a);
        connect(a, &QAction::triggered, this, [id] {
            cfg().theme = id;
            inkApp()->applySettings();
        });
    };
    addTheme(QStringLiteral("system"), tr("Automatic (follow system)"));
    m_themeMenu->addSeparator();
    for (const Theme &t : theme::all())
        addTheme(t.id, tr(t.name));
    connect(m_themeMenu, &QMenu::aboutToShow, this, [this] {
        for (QAction *a : m_themeMenu->actions())
            a->setChecked(a->data().toString() == cfg().theme);
    });
    add(view, {"", "edit.gotoLine", "", "view.zoomIn", "view.zoomOut", "view.zoomReset", "", "view.wordWrap", "view.lineNumbers", "view.readingWidth",
               "view.formatBar", "view.statusBar",
               "view.outline", "view.split", "", "view.fullscreen", "view.focus", "view.dimSentence", "view.dimParagraph", "view.typewriter", "view.onTop", "", "view.palette"});

    QMenu *help = mb->addMenu(tr("&Help"));
    add(help, {"view.palette", "help.shortcuts", "", "help.updates", "help.about"});
}

void MainWindow::buildRecentMenu()
{
    m_recentMenu->clear();
    for (const QString &p : cfg().recentFiles) {
        const QFileInfo fi(p);
        QAction *a = m_recentMenu->addAction(fi.fileName() + QStringLiteral("  ·  ") + QDir::toNativeSeparators(fi.absolutePath()));
        a->setEnabled(fi.exists());
        connect(a, &QAction::triggered, this, [this, p] { inkApp()->openFiles({p}, this); });
    }
    if (cfg().recentFiles.isEmpty()) {
        m_recentMenu->addAction(tr("No recent files"))->setEnabled(false);
        return;
    }
    m_recentMenu->addSeparator();
    connect(m_recentMenu->addAction(tr("Clear list")), &QAction::triggered, this, [] {
        cfg().recentFiles.clear();
        cfg().save();
        inkApp()->updateJumpList();
    });
}

void MainWindow::buildClosedMenu()
{
    m_closedMenu->clear();
    const QList<Session::Closed> closed = inkApp()->session()->closed();
    const QLocale loc;
    for (int i = 0; i < closed.size(); ++i) {
        const QString when = loc.toString(QDateTime::fromMSecsSinceEpoch(closed[i].closedAt), QLocale::ShortFormat);
        QAction *a = m_closedMenu->addAction(closed[i].title + QStringLiteral("  ·  ") + when);
        connect(a, &QAction::triggered, this, [this, i] { inkApp()->reopenClosed(this, i); });
    }
    if (closed.isEmpty())
        m_closedMenu->addAction(tr("No recently closed tabs"))->setEnabled(false);
}

void MainWindow::onAction(const QString &id)
{
    Editor *e = currentEditor();
    Document *d = currentDoc();
    RichEditor *r = rich();
    const md::Style st = inkApp()->style();
    auto withCursor = [&](const std::function<void(QTextCursor &)> &fn) {
        if (!e || e->isReadOnly())
            return;
        QTextCursor c = e->textCursor();
        fn(c);
        e->setTextCursor(c);
        e->ensureCursorVisible();
    };

    if (id == u"file.newTab") newTab();
    else if (id == u"file.newWindow") {
        MainWindow *w = inkApp()->newWindow();
        w->newTab();
        w->show();
    }
    else if (id == u"file.open") openDialog();
    else if (id == u"file.reopenClosed") inkApp()->reopenClosed(this, 0);
    else if (id == u"file.save") { if (d) saveDocument(d, false); }
    else if (id == u"file.saveAs") { if (d) saveDocument(d, true); }
    else if (id == u"file.saveAll") {
        for (Document *x : documents())
            if (x->isModified() || (x->isUntitled() && !x->isEmpty()))
                if (!saveDocument(x, false))
                    break;
    }
    else if (id == u"file.duplicate") { if (d) duplicateTab(d); }
    else if (id == u"file.reload") { if (d && !d->isUntitled()) inkApp()->reloadFromDisk(d, true, this); }
    else if (id == u"file.rename") renameTab(currentIndex());
    else if (id == u"file.history") showHistory();
    else if (id == u"file.print") printDocument(false);
    else if (id == u"file.exportPdf") printDocument(true);
    else if (id == u"file.exportHtml") { if (d) exportHtml(d, QString()); }
    else if (id == u"file.exportPandoc") { if (d) exportPandoc(d, QString()); }
    else if (id == u"file.showInFolder") { if (d && !d->isUntitled()) showInFolder(d->path); }
    else if (id == u"file.copyPath") { if (d && !d->isUntitled()) QGuiApplication::clipboard()->setText(QDir::toNativeSeparators(d->path)); }
    else if (id == u"file.closeTab") closeTab(currentIndex());
    else if (id == u"file.closeWindow") close();
    else if (id == u"file.quit") inkApp()->quitApp();

    else if (id == u"edit.undo") { if (e) e->undo(); }
    else if (id == u"edit.redo") { if (e) e->redo(); }
    else if (id == u"edit.cut") { if (e) e->cut(); }
    else if (id == u"edit.copy") { if (e) e->copy(); }
    else if (id == u"edit.paste") { if (e) e->paste(); }
    else if (id == u"edit.pastePlain") { if (e) e->pastePlain(); }
    else if (id == u"edit.selectAll") { if (e) e->selectAll(); }
    else if (id == u"edit.find") openFindBar(false);
    else if (id == u"edit.replace") openFindBar(true);
    else if (id == u"edit.findNext" || id == u"edit.findPrev") {
        if (!m_find->isVisible())
            openFindBar(false);
        else
            runSearch(true, id == u"edit.findNext" ? 1 : -1);
    }
    else if (id == u"edit.gotoLine") gotoLine();
    else if (id == u"edit.addCursorAbove") { if (e) e->addCursorVertically(-1); }
    else if (id == u"edit.addCursorBelow") { if (e) e->addCursorVertically(1); }
    else if (id == u"edit.selectOccurrences") { if (e) e->selectAllOccurrences(); }
    else if (id.startsWith(u"edit.") && r && r->inTable()
             && QStringList{QStringLiteral("edit.duplicateLine"), QStringLiteral("edit.deleteLine"), QStringLiteral("edit.moveUp"),
                            QStringLiteral("edit.moveDown"), QStringLiteral("edit.sortAsc"), QStringLiteral("edit.sortDesc"),
                            QStringLiteral("edit.unique")}.contains(id)) {
        // Line commands would take a table apart; inside one they do nothing.
    }
    else if (id == u"edit.duplicateLine") withCursor([&](QTextCursor &c) { ops::duplicateLines(c, e->isRich(), st); });
    else if (id == u"edit.deleteLine") withCursor([&](QTextCursor &c) { ops::deleteLines(c, e->isRich(), st); });
    else if (id == u"edit.moveUp") withCursor([&](QTextCursor &c) { ops::moveLines(c, true, e->isRich(), st); });
    else if (id == u"edit.moveDown") withCursor([&](QTextCursor &c) { ops::moveLines(c, false, e->isRich(), st); });
    else if (id == u"edit.sortAsc") withCursor([&](QTextCursor &c) { ops::sortLines(c, ops::SortMode::Ascending, e->isRich(), st); });
    else if (id == u"edit.sortDesc") withCursor([&](QTextCursor &c) { ops::sortLines(c, ops::SortMode::Descending, e->isRich(), st); });
    else if (id == u"edit.unique") withCursor([&](QTextCursor &c) { ops::sortLines(c, ops::SortMode::Unique, e->isRich(), st); });
    else if (id == u"edit.upper") withCursor([&](QTextCursor &c) { ops::changeCase(c, ops::CaseMode::Upper); });
    else if (id == u"edit.lower") withCursor([&](QTextCursor &c) { ops::changeCase(c, ops::CaseMode::Lower); });
    else if (id == u"edit.title") withCursor([&](QTextCursor &c) { ops::changeCase(c, ops::CaseMode::Title); });
    else if (id == u"edit.insertDate") insertDate();
    else if (id == u"edit.preferences") inkApp()->showPreferences(this);

    else if (id.startsWith(u"format.") && id != u"format.richMode") {
        if (!r || r->isReadOnly()) {
            updateFormatState();
            return;
        }
        static const QStringList blockLevel = {
            QStringLiteral("format.paragraph"), QStringLiteral("format.h1"), QStringLiteral("format.h2"), QStringLiteral("format.h3"),
            QStringLiteral("format.h4"), QStringLiteral("format.h5"), QStringLiteral("format.h6"), QStringLiteral("format.bullets"),
            QStringLiteral("format.numbers"), QStringLiteral("format.tasks"), QStringLiteral("format.indent"),
            QStringLiteral("format.outdent"), QStringLiteral("format.quote"), QStringLiteral("format.codeBlock"),
            QStringLiteral("format.rule"), QStringLiteral("format.table")};
        if (r->inTable() && blockLevel.contains(id)) {
            updateFormatState();
            return;
        }
        if (id == u"format.paragraph") r->setHeadingLevel(0);
        else if (id.size() == 9 && id.startsWith(u"format.h")) {
            const int level = id.back().digitValue();
            r->setHeadingLevel(ops::headingLevel(r->textCursor().block()) == level ? 0 : level);
        }
        else if (id == u"format.bold") r->toggleFlag(md::Bold);
        else if (id == u"format.italic") r->toggleFlag(md::Italic);
        else if (id == u"format.strike") r->toggleFlag(md::Strike);
        else if (id == u"format.code") r->toggleFlag(md::Code);
        else if (id == u"format.link") editLink();
        else if (id == u"format.bullets") r->toggleList(int(ops::ListKind::Bullet));
        else if (id == u"format.numbers") r->toggleList(int(ops::ListKind::Ordered));
        else if (id == u"format.tasks") r->toggleList(int(ops::ListKind::Task));
        else if (id == u"format.indent") r->indentList(1);
        else if (id == u"format.outdent") r->indentList(-1);
        else if (id == u"format.quote") r->toggleQuote();
        else if (id == u"format.codeBlock") r->toggleCodeBlock();
        else if (id == u"format.rule") r->insertRule();
        else if (id == u"format.table") r->insertTable();
        else if (id == u"format.image") insertImage();
        else if (id == u"format.clear") r->clearFormatting();
        updateFormatState();
        r->setFocus();
    }
    else if (id == u"format.richMode") switchMode(act("format.richMode")->isChecked());

    else if (id == u"view.zoomIn") { if (e) e->setZoom(e->zoom() + 10); }
    else if (id == u"view.zoomOut") { if (e) e->setZoom(e->zoom() - 10); }
    else if (id == u"view.zoomReset") { if (e) e->setZoom(100); }
    else if (id == u"view.wordWrap") { cfg().wordWrap = act("view.wordWrap")->isChecked(); inkApp()->applySettings(); }
    else if (id == u"view.lineNumbers") { cfg().lineNumbers = act("view.lineNumbers")->isChecked(); inkApp()->applySettings(); }
    else if (id == u"view.readingWidth") {
        // Full width works like a code editor: no wrapping, long lines scroll sideways.
        cfg().limitWidth = cfg().wordWrap = act("view.readingWidth")->isChecked();
        inkApp()->applySettings();
    }
    else if (id == u"view.formatBar") { cfg().showFormatBar = act("view.formatBar")->isChecked(); inkApp()->applySettings(); }
    else if (id == u"view.statusBar") { cfg().showStatusBar = act("view.statusBar")->isChecked(); inkApp()->applySettings(); }
    else if (id == u"view.outline") { cfg().showOutline = act("view.outline")->isChecked(); inkApp()->applySettings(); }
    else if (id == u"view.fullscreen") setFullscreen(act("view.fullscreen")->isChecked());
    else if (id == u"view.split") {
        if (!act("view.split")->isChecked()) {
            closeSplit();
        } else if (d) {
            // The next tab goes beside the current one; with only one, a new tab.
            const int i = currentIndex();
            Document *other = m_tabs->docAt(i + 1 < tabCount() ? i + 1 : i - 1);
            if (!other) {
                other = inkApp()->createDocument(d->mode);
                addDocument(other, i + 1, false);
            }
            showBeside(other);
        }
    }
    else if (id == u"view.dimSentence" || id == u"view.dimParagraph") {
        const QString what = id == u"view.dimSentence" ? QStringLiteral("sentence") : QStringLiteral("paragraph");
        cfg().focusDim = m_act.value(id)->isChecked() ? what : QStringLiteral("off");
        inkApp()->applySettings();
    }
    else if (id == u"view.typewriter") { cfg().typewriter = act("view.typewriter")->isChecked(); inkApp()->applySettings(); }
    else if (id == u"view.focus") setFocusMode(act("view.focus")->isChecked());
    else if (id == u"view.onTop") setOnTop(act("view.onTop")->isChecked());
    else if (id == u"edit.findAll") findInAllTabs();
    else if (id == u"view.palette") {
        QList<QAction *> list;
        for (const ActionDef &def : actions::all())
            list << m_act.value(QLatin1String(def.id));
        m_palette->open(list);
    }

    else if (id == u"tabs.next" && tabCount()) setCurrentIndex((currentIndex() + 1) % tabCount());
    else if (id == u"tabs.prev" && tabCount()) setCurrentIndex((currentIndex() - 1 + tabCount()) % tabCount());
    else if (id == u"tabs.pin") { if (d) togglePin(d); }
    else if (id.startsWith(u"tabs.") && id.back().isDigit()) {
        const int n = id.back().digitValue();
        if (n == 9)
            setCurrentIndex(tabCount() - 1);
        else if (n - 1 < tabCount())
            setCurrentIndex(n - 1);
    }
    else if (id == u"help.shortcuts") inkApp()->showPreferences(this, 5);
    else if (id == u"help.updates") inkApp()->updates()->checkNow(this);
    else if (id == u"help.about") dialogs::about(this);
}

// --- tabs and documents ---------------------------------------------------------

int MainWindow::tabCount() const { return m_tabs->count(); }
int MainWindow::currentIndex() const { return m_tabs->currentIndex(); }
void MainWindow::setCurrentIndex(int i)
{
    if (i >= 0 && i < m_tabs->count())
        m_tabs->setCurrentIndex(i);
}

QList<Document *> MainWindow::documents() const
{
    QList<Document *> out;
    for (int i = 0; i < m_tabs->count(); ++i)
        if (Document *d = m_tabs->docAt(i))
            out << d;
    return out;
}

Document *MainWindow::currentDoc() const
{
    return m_tabs->currentIndex() >= 0 ? m_tabs->docAt(m_tabs->currentIndex()) : nullptr;
}

QList<DocPage *> MainWindow::pages() const
{
    QList<DocPage *> out;
    for (int i = 0; i < m_stack->count(); ++i)
        if (auto *p = qobject_cast<DocPage *>(m_stack->widget(i)))
            out << p;
    if (m_sidePage)
        out << m_sidePage;
    return out;
}

DocPage *MainWindow::pageFor(const Document *d) const
{
    for (DocPage *p : pages())
        if (p->doc() == d)
            return p;
    return nullptr;
}

Document *MainWindow::besideDoc() const
{
    return m_sidePage ? m_sidePage->doc() : nullptr;
}

// Shows d on the right; the left keeps the current tab (or, when d is the
// current one, its neighbour).
void MainWindow::showBeside(Document *d)
{
    DocPage *page = pageFor(d);
    if (!page || page == m_sidePage)
        return;
    closeSplit();
    if (d == currentDoc()) {
        const int i = m_tabs->indexOf(d);
        Document *other = m_tabs->docAt(i + 1 < tabCount() ? i + 1 : i - 1);
        if (!other) {
            other = inkApp()->createDocument(d->mode);
            addDocument(other, i + 1, false);
        }
        setCurrentIndex(m_tabs->indexOf(other));
    }
    m_stack->removeWidget(page);
    m_side->layout()->addWidget(page);
    m_sidePage = page;
    page->show();
    page->ensureEditor();
    const bool wasHidden = m_side->isHidden();
    m_side->show();
    if (wasHidden)
        m_split->setSizes({m_split->width() / 2, m_split->width() - m_split->width() / 2});
    if (DocPage *cur = currentPage(); cur && cur != m_sidePage)
        m_stack->setCurrentWidget(cur);
    act("view.split")->setChecked(true);
}

void MainWindow::closeSplit()
{
    if (DocPage *page = m_sidePage) {
        m_sidePage = nullptr;
        m_stack->addWidget(page);
        if (page == currentPage())
            m_stack->setCurrentWidget(page);
    }
    m_side->hide();
    act("view.split")->setChecked(false);
}

DocPage *MainWindow::currentPage() const
{
    Document *d = currentDoc();
    return d ? pageFor(d) : nullptr;
}

Editor *MainWindow::currentEditor() const
{
    DocPage *p = currentPage();
    return p ? p->editor() : nullptr;
}

RichEditor *MainWindow::rich() const
{
    return dynamic_cast<RichEditor *>(currentEditor());
}

void MainWindow::addDocument(Document *d, int index, bool activate, DocPage *page)
{
    if (!page)
        page = new DocPage(d, m_stack);
    else
        page->setParent(m_stack);
    m_stack->addWidget(page);
    connect(page, &DocPage::editorCreated, this, [this, page](Editor *e) { onEditorCreated(page, e); });
    watchDocument(d);
    int i;
    {
        // QTabBar announces the first tab as current before its data is set.
        const QSignalBlocker block(m_tabs);
        i = m_tabs->insertTab(index < 0 || index > m_tabs->count() ? m_tabs->count() : index, d->displayName());
        m_tabs->setTabData(i, QVariant::fromValue(d));
        m_tabs->setTabToolTip(i, d->isUntitled() ? d->displayName() : QDir::toNativeSeparators(d->path));
    }
    if (activate || m_tabs->count() == 1) {
        if (m_tabs->currentIndex() != i)
            m_tabs->setCurrentIndex(i);
        else
            currentChanged(i);
    }
    inkApp()->session()->metaChanged();
}

DocPage *MainWindow::takeDocument(Document *d)
{
    DocPage *page = pageFor(d);
    const int i = m_tabs->indexOf(d);
    if (page) {
        page->saveViewState();
        disconnect(page, nullptr, this, nullptr);
    }
    disconnect(d, nullptr, this, nullptr);
    if (page && page == m_connectedPage) {
        for (const auto &c : m_conns)
            disconnect(c);
        m_conns.clear();
        m_connectedPage = nullptr;
    }
    if (page && page == m_sidePage) {
        m_sidePage = nullptr;
        m_side->hide();
        act("view.split")->setChecked(false);
        page->setParent(nullptr);
    } else if (page) {
        m_stack->removeWidget(page);
        page->setParent(nullptr);
    }
    if (i >= 0)
        m_tabs->removeTab(i);
    inkApp()->session()->metaChanged();
    return page;
}

void MainWindow::activateDocument(Document *d)
{
    setCurrentIndex(m_tabs->indexOf(d));
    show();
    raise();
    activateWindow();
}

void MainWindow::newTab()
{
    const Document::Mode mode = cfg().defaultMode == u"plain" ? Document::Mode::Plain : Document::Mode::Rich;
    Document *d = inkApp()->createDocument(mode);
    int index = currentIndex() + 1;
    if (index <= 0)
        index = tabCount();
    addDocument(d, index, true);
}

bool MainWindow::currentIsPristine() const
{
    Document *d = currentDoc();
    return d && d->isUntitled() && d->isEmpty() && d->customTitle.isEmpty() && (!d->isLoaded() || !d->text()->isUndoAvailable());
}

bool MainWindow::closeTab(int index)
{
    Document *d = m_tabs->docAt(index);
    if (!d)
        return false;
    if (cfg().confirmClose && d->needsSaveConfirmation()) {
        setCurrentIndex(index);
        const int choice = dialogs::ask(this, tr("Close tab"), tr("Do you want to save the changes to “%1”?").arg(d->displayName()),
                                        d->isUntitled() ? tr("This note has never been saved as a file.")
                                                        : tr("The file has changes that are not saved yet."),
                                        {tr("Save"), tr("Don't save"), tr("Cancel")}, 1);
        if (choice == 0) {
            if (!saveDocument(d, false))
                return false;
        } else if (choice != 1) {
            return false;
        }
    }
    delete takeDocument(d);
    inkApp()->closeDocument(d);
    if (tabCount() == 0) {
        if (inkApp()->windows().size() > 1)
            close();
        else
            newTab();
    }
    return true;
}

bool MainWindow::saveDocument(Document *d, bool saveAs)
{
    if (!inkApp()->ensureLoaded(d, pageFor(d)))
        return false;
    QString path = d->path;
    if (d->isUntitled() || saveAs) {
        if (!isVisible())
            show();
        activateDocument(d);
        QString dir = !d->isUntitled() ? QFileInfo(d->path).absolutePath()
                                        : (cfg().saveDir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : cfg().saveDir);
        const QString name = d->isUntitled() ? d->suggestedFileName() : d->fileName();
        const QString md = tr("Markdown (*.md)"), txt = tr("Text (*.txt)"), all = tr("All files (*)");
        QString selected = d->mode == Document::Mode::Rich ? md : txt;
        const QString filters = d->mode == Document::Mode::Rich ? md + QStringLiteral(";;") + txt + QStringLiteral(";;") + all
                                                                : txt + QStringLiteral(";;") + md + QStringLiteral(";;") + all;
        path = QFileDialog::getSaveFileName(this, saveAs ? tr("Save as") : tr("Save"), dir + u'/' + name, filters, &selected);
        if (path.isEmpty())
            return false;
        if (QFileInfo(path).suffix().isEmpty() && selected != all)
            path += selected == md ? QStringLiteral(".md") : QStringLiteral(".txt");
    }
    if (!Document::canEncode(d->contentText(), d->enc)) {
        const QString enc = Document::encName(d->enc, d->bom);
        const int r = dialogs::ask(this, tr("Save"), tr("“%1” has characters that %2 cannot store.").arg(d->displayName(), enc),
                                   tr("Saved as UTF-8 every character is kept. In %1 they would turn into question marks.").arg(enc),
                                   {tr("Save as UTF-8"), tr("Save anyway"), tr("Cancel")});
        if (r == 0) {
            d->enc = Document::Enc::Utf8;
            d->bom = false;
        } else if (r != 1) {
            return false;
        }
    }
    QString err;
    inkApp()->unwatch(d);
    if (!d->isUntitled() && !saveAs) {
        // A .txt switched to Markdown is saved as .md, and the reverse.
        const QString wanted = Document::pathForMode(d->path, d->mode);
        if (wanted != d->path && !QFileInfo::exists(wanted) && QFile::rename(d->path, wanted)) {
            cfg().fileModes.remove(QFileInfo(d->path).absoluteFilePath());
            cfg().recentFiles.removeAll(QFileInfo(d->path).absoluteFilePath());
            path = wanted;
        }
    }
    const bool ok = d->saveToFile(path, &err);
    inkApp()->watch(d);
    if (!ok) {
        // A read-only file or folder, a full disk, a missing drive: offer another place.
        const int r = dialogs::ask(this, tr("Could not save"), tr("“%1” could not be saved:\n%2").arg(QDir::toNativeSeparators(path), err),
                                   tr("Your text is still here and safe. You can save it somewhere else."), {tr("Save as…"), tr("Cancel")});
        return r == 0 && saveDocument(d, true);
    }
    if (Document::modeForPath(path, 0) != d->mode)
        inkApp()->rememberFileMode(path, d->mode);
    Session *s = inkApp()->session();
    if (cfg().historyEnabled && d->serial != d->snapshotSerial)
        s->snapshot(d, d->contentText());
    s->touch(d);
    inkApp()->addRecent(path);
    updateTabText(d);
    updateStatusFile();
    return true;
}

void MainWindow::saveViewStates()
{
    for (DocPage *p : pages())
        p->saveViewState();
}

void MainWindow::watchDocument(Document *d)
{
    connect(d, &Document::titleChanged, this, [this, d] { updateTabText(d); });
    connect(d, &Document::modifiedChanged, this, [this, d] { updateTabText(d); });
    connect(d, &Document::metaChanged, this, [this, d] {
        if (d == currentDoc())
            updateStatusFile();
    });
}

void MainWindow::updateTabText(Document *d)
{
    const int i = m_tabs->indexOf(d);
    if (i < 0)
        return;
    m_tabs->setTabText(i, d->displayName());
    QString tip = d->isUntitled() ? d->displayName() : QDir::toNativeSeparators(d->path);
    if (d->isUntitled() && !d->isEmpty())
        tip += u'\n' + tr("Not saved as a file yet (Inkling keeps it safe meanwhile)");
    else if (!d->isUntitled() && d->isModified())
        tip += u'\n' + tr("Unsaved changes");
    m_tabs->setTabToolTip(i, tip);
    m_tabs->update();
    if (d == currentDoc())
        updateTitle();
    inkApp()->session()->metaChanged();
}

void MainWindow::currentChanged(int)
{
    DocPage *page = currentPage();
    if (!page) {
        updateTitle();
        updateChrome();
        return;
    }
    if (page != m_sidePage)
        m_stack->setCurrentWidget(page);
    Editor *e = page->ensureEditor();
    if (e && page != m_connectedPage)
        connectCurrent();
    if (e && isActiveWindow())
        e->widget()->setFocus();
    updateTitle();
    inkApp()->session()->metaChanged();
}

void MainWindow::onEditorCreated(DocPage *page, Editor *e)
{
    // With two tabs on show, the one being typed in is the current one.
    connect(e->hub(), &EditorHub::focused, this, [this, page] {
        if (page->doc() && page->doc() != currentDoc())
            setCurrentIndex(m_tabs->indexOf(page->doc()));
    });
    if (page == currentPage()) {
        m_connectedPage = nullptr;
        connectCurrent();
        if (Editor *e = page->editor())
            e->widget()->setFocus();
    }
}

void MainWindow::connectCurrent()
{
    for (const auto &c : m_conns)
        disconnect(c);
    m_conns.clear();
    DocPage *page = currentPage();
    m_connectedPage = page;
    Editor *e = page ? page->editor() : nullptr;
    Document *d = page ? page->doc() : nullptr;
    if (e && d) {
        e->widget()->setAccessibleName(d->displayName());
        m_conns << connect(e->hub(), &EditorHub::cursorMoved, this, [this] {
            updatePosition();
            updateFormatState();
            scheduleCounts();
            if (m_outline->isVisible())
                if (Editor *ed = currentEditor())
                    m_outline->highlightBlock(ed->textCursor().blockNumber());
            inkApp()->session()->metaChanged();
        });
        m_conns << connect(e->hub(), &EditorHub::zoomChanged, this, [this, d](int z) {
            d->zoom = z;
            updateStatusFile();
            inkApp()->session()->metaChanged();
        });
        m_conns << connect(e->hub(), &EditorHub::editLinkRequested, this, &MainWindow::editLink);
        m_conns << connect(e->hub(), &EditorHub::noteLinkActivated, this, &MainWindow::openNoteLink);
        m_conns << connect(d, &Document::contentChanged, this, [this] {
            scheduleCounts();
            if (m_outline->isVisible())
                m_outlineTimer.start();
            if (m_find->isVisible())
                m_searchTimer.start();
        });
    }
    if (m_find->isVisible())
        runSearch(false, 0);
    updatePosition();
    updateCounts();
    updateFormatState();
    updateStatusFile();
    updateChrome();
}

// --- status / chrome -------------------------------------------------------------

void MainWindow::updateTitle()
{
    Document *d = currentDoc();
    if (!d) {
        m_header->setTitle(QStringLiteral("Inkling"));
        setWindowTitle(QStringLiteral("Inkling"));
        return;
    }
    const QString name = d->displayName();
    m_header->setTitle(name + (d->isModified() ? QStringLiteral(" •") : QString()) + QStringLiteral(" - Inkling"));
    setWindowTitle(name + QStringLiteral(" - Inkling"));
}

void MainWindow::updatePosition()
{
    Editor *e = currentEditor();
    if (!e) {
        m_status->position()->setText(QString());
        return;
    }
    const QTextCursor c = e->textCursor();
    m_status->position()->setText(tr("Ln %1, Col %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1));
}

void MainWindow::scheduleCounts()
{
    // Small notes update on every keystroke; huge ones at most every 300 ms.
    Editor *e = currentEditor();
    if (e && e->document()->characterCount() < 300000)
        updateCounts();
    else if (!m_countTimer.isActive())
        m_countTimer.start();
}

void MainWindow::updateCounts()
{
    Editor *e = currentEditor();
    if (!e) {
        m_status->counts()->setText(QString());
        return;
    }
    const QTextCursor c = e->textCursor();
    const QLocale loc;
    auto words = [&](int n) { return n == 1 ? tr("1 word") : tr("%1 words").arg(loc.toString(n)); };
    auto chars = [&](const QString &s) {
        // Images are one U+FFFC in the text but no character of it.
        const int n = int(s.size() - s.count(QChar::ObjectReplacementCharacter));
        return n == 1 ? tr("1 character") : tr("%1 characters").arg(loc.toString(n));
    };
    if (c.hasSelection()) {
        const QString s = c.selectedText();
        m_status->counts()->setText(tr("Selection: %1").arg(words(countWords(s))) + QStringLiteral(" · ") + chars(s));
    } else {
        const QString s = e->document()->toPlainText();
        const int n = countWords(s);
        m_status->counts()->setText(words(n) + QStringLiteral(" · ") + chars(s));
        // The details: what was written since Inkling started, and how long it reads.
        Document *d = currentDoc();
        if (d && d->wordsAtStart < 0)
            d->wordsAtStart = n;
        const int written = d ? n - d->wordsAtStart : 0;
        const int minutes = qMax(1, int(std::lround(n / 230.0)));
        const int paragraphs = int(std::count_if(s.cbegin(), s.cend(), [](QChar ch) { return ch == u'\n'; })) + 1;
        const int noSpaces = int(std::count_if(s.cbegin(), s.cend(), [](QChar ch) { return !ch.isSpace() && ch != QChar::ObjectReplacementCharacter; }));
        QStringList tip;
        tip << tr("This session: %1").arg((written > 0 ? QStringLiteral("+") : QString()) + words(written))
            << tr("Reading time: about %1 min").arg(loc.toString(minutes))
            << tr("Characters without spaces: %1").arg(loc.toString(noSpaces))
            << tr("Lines: %1").arg(loc.toString(paragraphs));
        m_status->counts()->setToolTip(tip.join(u'\n'));
    }
}

void MainWindow::updateFormatState()
{
    RichEditor *r = rich();
    if (!r || m_updatingFormat)
        return;
    m_updatingFormat = true;
    const QTextCharFormat f = r->currentCharFormat();
    const QTextBlock b = r->textCursor().block();
    const int h = b.blockFormat().headingLevel();
    act("format.bold")->setChecked(h == 0 && ops::hasFlag(f, md::Bold));
    act("format.italic")->setChecked(ops::hasFlag(f, md::Italic));
    act("format.strike")->setChecked(ops::hasFlag(f, md::Strike));
    act("format.code")->setChecked(ops::hasFlag(f, md::Code) && !ops::isCodeBlock(b));
    act("format.paragraph")->setChecked(h == 0);
    for (int i = 1; i <= 6; ++i)
        m_act.value(QStringLiteral("format.h%1").arg(i))->setChecked(h == i);
    const QTextList *l = b.textList();
    const bool ordered = l && md::isOrderedStyle(l->format().style());
    const bool task = l && b.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker;
    act("format.bullets")->setChecked(l && !ordered && !task);
    act("format.numbers")->setChecked(ordered);
    act("format.tasks")->setChecked(task);
    act("format.quote")->setChecked(ops::quoteLevel(b) > 0);
    act("format.codeBlock")->setChecked(ops::isCodeBlock(b));
    // Inside a table only inline formatting applies.
    const bool cell = r->inTable();
    for (const char *id : {"format.paragraph", "format.h1", "format.h2", "format.h3", "format.h4", "format.h5", "format.h6",
                           "format.bullets", "format.numbers", "format.tasks", "format.indent", "format.outdent",
                           "format.quote", "format.codeBlock", "format.rule", "format.table"})
        act(id)->setEnabled(!cell);
    m_format->setHeadingText(h ? tr("Heading %1").arg(h) : tr("Normal text"));
    m_updatingFormat = false;
}

void MainWindow::updateStatusFile()
{
    Document *d = currentDoc();
    Editor *e = currentEditor();
    m_status->mode()->setText(d ? (d->mode == Document::Mode::Rich ? QStringLiteral("Markdown") : tr("Plain text")) : QString());
    m_status->encoding()->setText(d ? Document::encName(d->enc, d->bom) : QString());
    m_status->eol()->setText(d ? Document::eolName(d->eol) : QString());
    m_status->zoom()->setText(e ? QStringLiteral("%1%").arg(e->zoom()) : QString());
    const bool richDoc = d && d->mode == Document::Mode::Rich;
    m_status->mode()->setToolTip(richDoc
        ? tr("Formatted text (Markdown). Click to switch this file to plain text.")
        : tr("Plain text. Click to switch this file to formatted text (Markdown)."));
    m_status->encoding()->setToolTip(tr("Encoding of this file: how its letters are stored as bytes. It is detected when "
                                        "opening and kept when saving. UTF-8 suits almost everything; change it only if "
                                        "another program shows strange characters."));
    m_status->eol()->setToolTip(tr("Line endings of this file: LF (Linux, macOS) or CRLF (Windows). They are detected "
                                   "and kept so the file does not change for other programs. The default for new files "
                                   "is set in Preferences ▸ Files."));
    act("format.richMode")->setChecked(d && d->mode == Document::Mode::Rich);
    const bool file = d && !d->isUntitled();
    act("file.reload")->setEnabled(file);
    act("file.showInFolder")->setEnabled(file);
    act("file.copyPath")->setEnabled(file);
    act("tabs.pin")->setChecked(d && d->pinned);
}

void MainWindow::updateChrome()
{
    Editor *e = currentEditor();
    const bool richDoc = e && e->isRich();
    m_format->setVisible(cfg().showFormatBar && richDoc && !m_focusMode);
    m_status->setVisible(cfg().showStatusBar && !m_focusMode);
    const bool outline = cfg().showOutline && richDoc && !m_focusMode;
    if (outline != m_outline->isVisible()) {
        m_outline->setVisible(outline);
        if (outline)
            m_outline->rebuild(e->document());
    }
    m_header->setTabsVisible(!m_focusMode);
    for (auto it = m_act.cbegin(); it != m_act.cend(); ++it)
        if (it.key().startsWith(u"format.") && it.key() != u"format.richMode")
            it.value()->setEnabled(richDoc);
    act("view.wordWrap")->setChecked(cfg().wordWrap);
    act("view.lineNumbers")->setChecked(cfg().lineNumbers);
    act("view.readingWidth")->setChecked(cfg().limitWidth);
    m_status->widthButton()->setIcon(icons::get(cfg().limitWidth ? Icon::LayoutCentered : Icon::LayoutFull, theme::current().text));
    m_status->widthButton()->setToolTip(cfg().limitWidth
        ? tr("Centred: the text sits in a column with margins at the sides and lines wrap. Click to use the whole width of the window.")
        : tr("Full width: the text starts at the left edge and lines do not wrap; long ones scroll sideways. Click to centre it in a column."));
    act("view.formatBar")->setChecked(cfg().showFormatBar);
    act("view.statusBar")->setChecked(cfg().showStatusBar);
    act("view.outline")->setChecked(cfg().showOutline);
    act("view.focus")->setChecked(m_focusMode);
    act("view.dimSentence")->setChecked(cfg().focusDim == u"sentence");
    act("view.dimParagraph")->setChecked(cfg().focusDim == u"paragraph");
    act("view.typewriter")->setChecked(cfg().typewriter);
    act("view.fullscreen")->setChecked(isFullScreen());
    act("file.history")->setEnabled(cfg().historyEnabled);
    m_find->reposition();
}

void MainWindow::applySettings()
{
    applyShortcuts();
    const EditorConfig c = inkApp()->editorConfig();
    for (DocPage *p : pages())
        if (p->editor())
            p->editor()->applyConfig(c);
    updateChrome();
    m_tabs->update();
}

void MainWindow::themeChanged()
{
    const Theme &t = theme::current();
    const QHash<QString, Icon> ic = actionIcons();
    for (auto it = ic.cbegin(); it != ic.cend(); ++it)
        if (QAction *a = m_act.value(it.key()))
            a->setIcon(icons::get(it.value(), t.text));
    m_header->updateIcons();
    m_find->updateIcons();
    applySettings();
    update();
}

// --- search ------------------------------------------------------------------------

void MainWindow::openFindBar(bool withReplace)
{
    QString seed;
    if (Editor *e = currentEditor())
        seed = e->textCursor().selectedText();
    m_find->open(withReplace, seed);
}

void MainWindow::runSearch(bool jump, int direction)
{
    Editor *e = currentEditor();
    m_matches.clear();
    m_matchIndex = -1;
    if (!e || !m_find->isVisible()) {
        if (e)
            e->setSearchSelections({});
        return;
    }
    const QString pat = m_find->pattern();
    if (pat.isEmpty()) {
        e->setSearchSelections({});
        m_find->setResult(-1, 0, false);
        return;
    }
    const QString text = e->document()->toPlainText();
    const Qt::CaseSensitivity cs = m_find->caseSensitive() ? Qt::CaseSensitive : Qt::CaseInsensitive;
    constexpr int kMax = 200000;
    bool invalid = false;
    if (m_find->regex()) {
        QRegularExpression re(m_find->wholeWord() ? QStringLiteral("\\b(?:%1)\\b").arg(pat) : pat,
                              QRegularExpression::UseUnicodePropertiesOption | QRegularExpression::MultilineOption
                                  | (cs == Qt::CaseInsensitive ? QRegularExpression::CaseInsensitiveOption : QRegularExpression::NoPatternOption));
        if (!re.isValid()) {
            invalid = true;
        } else {
            auto it = re.globalMatch(text);
            while (it.hasNext() && m_matches.size() < kMax) {
                const QRegularExpressionMatch m = it.next();
                if (m.capturedLength() > 0)
                    m_matches.append({int(m.capturedStart()), int(m.capturedLength())});
            }
        }
    } else {
        qsizetype from = 0, i;
        while ((i = text.indexOf(pat, from, cs)) >= 0 && m_matches.size() < kMax) {
            const qsizetype end = i + pat.size();
            const bool okStart = !m_find->wholeWord() || i == 0 || !text[i - 1].isLetterOrNumber();
            const bool okEnd = !m_find->wholeWord() || end >= text.size() || !text[end].isLetterOrNumber();
            if (okStart && okEnd)
                m_matches.append({int(i), int(pat.size())});
            from = i + qMax<qsizetype>(1, pat.size());
        }
    }
    const QTextCursor c = e->textCursor();
    if (!m_matches.isEmpty()) {
        if (direction > 0) {
            const int after = c.hasSelection() ? c.selectionStart() + 1 : c.position();
            m_matchIndex = 0;
            for (int k = 0; k < m_matches.size(); ++k)
                if (m_matches[k].first >= after) {
                    m_matchIndex = k;
                    break;
                }
        } else if (direction < 0) {
            const int before = c.selectionStart();
            m_matchIndex = int(m_matches.size()) - 1;
            for (int k = int(m_matches.size()) - 1; k >= 0; --k)
                if (m_matches[k].first < before) {
                    m_matchIndex = k;
                    break;
                }
        } else {
            const int at = c.selectionStart();
            m_matchIndex = 0;
            for (int k = 0; k < m_matches.size(); ++k)
                if (m_matches[k].first >= at) {
                    m_matchIndex = k;
                    break;
                }
        }
    }
    // Highlight a window of matches around the current one; enough for any screen.
    QList<QTextEdit::ExtraSelection> sel;
    const Theme &t = theme::current();
    const int lo = qMax(0, m_matchIndex - 2500), hi = qMin(int(m_matches.size()), qMax(m_matchIndex, 0) + 2500);
    QTextDocument *doc = e->document();
    for (int k = lo; k < hi; ++k) {
        QTextEdit::ExtraSelection s;
        s.cursor = QTextCursor(doc);
        s.cursor.setPosition(m_matches[k].first);
        s.cursor.setPosition(m_matches[k].first + m_matches[k].second, QTextCursor::KeepAnchor);
        s.format.setBackground(k == m_matchIndex ? t.matchCurrent() : t.match());
        sel.append(s);
    }
    e->setSearchSelections(sel);
    if (jump && m_matchIndex >= 0) {
        QTextCursor j(doc);
        j.setPosition(m_matches[m_matchIndex].first);
        j.setPosition(m_matches[m_matchIndex].first + m_matches[m_matchIndex].second, QTextCursor::KeepAnchor);
        e->setTextCursor(j);
        e->ensureCursorVisible();
    }
    m_find->setResult(m_matchIndex, int(m_matches.size()), invalid);
}

void MainWindow::replace(bool all)
{
    Editor *e = currentEditor();
    if (!e || e->isReadOnly() || m_matches.isEmpty())
        return;
    QTextDocument *doc = e->document();
    const QString rep = m_find->replacement();
    QRegularExpression re;
    if (m_find->regex())
        re = QRegularExpression(m_find->pattern(), QRegularExpression::UseUnicodePropertiesOption
                                                       | (m_find->caseSensitive() ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption));
    auto replacementFor = [&](int start, int len) {
        if (!m_find->regex())
            return rep;
        QString matched = doc->toPlainText().mid(start, len);
        return matched.replace(re, rep);
    };
    QTextCursor c(doc);
    if (all) {
        const QString text = doc->toPlainText();
        c.beginEditBlock();
        for (int k = int(m_matches.size()) - 1; k >= 0; --k) {
            const auto [s, l] = m_matches[k];
            QString r = rep;
            if (m_find->regex()) {
                QString matched = text.mid(s, l);
                r = matched.replace(re, rep);
            }
            c.setPosition(s);
            c.setPosition(s + l, QTextCursor::KeepAnchor);
            c.insertText(r);
        }
        c.endEditBlock();
        runSearch(false, 0);
        return;
    }
    if (m_matchIndex < 0)
        return;
    const auto [s, l] = m_matches[m_matchIndex];
    const QTextCursor cur = e->textCursor();
    if (cur.selectionStart() != s || cur.selectionEnd() != s + l) {
        runSearch(true, 0);
        return;
    }
    const QString r = replacementFor(s, l);
    c.setPosition(s);
    c.setPosition(s + l, QTextCursor::KeepAnchor);
    c.beginEditBlock();
    c.insertText(r);
    c.endEditBlock();
    e->setTextCursor(c);
    runSearch(true, 1);
}

// --- commands -------------------------------------------------------------------------

void MainWindow::insertDate()
{
    Editor *e = currentEditor();
    if (!e || e->isReadOnly())
        return;
    const QDateTime now = QDateTime::currentDateTime();
    const QString s = cfg().dateFormat.isEmpty() ? QLocale().toString(now, QLocale::ShortFormat) : now.toString(cfg().dateFormat);
    QTextCursor c = e->textCursor();
    c.insertText(s);
    e->setTextCursor(c);
}

void MainWindow::gotoLine()
{
    Editor *e = currentEditor();
    if (!e)
        return;
    const int count = e->document()->blockCount();
    bool ok = false;
    const int line = dialogs::getInt(this, tr("Go to line"), tr("Line (1–%1):").arg(count),
                                     e->textCursor().blockNumber() + 1, 1, count, &ok);
    if (!ok)
        return;
    QTextCursor c(e->document()->findBlockByNumber(line - 1));
    e->setTextCursor(c);
    e->centerOnCursor();
    e->widget()->setFocus();
}

namespace {

// The lines of a note as the editor shows them, without loading it into one.
QStringList linesOf(Document *d)
{
    if (QTextDocument *td = d->text()) {
        QStringList out;
        for (QTextBlock b = td->firstBlock(); b.isValid(); b = b.next())
            out << b.text();
        return out;
    }
    QString raw;
    Session *s = inkApp()->session();
    if (s->hasContent(d->id())) {
        raw = s->readContent(d->id());
    } else if (!d->path.isEmpty()) {
        QFile f(d->path);
        if (f.size() > 50 * 1024 * 1024 || !f.open(QIODevice::ReadOnly))
            return {};
        Document::Enc enc;
        bool bom = false;
        raw = Document::decode(f.readAll(), &enc, &bom);
    }
    if (d->mode == Document::Mode::Plain)
        return raw.split(u'\n');
    QStringList out;
    for (const md::Block &b : md::parse(raw)) {
        if (b.kind == md::Block::TableRow) {
            for (const QList<md::Run> &cell : b.cells) {
                QString t;
                for (const md::Run &r : cell)
                    t += (r.flags & md::Image) ? QString(QChar::ObjectReplacementCharacter) : r.text;
                out << t;
            }
        } else {
            QString t;
            for (const md::Run &r : b.runs)
                t += (r.flags & md::Image) ? QString(QChar::ObjectReplacementCharacter) : r.text;
            out << t;
        }
    }
    return out;
}

} // namespace

void MainWindow::findInAllTabs()
{
    QString seed;
    if (Editor *e = currentEditor())
        seed = e->textCursor().selectedText();
    if (seed.contains(QChar::ParagraphSeparator))
        seed.clear();
    m_palette->openSearch(tr("Find in all tabs…"), seed, [this](const QString &query) {
        QList<CommandPalette::Result> results;
        const QString q = query.trimmed().isEmpty() ? QString() : query;
        if (q.isEmpty())
            return results;
        // This window's tabs first, then the others.
        QList<Document *> docs = documents();
        for (MainWindow *w : inkApp()->windows())
            if (w != this)
                docs += w->documents();
        constexpr int kMax = 500;
        for (Document *d : std::as_const(docs)) {
            const QStringList lines = linesOf(d);
            int occurrence = 0;
            for (int ln = 0; ln < lines.size() && results.size() < kMax; ++ln) {
                const QString &line = lines[ln];
                for (int at = int(line.indexOf(q, 0, Qt::CaseInsensitive)); at >= 0 && results.size() < kMax;
                     at = int(line.indexOf(q, at + q.size(), Qt::CaseInsensitive))) {
                    const int from = qMax(0, at - 40);
                    QString snippet = line.mid(from, at - from + q.size() + 80).simplified();
                    snippet.remove(QChar::ObjectReplacementCharacter);
                    if (from > 0)
                        snippet.prepend(QStringLiteral("…"));
                    const QPointer<Document> doc(d);
                    const int nth = occurrence++;
                    results.append({snippet, d->displayName(), [doc, q, nth] {
                        MainWindow *w = doc ? inkApp()->windowOf(doc) : nullptr;
                        if (!w)
                            return;
                        w->activateDocument(doc);
                        Editor *e = w->currentEditor();
                        if (!e || !e->document())
                            return;
                        QTextCursor c(e->document()), hit;
                        for (int i = 0; i <= nth; ++i) {
                            const QTextCursor f = e->document()->find(q, c);
                            if (f.isNull())
                                break;
                            hit = c = f;
                        }
                        if (!hit.isNull()) {
                            e->setTextCursor(hit);
                            e->centerOnCursor();
                        }
                        e->widget()->setFocus();
                    }});
                }
            }
        }
        return results;
    });
}

void MainWindow::insertImage()
{
    auto *r = dynamic_cast<RichEditor *>(currentEditor());
    Document *d = currentDoc();
    if (!r || !d)
        return;
    QStringList patterns;
    for (const QByteArray &f : QImageReader::supportedImageFormats())
        patterns << QStringLiteral("*.") + QString::fromLatin1(f);
    const QString dir = d->isUntitled() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : QFileInfo(d->path).absolutePath();
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Insert image"), dir,
        tr("Images (%1)").arg(patterns.join(u' ')) + QStringLiteral(";;") + tr("All files (*)"));
    if (files.isEmpty())
        return;
    r->insertImages(files);
    r->setFocus();
}

// [[note]], [[note|shown]] or [[note#heading]]: the note is looked up next
// to this one, then in the folders below (as in an Obsidian vault).
void MainWindow::openNoteLink(const QString &link)
{
    const QString name = link.section(u'|', 0, 0).section(u'#', 0, 0).section(u'^', 0, 0).trimmed();
    Document *d = currentDoc();
    if (name.isEmpty() || !d)
        return;
    if (d->path.isEmpty()) {
        dialogs::message(this, tr("Link to a note"), tr("Save this note first: the notes it links to are looked up in its folder."));
        return;
    }
    const QString base = QFileInfo(d->path).absolutePath();
    auto findIn = [&name](const QString &dir) {
        for (const char *ext : {"", ".md", ".markdown", ".txt"}) {
            const QString p = dir + u'/' + name + QLatin1String(ext);
            if (QFileInfo(p).isFile())
                return p;
        }
        return QString();
    };
    QString found = findIn(base);
    if (found.isEmpty()) {
        QDirIterator it(base, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        for (int n = 0; found.isEmpty() && it.hasNext() && n < 2000; ++n)
            found = findIn(it.next());
    }
    if (found.isEmpty()) {
        const QString target = base + u'/' + name + (QFileInfo(name).suffix().isEmpty() ? QStringLiteral(".md") : QString());
        if (!dialogs::confirm(this, tr("Link to a note"), tr("“%1” does not exist yet. Create it next to this note?").arg(name),
                              tr("Create")))
            return;
        QDir().mkpath(QFileInfo(target).absolutePath());
        QFile f(target);
        if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            dialogs::message(this, tr("Link to a note"), tr("Could not create %1.").arg(QDir::toNativeSeparators(target)));
            return;
        }
        f.close();
        found = target;
    }
    static const QStringList text = {QStringLiteral("md"), QStringLiteral("markdown"), QStringLiteral("txt"), QString()};
    if (text.contains(QFileInfo(found).suffix().toLower()))
        inkApp()->openFiles({found}, this);
    else // an embedded picture or PDF: the system's viewer
        QDesktopServices::openUrl(QUrl::fromLocalFile(found));
}

void MainWindow::editLink()
{
    RichEditor *r = rich();
    if (!r)
        return;
    QTextCursor c = r->textCursor();
    int a = 0, z = 0;
    QString href;
    const bool existing = ops::linkRangeAt(r->document(), c.hasSelection() ? c.selectionStart() : c.position(), &a, &z, &href);
    QString text;
    if (existing && !c.hasSelection()) {
        QTextCursor s(r->document());
        s.setPosition(a);
        s.setPosition(z, QTextCursor::KeepAnchor);
        text = s.selectedText();
    } else {
        text = c.selectedText();
    }
    text.replace(QChar::ParagraphSeparator, u' ');
    if (href.isEmpty() && md::isBareUrl(text.trimmed()))
        href = text.trimmed();
    switch (dialogs::editLink(this, &text, &href, existing)) {
    case dialogs::LinkResult::Apply:
        if (!href.contains(u':') && !href.startsWith(u'/') && !href.startsWith(u'#') && href.contains(u'.'))
            href.prepend(QStringLiteral("https://"));
        r->applyLink(text, href);
        break;
    case dialogs::LinkResult::Remove:
        r->removeLinkAtCursor();
        break;
    case dialogs::LinkResult::Cancel:
        break;
    }
    r->setFocus();
}

void MainWindow::showHistory()
{
    Document *d = currentDoc();
    if (!d || !inkApp()->ensureLoaded(d, currentPage()))
        return;
    Session *s = inkApp()->session();
    s->flushNow(true);
    HistoryDialog dlg(s, d, this);
    connect(&dlg, &HistoryDialog::restoreRequested, this, [this, d, s](const QString &text) {
        Editor *e = currentEditor();
        if (!e || currentDoc() != d)
            return;
        s->snapshot(d, d->contentText());
        QTextDocument *doc = e->document();
        QTextCursor c(doc);
        c.beginEditBlock();
        if (e->isRich()) {
            md::replaceBlocks(doc, 0, doc->blockCount() - 1, md::parse(text), inkApp()->style());
        } else {
            c.select(QTextCursor::Document);
            c.insertText(text);
        }
        c.endEditBlock();
    });
    dlg.exec();
}

void MainWindow::printDocument(bool pdf)
{
    Document *d = currentDoc();
    Editor *e = currentEditor();
    if (!d || !e)
        return;
    QPrinter printer(QPrinter::HighResolution);
    printer.setPageMargins(QMarginsF(18, 16, 18, 16), QPageLayout::Millimeter);
    if (pdf) {
        QString base = d->isUntitled() ? d->suggestedFileName() : d->path;
        base = QFileInfo(base).completeBaseName();
        const QString dir = d->isUntitled() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : QFileInfo(d->path).absolutePath();
        const QString path = QFileDialog::getSaveFileName(this, tr("Export as PDF"), dir + u'/' + base + QStringLiteral(".pdf"), tr("PDF (*.pdf)"));
        if (path.isEmpty())
            return;
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(path);
        printer.setDocName(d->displayName());
    } else {
        QPrintDialog dlg(&printer, this);
        dlg.setWindowTitle(tr("Print"));
        if (dlg.exec() != QDialog::Accepted)
            return;
    }
    std::unique_ptr<QTextDocument> copy(e->document()->clone());
    QFont f = inkApp()->editorConfig().font;
    copy->setDefaultFont(f);
    copy->print(&printer);
}

bool MainWindow::exportPandoc(Document *d, QString target)
{
    if (!d || !d->text())
        return false;
    QString pandoc = qEnvironmentVariable("INKLING_PANDOC");
    if (pandoc.isEmpty())
        pandoc = QStandardPaths::findExecutable(QStringLiteral("pandoc"));
    if (pandoc.isEmpty()) {
        dialogs::message(this, tr("Export with Pandoc"),
                         tr("Pandoc is not installed. It is a free program that turns notes into Word, OpenDocument, EPUB, "
                            "LaTeX and many other formats; once installed, Inkling uses it from here.")
                             + QStringLiteral("\n\nhttps://pandoc.org/installing.html"));
        return false;
    }
    if (target.isEmpty()) {
        const QString base = QFileInfo(d->isUntitled() ? d->suggestedFileName() : d->path).completeBaseName();
        const QString dir = d->isUntitled() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : QFileInfo(d->path).absolutePath();
        const QStringList filters{tr("Word document (*.docx)"), tr("OpenDocument text (*.odt)"), tr("E-book (*.epub)"),
                                  tr("Rich text (*.rtf)"), tr("LaTeX (*.tex)"), tr("Web page (*.html *.htm)")};
        QString selected = filters.first();
        target = QFileDialog::getSaveFileName(this, tr("Export with Pandoc"), dir + u'/' + base + QStringLiteral(".docx"),
                                              filters.join(QStringLiteral(";;")), &selected);
        if (target.isEmpty())
            return false;
        if (QFileInfo(target).suffix().isEmpty()) {
            static const QRegularExpression ext(QStringLiteral("\\*(\\.[a-z]+)"));
            target += ext.match(selected).captured(1);
        }
    }
    const QString folder = d->isUntitled() ? QDir::currentPath() : QFileInfo(d->path).absolutePath();
    const QByteArray input = d->contentText().toUtf8();
    // Pandoc's Markdown with what Inkling writes: tasks, tables, ~~strike~~,
    // $math$ and [[links]]. Older versions without wiki links get plain Markdown.
    QString err;
    for (const QString &from : {QStringLiteral("markdown+wikilinks_title_after_pipe"), QStringLiteral("markdown")}) {
        QProcess p;
        p.setWorkingDirectory(folder);
        QApplication::setOverrideCursor(Qt::WaitCursor);
        p.start(pandoc, {QStringLiteral("--from"), from, QStringLiteral("--standalone"), QStringLiteral("--resource-path"), folder,
                         QStringLiteral("--output"), target});
        bool done = p.waitForStarted(10000);
        if (done) {
            p.write(input);
            p.closeWriteChannel();
            done = p.waitForFinished(120000);
        }
        QApplication::restoreOverrideCursor();
        if (done && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0)
            return true;
        err = done ? QString::fromLocal8Bit(p.readAllStandardError()).trimmed() : p.errorString();
        if (!done)
            p.kill();
        if (!err.contains(QStringLiteral("xtension")))
            break;
    }
    dialogs::message(this, tr("Export with Pandoc"), tr("Pandoc could not export the note:\n%1").arg(err.left(1500)));
    return false;
}

bool MainWindow::exportHtml(Document *d, QString target)
{
    if (!d || !d->text())
        return false;
    if (target.isEmpty()) {
        const QString base = QFileInfo(d->isUntitled() ? d->suggestedFileName() : d->path).completeBaseName();
        const QString dir = d->isUntitled() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : QFileInfo(d->path).absolutePath();
        target = QFileDialog::getSaveFileName(this, tr("Export as HTML"), dir + u'/' + base + QStringLiteral(".html"), tr("Web page (*.html *.htm)"));
        if (target.isEmpty())
            return false;
    }
    const QString folder = d->isUntitled() ? QString() : QFileInfo(d->path).absolutePath();
    QString body;
    if (d->mode == Document::Mode::Rich) {
        // Pictures on this computer go inside the page, so it works anywhere.
        const QMimeDatabase mimes;
        body = md::toHtml(md::extract(d->text()), [&folder, &mimes](const QString &src) -> QString {
            const QUrl url = images::resolve(src, folder);
            if (!url.isLocalFile())
                return src;
            QFile f(url.toLocalFile());
            if (f.size() > 20 * 1024 * 1024 || !f.open(QIODevice::ReadOnly))
                return src;
            return QStringLiteral("data:") + mimes.mimeTypeForFile(f.fileName()).name() + QStringLiteral(";base64,")
                + QString::fromLatin1(f.readAll().toBase64());
        });
    } else {
        body = QStringLiteral("<pre>") + d->text()->toPlainText().toHtmlEscaped() + QStringLiteral("</pre>\n");
    }
    const QString html = QStringLiteral(
        "<!DOCTYPE html>\n<html lang=\"%1\">\n<head>\n<meta charset=\"utf-8\">\n"
        "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
        "<meta name=\"generator\" content=\"Inkling\">\n<title>%2</title>\n<style>\n"
        ":root { color-scheme: light dark; --muted: #6b6b76; --line: #d9d9e0; --code: #f2f2f5; --accent: #4f7cff; }\n"
        "@media (prefers-color-scheme: dark) { :root { --muted: #a0a0ab; --line: #3a3a44; --code: #24242b; --accent: #7d9dff; } }\n"
        "body { max-width: 46rem; margin: 2.5rem auto; padding: 0 1.25rem; font: 17px/1.6 system-ui, sans-serif; }\n"
        "h1, h2, h3, h4, h5, h6 { line-height: 1.25; margin: 1.4em 0 .4em; }\n"
        "p { margin: 0 0 .25em; } p.empty { min-height: .8em; }\n"
        "a { color: var(--accent); } img { max-width: 100%; height: auto; vertical-align: middle; }\n"
        "code, pre { font-family: ui-monospace, 'Cascadia Code', 'JetBrains Mono', monospace; font-size: .9em; }\n"
        "code { background: var(--code); padding: .1em .35em; border-radius: 4px; }\n"
        "pre { background: var(--code); padding: .8em 1em; border-radius: 6px; overflow-x: auto; }\n"
        "pre code { background: none; padding: 0; }\n"
        "blockquote { margin: .5em 0; padding-left: 1em; border-left: 3px solid var(--line); color: var(--muted); }\n"
        "hr { border: 0; border-top: 1px solid var(--line); margin: 1.2em 0; }\n"
        "table { border-collapse: collapse; margin: .6em 0; } th, td { border: 1px solid var(--line); padding: .35em .7em; }\n"
        "li.task { list-style: none; } li.task input { margin: 0 .4em 0 -1.3em; }\n"
        "</style>\n</head>\n<body>\n%3</body>\n</html>\n")
        .arg(QLocale().name().section(u'_', 0, 0), d->displayName().toHtmlEscaped(), body);
    QSaveFile f(target);
    if (!f.open(QIODevice::WriteOnly) || f.write(html.toUtf8()) < 0 || !f.commit()) {
        dialogs::message(this, tr("Export as HTML"), tr("Could not write %1.").arg(QDir::toNativeSeparators(target)) + u"\n\n" + f.errorString());
        return false;
    }
    return true;
}

void MainWindow::renameTab(int index)
{
    Document *d = m_tabs->docAt(index);
    if (!d)
        return;
    bool ok = false;
    if (d->isUntitled()) {
        const QString t = dialogs::getText(this, tr("Rename tab"), tr("Name:"), d->displayName(), &ok);
        if (ok) {
            d->customTitle = t.trimmed();
            Q_EMIT d->titleChanged();
        }
        return;
    }
    const QFileInfo fi(d->path);
    const QString name = dialogs::getText(this, tr("Rename file"), tr("New file name:"), fi.fileName(), &ok).trimmed();
    if (!ok || name.isEmpty() || name == fi.fileName())
        return;
    const QString target = fi.absoluteDir().filePath(name);
    if (QFileInfo::exists(target)) {
        dialogs::message(this, tr("Rename file"), tr("A file named “%1” already exists.").arg(name));
        return;
    }
    inkApp()->unwatch(d);
    if (!QFile::rename(d->path, target)) {
        inkApp()->watch(d);
        dialogs::message(this, tr("Rename file"), tr("The file could not be renamed."));
        return;
    }
    d->path = target;
    d->refreshDiskStamp();
    inkApp()->watch(d);
    inkApp()->addRecent(target);
    Q_EMIT d->titleChanged();
    Q_EMIT d->metaChanged();
}

void MainWindow::duplicateTab(Document *d)
{
    if (!inkApp()->ensureLoaded(d, pageFor(d)))
        return;
    Document *copy = inkApp()->createDocument(d->mode);
    copy->setContent(d->contentText(), d->mode, inkApp()->style(), false);
    copy->enc = d->enc;
    copy->bom = d->bom;
    copy->eol = d->eol;
    const QString base = d->isUntitled() ? d->displayName() : QFileInfo(d->path).completeBaseName();
    copy->customTitle = tr("%1 (copy)").arg(base);
    addDocument(copy, m_tabs->indexOf(d) + 1, true);
    inkApp()->session()->touch(copy);
}

void MainWindow::togglePin(Document *d)
{
    d->pinned = !d->pinned;
    int pinned = 0;
    for (Document *x : documents())
        if (x != d && x->pinned)
            ++pinned;
    const int from = m_tabs->indexOf(d);
    m_tabs->moveTab(from, qMin(pinned, tabCount() - 1));
    updateTabText(d);
    updateStatusFile();
}

void MainWindow::tabContextMenu(int index, const QPoint &global)
{
    QMenu menu(this);
    if (index < 0) {
        menu.addAction(act("file.newTab"));
        menu.addAction(act("file.reopenClosed"));
        menu.exec(global);
        return;
    }
    Document *d = m_tabs->docAt(index);
    QAction *close = menu.addAction(tr("Close"));
    QAction *closeOthers = menu.addAction(tr("Close other tabs"));
    QAction *closeRight = menu.addAction(tr("Close tabs to the right"));
    menu.addSeparator();
    QAction *pin = menu.addAction(d->pinned ? tr("Unpin") : tr("Pin"));
    QAction *rename = menu.addAction(d->isUntitled() ? tr("Rename…") : tr("Rename file…"));
    QAction *duplicate = menu.addAction(tr("Duplicate"));
    QAction *beside = menu.addAction(d == besideDoc() ? tr("Close split view") : tr("Open in split view"));
    QAction *detach = menu.addAction(tr("Move to new window"));
    detach->setEnabled(tabCount() > 1);
    menu.addSeparator();
    QAction *copyPath = menu.addAction(tr("Copy file path"));
    QAction *folder = menu.addAction(tr("Show in folder"));
    copyPath->setEnabled(!d->isUntitled());
    folder->setEnabled(!d->isUntitled());
    menu.addSeparator();
    QAction *history = menu.addAction(tr("Version history…"));
    QAction *chosen = menu.exec(global);
    if (!chosen)
        return;
    if (chosen == beside) {
        d == besideDoc() ? closeSplit() : showBeside(d);
    } else if (chosen == close) {
        closeTab(m_tabs->indexOf(d));
    } else if (chosen == closeOthers || chosen == closeRight) {
        const QList<Document *> docs = documents();
        const int at = int(docs.indexOf(d));
        for (int i = int(docs.size()) - 1; i >= 0; --i) {
            if (docs[i] == d || docs[i]->pinned || (chosen == closeRight && i < at))
                continue;
            if (!closeTab(m_tabs->indexOf(docs[i])))
                break;
        }
    } else if (chosen == pin) {
        togglePin(d);
    } else if (chosen == rename) {
        renameTab(m_tabs->indexOf(d));
    } else if (chosen == duplicate) {
        duplicateTab(d);
    } else if (chosen == detach) {
        inkApp()->detachToNewWindow(d, this, QCursor::pos());
    } else if (chosen == copyPath) {
        QGuiApplication::clipboard()->setText(QDir::toNativeSeparators(d->path));
    } else if (chosen == folder) {
        showInFolder(d->path);
    } else if (chosen == history) {
        setCurrentIndex(m_tabs->indexOf(d));
        showHistory();
    }
}

void MainWindow::showInFolder(const QString &path)
{
#ifdef Q_OS_WIN
    QProcess::startDetached(QStringLiteral("explorer.exe"), {QStringLiteral("/select,"), QDir::toNativeSeparators(path)});
#else
    const bool ok = QProcess::startDetached(QStringLiteral("dbus-send"),
        {QStringLiteral("--session"), QStringLiteral("--dest=org.freedesktop.FileManager1"), QStringLiteral("--type=method_call"),
         QStringLiteral("/org/freedesktop/FileManager1"), QStringLiteral("org.freedesktop.FileManager1.ShowItems"),
         QStringLiteral("array:string:") + QUrl::fromLocalFile(path).toString(), QStringLiteral("string:")});
    if (!ok)
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

void MainWindow::openDialog()
{
    QString dir = cfg().saveDir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : cfg().saveDir;
    if (Document *d = currentDoc(); d && !d->isUntitled())
        dir = QFileInfo(d->path).absolutePath();
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Open"), dir,
        tr("Text and Markdown (*.txt *.md *.markdown *.log *.ini *.cfg *.conf *.json *.xml *.csv);;All files (*)"));
    if (!files.isEmpty())
        inkApp()->openFiles(files, this);
}

void MainWindow::switchMode(bool toRich)
{
    Document *d = currentDoc();
    if (!d || !inkApp()->ensureLoaded(d, currentPage()))
        return;
    const Document::Mode m = toRich ? Document::Mode::Rich : Document::Mode::Plain;
    if (d->mode == m) {
        updateStatusFile();
        return;
    }
    if (m == Document::Mode::Plain && d->contentText() != d->text()->toPlainText()
        && !dialogs::confirm(this, tr("Switch to plain text"),
                             tr("This note has formatting (headings, bold, lists…). In plain text it will be shown as "
                                "Markdown symbols such as # and **."),
                             tr("Switch to plain text")))
        return;
    if (!d->isUntitled())
        inkApp()->rememberFileMode(d->path, m);
    inkApp()->session()->snapshot(d, d->contentText());
    d->switchMode(m, inkApp()->style());
    if (!d->isUntitled() && Document::pathForMode(d->path, m) != d->path)
        d->setModified(true); // saving renames the file to match the new mode
    inkApp()->session()->touch(d);
    updateStatusFile();
    updateChrome();
}

void MainWindow::setFocusMode(bool on)
{
    m_focusMode = on;
    updateChrome();
}

void MainWindow::setFullscreen(bool on)
{
    if (on) {
        m_wasMaximized = isMaximized();
        showFullScreen();
    } else if (m_wasMaximized) {
        showMaximized();
    } else {
        showNormal();
    }
}

void MainWindow::setOnTop(bool on)
{
    const bool visible = isVisible();
    setWindowFlag(Qt::WindowStaysOnTopHint, on);
    if (visible)
        show();
    winframe::setup(this);
}

void MainWindow::escape()
{
    if (m_palette->isVisible())
        m_palette->hide();
    else if (m_find->isVisible()) {
        m_find->hide();
        Q_EMIT m_find->closed();
    } else if (m_focusMode)
        setFocusMode(false);
    else if (isFullScreen())
        setFullscreen(false);
}

// --- tab drag and drop -----------------------------------------------------------------

void MainWindow::startTabDrag(Document *d)
{
    QPointer<MainWindow> self(this);
    QPixmap pm;
    if (DocPage *page = pageFor(d); page && page->isVisible()) {
        const QPixmap g = page->grab(QRect(0, 0, qMin(page->width(), 900), qMin(page->height(), 600)));
        pm = g.scaledToWidth(qMin(300, g.width()), Qt::SmoothTransformation);
        QPainter p(&pm);
        p.setPen(QPen(theme::current().accent, 2));
        p.drawRect(QRectF(pm.rect()).adjusted(1, 1, -1, -1));
    }
    auto *mime = new QMimeData;
    mime->setData(kTabMime, d->id().toUtf8());
    auto *drag = new QDrag(this);
    drag->setMimeData(mime);
    if (!pm.isNull()) {
        drag->setPixmap(pm);
        drag->setHotSpot(QPoint(pm.width() / 2, 12));
    }
    const Qt::DropAction r = drag->exec(Qt::MoveAction);
    if (!self)
        return;
    if (r == Qt::IgnoreAction) {
        // Dropped outside every Inkling window: the tab becomes a window.
        if (tabCount() > 1)
            inkApp()->detachToNewWindow(d, this, QCursor::pos());
        else if (!inkApp()->isWayland())
            move(QCursor::pos() - QPoint(width() / 2, 20));
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasFormat(kTabMime) || e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void MainWindow::dragMoveEvent(QDragMoveEvent *e)
{
    if (e->mimeData()->hasFormat(kTabMime)) {
        const QPoint p = e->position().toPoint();
        Document *d = inkApp()->docById(QString::fromUtf8(e->mimeData()->data(kTabMime)));
        if (m_header->geometry().contains(p))
            m_tabs->setDropIndex(m_tabs->dropIndexAt(m_tabs->mapFrom(this, p)));
        else if (d && inkApp()->windowOf(d) != this)
            m_tabs->setDropIndex(tabCount()); // anywhere on another window adds it at the end
        else
            m_tabs->setDropIndex(-1);
    }
    e->acceptProposedAction();
}

void MainWindow::dragLeaveEvent(QDragLeaveEvent *)
{
    m_tabs->setDropIndex(-1);
}

void MainWindow::dropEvent(QDropEvent *e)
{
    m_tabs->setDropIndex(-1);
    const QMimeData *m = e->mimeData();
    if (m->hasFormat(kTabMime)) {
        Document *d = inkApp()->docById(QString::fromUtf8(m->data(kTabMime)));
        const QPoint p = e->position().toPoint();
        MainWindow *source = d ? inkApp()->windowOf(d) : nullptr;
        if (d && m_header->geometry().contains(p)) {
            int idx = m_tabs->dropIndexAt(m_tabs->mapFrom(this, p));
            if (source == this) {
                const int from = m_tabs->indexOf(d);
                if (idx > from)
                    --idx;
                m_tabs->moveTab(from, qBound(0, idx, tabCount() - 1));
                setCurrentIndex(m_tabs->indexOf(d));
            } else {
                inkApp()->moveDocument(d, this, idx);
            }
            activateWindow();
        } else if (d && source == this) {
            // Dropped on its own window's text area: tear it off, like browsers.
            if (tabCount() > 1) {
                const QPoint global = mapToGlobal(p);
                QTimer::singleShot(0, inkApp(), [d, source, global] {
                    if (inkApp()->windowOf(d) == source)
                        inkApp()->detachToNewWindow(d, source, global);
                });
            }
        } else if (d && source) {
            inkApp()->moveDocument(d, this, -1);
            activateWindow();
        }
        e->acceptProposedAction();
        return;
    }
    QStringList files;
    for (const QUrl &u : m->urls())
        if (u.isLocalFile())
            files << u.toLocalFile();
    if (!files.isEmpty()) {
        inkApp()->openFiles(files, this);
        e->acceptProposedAction();
    }
}

// --- window frame ------------------------------------------------------------------------

bool MainWindow::nativeEvent(const QByteArray &type, void *message, qintptr *result)
{
    auto hit = [this](const QPoint &local) {
        const QPoint inHeader = m_header->mapFrom(this, local);
        if (!m_header->rect().contains(inHeader))
            return 0;
        return m_header->hitTest(inHeader);
    };
    if (winframe::handle(this, type, message, result, hit, m_header->maxButton()))
        return true;
    return QWidget::nativeEvent(type, message, result);
}

void MainWindow::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (!m_frameReady) {
        m_frameReady = true;
        winframe::setup(this);
    }
}

void MainWindow::paintEvent(QPaintEvent *)
{
    if (isMaximized() || isFullScreen())
        return;
    QPainter p(this);
    p.setPen(theme::current().border);
    p.drawRect(rect().adjusted(0, 0, -1, -1));
}

void MainWindow::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::WindowStateChange) {
        m_header->setMaximized(isMaximized());
        const int m = isMaximized() || isFullScreen() ? 0 : 1;
        layout()->setContentsMargins(m, m, m, m);
        act("view.fullscreen")->setChecked(isFullScreen());
        frame::clearEdgeCursor();
    } else if (e->type() == QEvent::ActivationChange && isActiveWindow()) {
        inkApp()->windowActivated(this);
        inkApp()->checkExternalChanges(this);
    }
    QWidget::changeEvent(e);
}

void MainWindow::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    m_find->reposition();
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    App *app = inkApp();
    frame::clearEdgeCursor();
    if (app->isQuitting()) {
        saveViewStates();
        e->accept();
        return;
    }
    if (app->windows().size() <= 1) {
        // Closing the last window quits; every note stays in the session.
        e->ignore();
        app->quitApp();
        return;
    }
    if (e->spontaneous()) {
        // Closed by the system (Alt+F4, taskbar, logout) rather than by our own
        // close button: never prompt and never drop tabs; hand them to another window.
        MainWindow *other = nullptr;
        for (MainWindow *w : app->windows())
            if (w != this && w->isVisible())
                other = w;
        if (other) {
            for (Document *d : documents())
                other->addDocument(d, -1, false, takeDocument(d));
            e->accept();
            return;
        }
    }
    QList<Document *> dirty;
    for (Document *d : documents())
        if (d->needsSaveConfirmation())
            dirty << d;
    if (!dirty.isEmpty() && cfg().confirmClose) {
        const int choice = dialogs::ask(this, tr("Close window"), tr("This window has %1 note(s) with unsaved changes.").arg(dirty.size()),
                                        tr("Notes you close can be recovered from File ▸ Recently closed."),
                                        {tr("Save all"), tr("Close without saving"), tr("Cancel")}, 1);
        if (choice == 0) {
            for (Document *d : dirty)
                if (!saveDocument(d, false)) {
                    e->ignore();
                    return;
                }
        } else if (choice != 1) {
            e->ignore();
            return;
        }
    }
    for (Document *d : documents()) {
        delete takeDocument(d);
        app->closeDocument(d);
    }
    e->accept();
}

QJsonObject MainWindow::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("geometry"), QString::fromLatin1(saveGeometry().toBase64()));
    o.insert(QStringLiteral("maximized"), isMaximized() || (isFullScreen() && m_wasMaximized));
    o.insert(QStringLiteral("current"), currentIndex());
    QJsonArray tabs;
    for (Document *d : documents())
        tabs.append(d->id());
    o.insert(QStringLiteral("tabs"), tabs);
    return o;
}

void MainWindow::restoreFromJson(const QJsonObject &o)
{
    const QByteArray g = QByteArray::fromBase64(o.value(QStringLiteral("geometry")).toString().toLatin1());
    if (!g.isEmpty())
        restoreGeometry(g);
}
