#include "app.h"
#include "images.h"
#include "actions.h"
#include "docpage.h"
#include "i18n.h"
#include "icons.h"
#include "mainwindow.h"
#include "platform.h"
#include "preferences.h"
#include "session.h"
#include "spell.h"
#include "theme.h"
#include "updates.h"

#include <QAbstractButton>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QThread>
#include "dialogs.h"
#include "framedialog.h"
#include <QMouseEvent>
#include <QSessionManager>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QTextBlock>
#include <QTimer>
#include <QUuid>

#ifdef Q_OS_UNIX
#include <QSocketNotifier>
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

// Fusion with snappier tooltips: Qt waits 700 ms by default.
class QuickTipStyle : public QProxyStyle
{
public:
    using QProxyStyle::QProxyStyle;
    int styleHint(StyleHint hint, const QStyleOption *opt, const QWidget *w, QStyleHintReturn *ret) const override
    {
        if (hint == SH_ToolTip_WakeUpDelay)
            return 250;
        if (hint == SH_ToolTip_FallAsleepDelay)
            return 1500;
        return QProxyStyle::styleHint(hint, opt, w, ret);
    }
};

QString serverName()
{
    QString user = qEnvironmentVariable("USER");
    if (user.isEmpty())
        user = qEnvironmentVariable("USERNAME");
    const QByteArray key = (user + u'|' + Settings::dataDir()).toUtf8();
    return QStringLiteral("inkling-") + QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex().left(16));
}

QString absolutePath(const QString &p)
{
    const QFileInfo fi(p);
    const QString canon = fi.canonicalFilePath();
    return canon.isEmpty() ? fi.absoluteFilePath() : canon;
}

#ifdef Q_OS_UNIX
int g_sigFd[2] = {-1, -1};
void onSignal(int sig)
{
    // SIGTERM and SIGHUP are how the session ends on Wayland, where Qt gets no
    // logout notice; SIGINT is someone pressing Ctrl+C in a terminal.
    const char c = sig == SIGINT ? 0 : 1;
    [[maybe_unused]] const auto n = ::write(g_sigFd[0], &c, 1);
}
#endif

} // namespace

namespace {
// Buttons that show only an icon have no name for screen readers; their
// tooltip ("New tab (Ctrl+N)") gives one ("New tab").
class AccessibleNames : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::ToolTipChange)
            if (auto *b = qobject_cast<QAbstractButton *>(o); b && b->text().isEmpty()
                && (b->accessibleName().isEmpty() || b->property("inklingAutoName").toBool())) {
                QString name = b->toolTip();
                static const QRegularExpression tail(QStringLiteral("\\s*\\([^)]*\\)\\s*$|[.:].*$|\\n.*$"),
                                                     QRegularExpression::DotMatchesEverythingOption);
                name.remove(tail);
                b->setAccessibleName(name.trimmed());
                b->setProperty("inklingAutoName", true);
            }
        return false;
    }
};
} // namespace

App::App(int &argc, char **argv)
    : QApplication(argc, argv)
{
    setApplicationName(QStringLiteral("Inkling"));
    setApplicationDisplayName(QStringLiteral("Inkling"));
    setApplicationVersion(QStringLiteral(INKLING_VERSION));
    // Wayland matches windows to their .desktop file by this id.
    const QString flatpak = qEnvironmentVariable("FLATPAK_ID");
    setDesktopFileName(flatpak.isEmpty() ? QStringLiteral("inkling") : flatpak);
    setQuitOnLastWindowClosed(false);
    m_wayland = platformName().startsWith(u"wayland");
    installEventFilter(new AccessibleNames(this));
}

App::~App()
{
    delete m_server;
    delete m_instanceLock;
}

bool App::start(const QStringList &files, bool newWindowRequested, bool restoring)
{
    if (restoring) {
        QLocalSocket s;
        s.connectToServer(serverName());
        if (s.waitForConnected(200))
            return false; // already running
    } else if (forwardToRunningInstance(files, newWindowRequested)) {
        return false;
    }
#ifdef Q_OS_LINUX
    if (qEnvironmentVariable("FLATPAK_ID") == u"io.github.amariless.Inkling") {
        const QString old = QDir::homePath() + QStringLiteral("/.var/app/dev.inkling.Inkling");
        platform::adoptData(old + QStringLiteral("/config/Inkling"), Settings::configDir());
        platform::adoptData(old + QStringLiteral("/data/Inkling"), Settings::dataDir());
    }
#endif
    // Two copies started at once (several files opened together) must not
    // both run on the same notes: the first takes this lock, the second
    // waits for it to listen and hands its files over.
    QDir().mkpath(Settings::dataDir());
    m_instanceLock = new QLockFile(Settings::dataDir() + QStringLiteral("/instance.lock"));
    m_instanceLock->setStaleLockTime(0); // held for the whole run; a crashed holder is detected by its process
    if (!m_instanceLock->tryLock(0)) {
        if (restoring)
            return false;
        QElapsedTimer waited;
        waited.start();
        bool mine = false;
        while (!mine && waited.elapsed() < 10000) {
            QThread::msleep(100);
            if (forwardToRunningInstance(files, newWindowRequested))
                return false;
            mine = m_instanceLock->tryLock(0);
        }
        if (!mine)
            qWarning("Inkling: another copy holds %s but does not answer; starting anyway",
                     qPrintable(QDir::toNativeSeparators(m_instanceLock->fileName())));
    }

    cfg().load();
    m_applied = cfg();
    i18n::install();
    setStyle(new QuickTipStyle(QStyleFactory::create(QStringLiteral("Fusion"))));
    setWindowIcon(icons::appIcon());
    applyTheme();
    connect(styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
        if (cfg().theme == u"system")
            applyTheme();
    });

    m_session = new Session(this);
    connect(m_session, &Session::storageErrorChanged, this, [this](const QString &error) {
        for (MainWindow *w : std::as_const(m_windows))
            w->showStorageError(error);
    });
    m_updates = new Updates(this);
    connect(m_updates, &Updates::available, this, [this] {
        for (MainWindow *w : std::as_const(m_windows))
            w->updateNotice();
    });
    m_session->setLayoutProvider([this] { return layoutJson(); });

    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
        for (Document *d : std::as_const(m_docs))
            if (d->path == path && d->isLoaded())
                handleExternalChange(d);
        // Editors that save atomically replace the file, which drops the watch.
        QTimer::singleShot(300, this, [this, path] {
            if (QFileInfo::exists(path) && !m_watcher->files().contains(path) && findByPath(path))
                m_watcher->addPath(path);
        });
    });

    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { checkMissingFiles(); });

    Editor::setReservedShortcuts([] {
        QSet<QKeyCombination> keys;
        const QSet<QString> native = {QStringLiteral("edit.undo"), QStringLiteral("edit.redo"), QStringLiteral("edit.cut"),
                                      QStringLiteral("edit.copy"), QStringLiteral("edit.paste"), QStringLiteral("edit.selectAll")};
        for (const ActionDef &d : actions::all())
            if (!native.contains(QLatin1String(d.id)))
                for (const QKeySequence &k : actions::shortcuts(QLatin1String(d.id)))
                    if (k.count() == 1)
                        keys.insert(k[0]);
        return keys;
    }());

    restoreSession();

    MainWindow *target = lastActiveWindow();
    if (!files.isEmpty()) {
        if (!target || newWindowRequested) {
            target = newWindow();
            target->show();
        }
        openFiles(files, target);
    } else if (newWindowRequested && !m_windows.isEmpty()) {
        target = newWindow();
        target->newTab();
        target->show();
    }
    if (m_windows.isEmpty()) {
        MainWindow *w = newWindow();
        w->newTab();
        w->show();
    }
    if (!cfg().firstRunDone && qEnvironmentVariableIsEmpty("INKLING_SKIP_WELCOME"))
        QTimer::singleShot(0, this, [this] { dialogs::firstRun(lastActiveWindow()); });

    startServer();
    installSignalHandlers();
    // Desktop integration, off the startup path.
    QTimer::singleShot(1500, this, [this] {
        platform::startup(cfg().reopenAfterRestart);
        updateJumpList();
        if (!cfg().templateOffered) {
            platform::installTemplate(tr("Markdown document"));
            cfg().templateOffered = true;
            cfg().save();
        }
    });
    // Once shortly after starting and then once a day. Never from the tests
    // or the screenshot runs.
    if (platformName() != u"offscreen" && qEnvironmentVariableIsEmpty("INKLING_SCREENSHOT")) {
        auto *daily = new QTimer(this);
        daily->setInterval(24 * 3600 * 1000);
        connect(daily, &QTimer::timeout, this, [this] {
            if (cfg().checkUpdates)
                m_updates->check(cfg().autoUpdate);
        });
        daily->start();
        QTimer::singleShot(5000, this, [this] {
            if (cfg().checkUpdates)
                m_updates->check(cfg().autoUpdate);
        });
    }
    connect(this, &QGuiApplication::commitDataRequest, this, [this](QSessionManager &sm) {
        // Logging out or shutting down: persist everything, ask nothing, and
        // keep the windows in the session even if the system closes them.
#ifndef Q_OS_WIN
        // Started again by our own autostart entry, the same on X11 and
        // Wayland, rather than by the X11 session manager as well.
        sm.setRestartHint(QSessionManager::RestartNever);
        if (cfg().reopenAfterRestart && !m_windows.isEmpty())
            platform::rememberForNextLogin();
#else
        Q_UNUSED(sm);
#endif
        for (MainWindow *w : std::as_const(m_windows))
            w->saveViewStates();
        m_session->flushNow(true);
        m_session->setFrozen(true);
        m_quitting = true;
        m_sessionEnding = true;
    });
    connect(this, &QCoreApplication::aboutToQuit, this, [this] {
        for (MainWindow *w : std::as_const(m_windows))
            w->saveViewStates();
        m_session->flushNow(true);
        cfg().save();
    });
    connect(this, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
        if (s != Qt::ApplicationActive)
            return;
        if (m_sessionEnding && !m_windows.isEmpty()) {
            // The logout was cancelled: back to normal.
            m_sessionEnding = m_quitting = false;
            m_session->setFrozen(false);
            m_session->metaChanged();
        }
        if (MainWindow *w = lastActiveWindow())
            checkExternalChanges(w);
    });
#ifndef Q_OS_WIN
    installEventFilter(this);
#endif
    images::setFallbackFolder(Settings::dataDir());

    // Work that is not needed to show the first window.
    QTimer::singleShot(400, this, [this] {
        m_session->purgeClosed();
        if (cfg().spellcheck && SpellChecker::compiledIn()) {
            SpellChecker *sc = SpellChecker::instance();
            sc->setExtraSearchPath(Settings::dataDir() + QStringLiteral("/dictionaries"));
            sc->setPersonalDictionaryPath(Settings::dataDir() + QStringLiteral("/personal-dictionary.txt"));
            sc->setLanguages(cfg().spellLanguages.isEmpty() ? sc->defaultLanguages() : cfg().spellLanguages);
        }
    });
    return true;
}

void App::bench()
{
    // `inkling --bench`: report the time until the first window is painted.
    static QElapsedTimer t;
    t.start();
    QTimer::singleShot(0, this, [] {
        fprintf(stderr, "first frame after %lld ms in event loop\n", t.elapsed());
        QCoreApplication::exit(0);
    });
}

QString App::newId() const
{
    return QUuid::createUuid().toString(QUuid::Id128).left(16);
}

// --- single instance ---------------------------------------------------------------------

bool App::forwardToRunningInstance(const QStringList &files, bool newWindowRequested)
{
    QLocalSocket s;
    s.connectToServer(serverName());
    if (!s.waitForConnected(200))
        return false;
    QStringList abs;
    for (const QString &f : files)
        abs << absolutePath(f);
    QJsonObject msg;
    msg.insert(QStringLiteral("files"), QJsonArray::fromStringList(abs));
    msg.insert(QStringLiteral("newWindow"), newWindowRequested);
    msg.insert(QStringLiteral("token"), qEnvironmentVariable("XDG_ACTIVATION_TOKEN"));
    msg.insert(QStringLiteral("startupId"), qEnvironmentVariable("DESKTOP_STARTUP_ID"));
    s.write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
    s.waitForBytesWritten(1000);
    s.disconnectFromServer();
    return true;
}

void App::startServer()
{
    m_server = new QLocalServer;
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(serverName())) {
        QLocalServer::removeServer(serverName());
        m_server->listen(serverName());
    }
    connect(m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *sock = m_server->nextPendingConnection()) {
            auto *buf = new QByteArray;
            connect(sock, &QLocalSocket::readyRead, sock, [sock, buf] { buf->append(sock->readAll()); });
            connect(sock, &QLocalSocket::disconnected, this, [this, sock, buf] {
                buf->append(sock->readAll());
                handleMessage(*buf);
                delete buf;
                sock->deleteLater();
            });
        }
    });
}

void App::handleMessage(const QByteArray &data)
{
    const QJsonObject msg = QJsonDocument::fromJson(data.trimmed()).object();
    QStringList files;
    for (const QJsonValue &v : msg.value(QStringLiteral("files")).toArray())
        files << v.toString();
    const QString token = msg.value(QStringLiteral("token")).toString();
    if (!token.isEmpty())
        qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
    const QString sid = msg.value(QStringLiteral("startupId")).toString();
    if (!sid.isEmpty())
        qputenv("DESKTOP_STARTUP_ID", sid.toUtf8());

    MainWindow *w = lastActiveWindow();
    const bool wantWindow = msg.value(QStringLiteral("newWindow")).toBool() || (files.isEmpty() && cfg().secondLaunchNewWindow);
    if (!w || wantWindow) {
        w = newWindow();
        if (files.isEmpty())
            w->newTab();
    } else if (files.isEmpty()) {
        w->newTab();
    }
    if (!files.isEmpty())
        openFiles(files, w);
    w->show();
    w->raise();
    w->activateWindow();
}

void App::installSignalHandlers()
{
#ifdef Q_OS_UNIX
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, g_sigFd) != 0)
        return;
    auto *sn = new QSocketNotifier(g_sigFd[1], QSocketNotifier::Read, this);
    connect(sn, &QSocketNotifier::activated, this, [this] {
        char c;
        const auto n = ::read(g_sigFd[1], &c, 1);
        if (n == 1 && c == 1 && cfg().reopenAfterRestart && !m_windows.isEmpty())
            platform::rememberForNextLogin();
        quitApp();
    });
    struct sigaction sa = {};
    sa.sa_handler = onSignal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
#endif
}

// --- windows -----------------------------------------------------------------------------

MainWindow *App::newWindow()
{
    auto *w = new MainWindow;
    m_windows.append(w);
    connect(w, &QObject::destroyed, this, [this, w] {
        m_windows.removeAll(w);
        if (m_session && !m_quitting)
            m_session->metaChanged();
    });
    if (!m_lastActive)
        m_lastActive = w;
    return w;
}

MainWindow *App::lastActiveWindow() const
{
    if (m_lastActive && m_lastActive->isVisible())
        return m_lastActive;
    for (MainWindow *w : m_windows)
        if (w->isVisible())
            return w;
    return m_windows.isEmpty() ? nullptr : m_windows.last();
}

void App::windowActivated(MainWindow *w)
{
    m_lastActive = w;
}

void App::scheduleEmptyWindowClose(MainWindow *w)
{
    w->hide();
    QTimer::singleShot(50, w, [w] {
        if (w->tabCount() == 0)
            w->close();
    });
}

MainWindow *App::windowOf(const Document *d) const
{
    for (MainWindow *w : m_windows)
        if (w->pageFor(d))
            return w;
    return nullptr;
}

DocPage *App::pageOf(const Document *d) const
{
    for (MainWindow *w : m_windows)
        if (DocPage *p = w->pageFor(d))
            return p;
    return nullptr;
}

// --- documents ---------------------------------------------------------------------------

void App::registerDocument(Document *d)
{
    m_docs.insert(d->id(), d);
    connect(d, &Document::contentChanged, this, [this, d] { m_session->touch(d); });
    connect(d, &Document::modifiedChanged, this, [this, d] { m_session->touch(d); });
    connect(d, &Document::titleChanged, m_session, &Session::metaChanged);
    connect(d, &Document::metaChanged, m_session, &Session::metaChanged);
}

Document *App::createDocument(Document::Mode mode)
{
    auto *d = new Document(newId(), this);
    d->mode = mode;
    const QString &enc = cfg().defaultEncoding;
    d->enc = enc.startsWith(u"UTF-16") ? Document::Enc::Utf16LE : Document::Enc::Utf8;
    d->bom = enc.contains(u"BOM") || enc.startsWith(u"UTF-16");
    d->eol = Document::defaultEol();
    d->setContent(QString(), mode, style(), false);
    d->lastSnapshotMs = QDateTime::currentMSecsSinceEpoch();
    registerDocument(d);
    return d;
}

Document *App::docById(const QString &id) const
{
    return m_docs.value(id);
}

Document *App::findByPath(const QString &path) const
{
    if (path.isEmpty())
        return nullptr;
    for (Document *d : m_docs)
        if (!d->path.isEmpty() && (d->path == path || absolutePath(d->path) == path))
            return d;
    return nullptr;
}

void App::openFiles(const QStringList &paths, MainWindow *target)
{
    if (!target)
        target = lastActiveWindow();
    if (!target) {
        target = newWindow();
    }
    bool first = true;
    for (const QString &raw : paths) {
        const QString path = absolutePath(raw);
        if (QFileInfo(path).isDir())
            continue;
        if (Document *existing = findByPath(path)) {
            if (MainWindow *w = windowOf(existing))
                w->activateDocument(existing);
            continue;
        }
        auto *d = new Document(newId(), this);
        d->path = path;
        d->mode = Document::modeForPath(path, QFileInfo(path).size());
        registerDocument(d);
        // Opening into a blank, untouched tab replaces it, like a notepad should.
        Document *replace = first && target->currentIsPristine() ? target->currentDoc() : nullptr;
        const int index = replace ? target->currentIndex() : -1;
        target->addDocument(d, index < 0 ? -1 : index + 1, true);
        if (replace) {
            delete target->takeDocument(replace);
            closeDocument(replace, false);
        }
        addRecent(path);
        first = false;
    }
    target->show();
    target->raise();
    target->activateWindow();
}

bool App::ensureLoaded(Document *d, DocPage *page)
{
    if (d->isLoaded())
        return true;
    const md::Style st = style();
    QString err;
    if (m_session->hasContent(d->id()) && (d->isUntitled() || d->restoredModified)) {
        d->setContent(m_session->readContent(d->id()), d->mode, st, !d->isUntitled() && d->restoredModified);
        if (!d->isUntitled() && d->diskChangedSinceStamp() && page) {
            QPointer<Document> doc(d);
            page->showBanner(tr("“%1” was changed by another program while you had unsaved changes here.").arg(d->fileName()),
                             {{tr("Load the disk version"), [this, doc] { if (doc) reloadFromDisk(doc, false, nullptr); }},
                              {tr("Keep my version"), [doc] { if (doc) doc->refreshDiskStamp(); }}});
        }
    } else if (!d->isUntitled()) {
        if (!QFileInfo::exists(d->path)) {
            d->setContent(QString(), d->mode, st, false);
            if (page)
                page->showBanner(tr("“%1” no longer exists. You can save this tab again with Save as.").arg(QDir::toNativeSeparators(d->path)), {});
        } else if (!d->loadFile(st, &err)) {
            if (err == u"binary") {
                const bool open = dialogs::confirm(page ? page->window() : nullptr, tr("Open file"),
                    tr("“%1” looks like a binary file. Open it anyway?").arg(d->fileName()), tr("Open"));
                if (!open || !d->loadFile(st, &err, true))
                    d->setContent(QString(), Document::Mode::Plain, st, false);
            } else {
                d->setContent(QString(), d->mode, st, false);
                if (page)
                    page->showBanner(tr("Could not open “%1”: %2").arg(d->fileName(), err), {});
            }
        }
        watch(d);
    } else {
        d->setContent(QString(), d->mode, st, false);
    }
    d->snapshotSerial = d->serial;
    d->lastSnapshotMs = QDateTime::currentMSecsSinceEpoch();
    return d->isLoaded();
}

void App::closeDocument(Document *d, bool remember)
{
    unwatch(d);
    m_docs.remove(d->id());
    if (remember)
        m_session->pushClosed(d);
    else
        m_session->forget(d->id(), false);
    d->deleteLater();
    Q_EMIT closedTabsChanged();
}

void App::moveDocument(Document *d, MainWindow *to, int index)
{
    MainWindow *from = windowOf(d);
    if (!from || from == to)
        return;
    DocPage *page = from->takeDocument(d);
    to->addDocument(d, index, true, page);
    to->show();
    to->raise();
    to->activateWindow();
    if (from->tabCount() == 0)
        scheduleEmptyWindowClose(from);
}

void App::detachToNewWindow(Document *d, MainWindow *from, const QPoint &globalPos)
{
    MainWindow *w = newWindow();
    w->resize(from->size());
    DocPage *page = from->takeDocument(d);
    w->addDocument(d, -1, true, page);
    if (!m_wayland)
        w->move(globalPos - QPoint(w->width() / 2, 18));
    w->show();
    w->raise();
    w->activateWindow();
    if (from->tabCount() == 0)
        scheduleEmptyWindowClose(from);
}

void App::reopenClosed(MainWindow *w, int index)
{
    Session::Closed c;
    QString content;
    if (!m_session->takeClosed(index, &c, &content))
        return;
    if (!c.path.isEmpty()) {
        if (Document *existing = findByPath(c.path)) {
            if (MainWindow *ew = windowOf(existing))
                ew->activateDocument(existing);
            return;
        }
    }
    auto *d = new Document(m_docs.contains(c.id) ? newId() : c.id, this);
    d->path = c.path;
    d->mode = c.mode == u"plain" ? Document::Mode::Plain : Document::Mode::Rich;
    d->enc = Document::Enc(c.enc);
    d->bom = c.bom;
    d->eol = Document::Eol(c.eol);
    d->cursorPos = d->anchorPos = c.cursor;
    if (c.hasContent && (d->isUntitled() || c.modified || !QFileInfo::exists(c.path))) {
        d->setContent(content, d->mode, style(), !d->isUntitled());
        if (!d->isUntitled())
            d->refreshDiskStamp();
        watch(d);
    }
    d->lastSnapshotMs = QDateTime::currentMSecsSinceEpoch();
    registerDocument(d);
    if (!w)
        w = lastActiveWindow();
    w->addDocument(d, w->currentIndex() + 1, true);
    m_session->touch(d);
    Q_EMIT closedTabsChanged();
}

void App::clearClosedTabs()
{
    while (!m_session->closed().isEmpty()) {
        Session::Closed c;
        QString content;
        m_session->takeClosed(0, &c, &content);
        m_session->forget(c.id, false);
    }
    Q_EMIT closedTabsChanged();
}

void App::reloadFromDisk(Document *d, bool askIfModified, QWidget *parent)
{
    if (d->isUntitled() || !d->isLoaded())
        return;
    if (askIfModified && d->isModified()
        && !dialogs::confirm(parent, tr("Reload"), tr("Discard your changes to “%1” and reload it from disk?").arg(d->fileName()), tr("Reload")))
        return;
    if (d->serial != d->snapshotSerial || d->isModified())
        m_session->snapshot(d, d->contentText());
    QString err;
    if (!d->loadFile(style(), &err, true)) {
        dialogs::message(parent, tr("Reload"), tr("Could not read “%1”: %2").arg(d->fileName(), err));
        return;
    }
    m_session->touch(d);
}

void App::watch(Document *d)
{
    if (!cfg().watchFiles || d->isUntitled() || !QFileInfo::exists(d->path))
        return;
    if (!m_watcher->files().contains(d->path))
        m_watcher->addPath(d->path);
}

void App::unwatch(Document *d)
{
    if (d->path.isEmpty())
        return;
    for (Document *o : std::as_const(m_docs))
        if (o != d && o->path == d->path)
            return;
    m_watcher->removePath(d->path);
}

void App::checkExternalChanges(MainWindow *w)
{
    if (!cfg().watchFiles)
        return;
    checkMissingFiles();
    for (Document *d : w->documents())
        if (d->isLoaded() && d->diskChangedSinceStamp())
            handleExternalChange(d);
}

void App::checkMissingFiles()
{
    const QSet<QString> ids = m_missing;
    for (const QString &id : ids) {
        Document *d = m_docs.value(id);
        if (!d || d->isUntitled()) {
            m_missing.remove(id);
            continue;
        }
        if (!QFileInfo::exists(d->path) || !d->isLoaded())
            continue;
        m_missing.remove(id);
        QFile f(d->path);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QByteArray raw = f.readAll();
        Document::Enc enc;
        bool bom;
        QString text = Document::decode(raw, &enc, &bom);
        text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        text.replace(u'\r', u'\n');
        DocPage *page = pageOf(d);
        if (text == d->contentText()) {
            // The same file is back (moved back, restored from the trash...).
            d->refreshDiskStamp();
            d->setModified(false);
            watch(d);
            if (page)
                page->hideBanner();
            continue;
        }
        // Something else now lives at that path: open it on its own and keep
        // this tab as an unsaved note so nothing is overwritten by accident.
        const QString path = d->path;
        d->path.clear();
        d->customTitle = QFileInfo(path).fileName();
        d->diskSize = -1;
        Q_EMIT d->titleChanged();
        Q_EMIT d->metaChanged();
        if (page)
            page->showBanner(tr("A different “%1” appeared where the original was. It is open in a new tab; this tab keeps "
                                "your text as a note: save it again or close it.").arg(QFileInfo(path).fileName()), {});
        openFiles({path}, windowOf(d));
    }
}

void App::handleExternalChange(Document *d)
{
    if (m_missing.contains(d->id())) {
        checkMissingFiles();
        return;
    }
    if (!d->diskChangedSinceStamp() || m_reloading.contains(d->id()))
        return;
    DocPage *page = pageOf(d);
    QPointer<Document> doc(d);
    if (!QFileInfo::exists(d->path)) {
        d->refreshDiskStamp();
        d->setModified(true);
        // Watch the folder so we notice if the file comes back.
        m_missing.insert(d->id());
        const QString dir = QFileInfo(d->path).absolutePath();
        if (QFileInfo::exists(dir) && !m_watcher->directories().contains(dir))
            m_watcher->addPath(dir);
        if (page)
            page->showBanner(tr("“%1” was deleted or moved. Your text is still here; save it to keep it.").arg(d->fileName()), {});
        return;
    }
    if (!d->isModified() && cfg().autoReload) {
        m_reloading.insert(d->id());
        reloadFromDisk(d, false, nullptr);
        m_reloading.remove(d->id());
        return;
    }
    d->refreshDiskStamp(); // ask only once per change
    if (page)
        page->showBanner(tr("“%1” was changed by another program.").arg(d->fileName()),
                         {{tr("Reload"), [this, doc] { if (doc) reloadFromDisk(doc, false, nullptr); }},
                          {tr("Keep my version"), [] {}}});
}

// --- session -----------------------------------------------------------------------------

QJsonObject App::layoutJson() const
{
    QJsonObject root;
    QJsonArray wins;
    QJsonObject docs;
    int active = 0;
    for (MainWindow *w : m_windows) {
        if (w->tabCount() == 0)
            continue;
        if (w == m_lastActive)
            active = int(wins.size());
        w->saveViewStates();
        wins.append(w->toJson());
        for (Document *d : w->documents())
            docs.insert(d->id(), Session::docMeta(d, false));
    }
    root.insert(QStringLiteral("windows"), wins);
    root.insert(QStringLiteral("docs"), docs);
    root.insert(QStringLiteral("active"), active);
    return root;
}

void App::restoreSession()
{
    const QJsonObject root = m_session->load();
    const QJsonObject docs = root.value(QStringLiteral("docs")).toObject();
    const QJsonArray wins = root.value(QStringLiteral("windows")).toArray();

    if (!cfg().restoreSession) {
        // Not restoring: keep the previous notes reachable from "Recently closed".
        for (auto it = docs.begin(); it != docs.end(); ++it) {
            Document d(it.key(), nullptr);
            Session::applyMeta(&d, it.value().toObject());
            m_session->pushClosed(&d);
        }
        return;
    }

    const int active = root.value(QStringLiteral("active")).toInt();
    MainWindow *activeWin = nullptr;
    for (int wi = 0; wi < wins.size(); ++wi) {
        const QJsonObject wo = wins[wi].toObject();
        MainWindow *w = nullptr;
        for (const QJsonValue &v : wo.value(QStringLiteral("tabs")).toArray()) {
            const QString id = v.toString();
            if (!docs.contains(id) || m_docs.contains(id))
                continue;
            auto *d = new Document(id, this);
            Session::applyMeta(d, docs.value(id).toObject());
            registerDocument(d);
            if (!w) {
                w = newWindow();
                w->restoreFromJson(wo);
            }
            w->addDocument(d, -1, false);
        }
        if (!w)
            continue;
        w->setCurrentIndex(wo.value(QStringLiteral("current")).toInt());
        if (wo.value(QStringLiteral("maximized")).toBool())
            w->showMaximized();
        else
            w->show();
        if (wi == active)
            activeWin = w;
    }

    // Text that reached the disk but not the session index (e.g. power cut
    // right after creating a tab) comes back as recovered tabs.
    const QStringList orphans = m_session->orphanIds(root);
    if (!orphans.isEmpty()) {
        MainWindow *w = activeWin ? activeWin : (m_windows.isEmpty() ? nullptr : m_windows.first());
        if (!w) {
            w = newWindow();
            w->show();
        }
        for (const QString &id : orphans) {
            auto *d = new Document(id, this);
            d->contentHint = true;
            d->setContent(m_session->readContent(id), Document::Mode::Rich, style(), false);
            registerDocument(d);
            w->addDocument(d, -1, false);
            m_session->touch(d);
        }
    }
    if (activeWin) {
        m_lastActive = activeWin;
        activeWin->raise();
        activeWin->activateWindow();
    }
}

// --- settings ----------------------------------------------------------------------------

QString App::defaultEditorFamily() const
{
#ifdef Q_OS_WIN
    return QStringLiteral("Segoe UI");
#else
    return QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
#endif
}

QString App::defaultMonoFamily() const
{
#ifdef Q_OS_WIN
    return QStringLiteral("Cascadia Mono");
#else
    return QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
#endif
}

md::Style App::style() const
{
    md::Style s;
    s.lineHeight = cfg().lineHeight;
    QStringList mono;
    mono << (cfg().codeFontFamily.isEmpty() ? defaultMonoFamily() : cfg().codeFontFamily);
    for (const char *f : {"JetBrains Mono", "Cascadia Mono", "Consolas", "DejaVu Sans Mono", "Liberation Mono", "Noto Sans Mono", "monospace"})
        if (!mono.contains(QLatin1String(f)))
            mono << QLatin1String(f);
    s.monoFamilies = mono;
    return s;
}

EditorConfig App::editorConfig() const
{
    const Settings &s = cfg();
    const Theme &t = theme::current();
    EditorConfig c;
    c.font = QFont(s.fontFamily.isEmpty() ? defaultEditorFamily() : s.fontFamily);
    c.font.setPointSizeF(s.fontSize);
    c.font.setStyleHint(QFont::SansSerif);
    c.style = style();
    c.tabWidth = s.tabWidth;
    c.useSpaces = s.useSpaces;
    c.wordWrap = s.wordWrap;
    c.lineNumbers = s.lineNumbers;
    c.highlightLine = s.highlightLine;
    c.focusDim = s.focusDim == u"sentence" ? 1 : s.focusDim == u"paragraph" ? 2 : 0;
    c.typewriter = s.typewriter;
    c.maxWidth = s.limitWidth ? s.maxWidth : 0;
    c.cursorWidth = s.cursorWidth;
    c.autoFormat = s.autoFormat;
    c.autoLinks = s.autoLinks;
    c.smartLists = s.smartLists;
    c.spellcheck = s.spellcheck && SpellChecker::compiledIn();
    c.spellLimit = qMin<qint64>(qint64(s.largeFileMB) * 1024 * 1024, 768 * 1024);
    c.currentLine = t.currentLine();
    QColor bar = t.accent;
    bar.setAlphaF(0.55);
    c.quoteBar = bar;
    c.codeBackground = theme::mix(t.editor, t.text, t.dark ? 0.07 : 0.04);
    c.codeBorder = theme::mix(t.editor, t.text, t.dark ? 0.13 : 0.1);
    c.inlineCode = theme::mix(t.editor, t.text, t.dark ? 0.12 : 0.075);
    c.text = t.text;
    c.muted = t.muted;
    c.syntax = syntax::palette(t.dark);
    c.scrollHandle = t.text;
    c.placeholder = tr("Start writing…");
    c.linkHint = tr("Ctrl+click to open");
    return c;
}

void App::applyTheme()
{
    const bool dark = styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    theme::apply(theme::resolve(cfg().theme, cfg().themeLight, cfg().themeDark, cfg().accent, dark), cfg().uiFontSize);
    icons::clearCache();
    for (MainWindow *w : std::as_const(m_windows))
        w->themeChanged();
}

void App::applyLineHeight()
{
    for (Document *d : std::as_const(m_docs)) {
        if (!d->isLoaded() || d->mode != Document::Mode::Rich)
            continue;
        QTextDocument *td = d->text();
        const bool mod = td->isModified();
        td->setUndoRedoEnabled(false);
        QTextCursor c(td);
        for (QTextBlock b = td->firstBlock(); b.isValid(); b = b.next()) {
            QTextBlockFormat f = b.blockFormat();
            if (f.boolProperty(md::CodeBlockProp))
                continue;
            f.setLineHeight(md::lineHeightFor(b, cfg().lineHeight), QTextBlockFormat::ProportionalHeight);
            c.setPosition(b.position());
            c.setBlockFormat(f);
        }
        td->setUndoRedoEnabled(true);
        td->setModified(mod);
    }
}

void App::applySettings()
{
    const Settings old = m_applied;
    const Settings &s = cfg();
    s.save();
    m_applied = s;

    if (old.language != s.language)
        retranslate();
    if (old.reopenAfterRestart != s.reopenAfterRestart)
        platform::startup(s.reopenAfterRestart);
    if (old.theme != s.theme || old.themeLight != s.themeLight || old.themeDark != s.themeDark || old.accent != s.accent
        || old.uiFontSize != s.uiFontSize)
        applyTheme();
    if (old.lineHeight != s.lineHeight)
        applyLineHeight();
    if (SpellChecker::compiledIn() && s.spellcheck
        && (old.spellLanguages != s.spellLanguages || !old.spellcheck || SpellChecker::instance()->languages().isEmpty())) {
        SpellChecker *sc = SpellChecker::instance();
        sc->setLanguages(s.spellLanguages.isEmpty() ? sc->defaultLanguages() : s.spellLanguages);
    }
    if (old.shortcuts != s.shortcuts) {
        QSet<QKeyCombination> keys;
        for (const ActionDef &d : actions::all()) {
            const QString id = QLatin1String(d.id);
            if (id == u"edit.undo" || id == u"edit.redo" || id == u"edit.cut" || id == u"edit.copy" || id == u"edit.paste" || id == u"edit.selectAll")
                continue;
            for (const QKeySequence &k : actions::shortcuts(id))
                if (k.count() == 1)
                    keys.insert(k[0]);
        }
        Editor::setReservedShortcuts(keys);
    }
    if (old.watchFiles != s.watchFiles) {
        if (!m_watcher->files().isEmpty())
            m_watcher->removePaths(m_watcher->files());
        if (s.watchFiles)
            for (Document *d : std::as_const(m_docs))
                if (d->isLoaded())
                    watch(d);
    }
    for (MainWindow *w : std::as_const(m_windows))
        w->applySettings();
}

void App::retranslate()
{
    i18n::install();
    updateJumpList();
    for (MainWindow *w : std::as_const(m_windows))
        w->retranslate();
    if (m_prefs) {
        // Rebuilt in the new language on the page it was showing. Deferred:
        // the change comes from one of its own controls.
        const QPointer<PreferencesDialog> old = m_prefs;
        m_prefs = nullptr;
        QTimer::singleShot(0, this, [this, old] {
            if (!old)
                return;
            QWidget *parent = old->parentWidget();
            const int page = old->currentPage();
            old->close();
            showPreferences(parent, page);
        });
    }
}

void App::showPreferences(QWidget *parent, int page)
{
    if (!m_prefs) {
        m_prefs = new PreferencesDialog(parent);
        m_prefs->setAttribute(Qt::WA_DeleteOnClose);
    }
    m_prefs->showPage(page);
    m_prefs->show();
    m_prefs->raise();
    m_prefs->activateWindow();
}

void App::rememberFileMode(const QString &path, Document::Mode mode)
{
    // A .txt switched to Markdown (or the reverse) must reopen the same way.
    cfg().setFileMode(path, mode == Document::Mode::Rich ? QStringLiteral("rich") : QStringLiteral("plain"));
    cfg().save();
}

void App::addRecent(const QString &path)
{
    cfg().addRecent(path);
    cfg().save();
    platform::addRecentDocument(path);
    updateJumpList();
}

void App::updateJumpList()
{
    platform::updateJumpList(cfg().recentFiles, {tr("Recent files"), tr("New window")});
}

// --- lifecycle -----------------------------------------------------------------------------

void App::quitApp()
{
    if (m_quitting && m_windows.isEmpty()) {
        quit();
        return;
    }
    m_quitting = true;
    for (MainWindow *w : std::as_const(m_windows))
        w->saveViewStates();
    // Gone from the screen and the taskbar at once; saving happens after.
    for (MainWindow *w : std::as_const(m_windows))
        w->hide();
    processEvents(QEventLoop::ExcludeUserInputEvents);
    m_session->flushNow(true);
    m_session->setFrozen(true);
    cfg().save();
    const QList<MainWindow *> wins = m_windows;
    for (MainWindow *w : wins)
        w->close();
    quit();
}

bool App::eventFilter(QObject *o, QEvent *e)
{
    // Resize handles for the frameless windows (Linux; Windows uses hit testing).
    const QEvent::Type t = e->type();
    if ((t == QEvent::MouseMove || t == QEvent::MouseButtonPress) && o->isWidgetType()) {
        auto *w = static_cast<QWidget *>(o);
        QWidget *top = w->window();
        if (top->property("inklingResizable").toBool())
            return frame::handleEdge(top, w, static_cast<QMouseEvent *>(e));
    }
    return QApplication::eventFilter(o, e);
}
