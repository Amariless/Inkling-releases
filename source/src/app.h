// Application controller: owns every document and window, the session and
// the single-instance server. All windows live in one process so tabs can be
// dragged between them.
#pragma once

#include "document.h"
#include "editor.h"
#include "settings.h"

#include <QApplication>
#include <QHash>
#include <QPointer>
#include <QSet>

class DocPage;
class MainWindow;
class PreferencesDialog;
class QFileSystemWatcher;
class QLocalServer;
class QLockFile;
class Updates;
class Session;

class App : public QApplication
{
    Q_OBJECT
public:
    App(int &argc, char **argv);
    ~App() override;

    // Returns false when another instance took over the request.
    // restoring: started by the system after a restart; quietly does
    // nothing when Inkling is already running.
    bool start(const QStringList &files, bool newWindow, bool restoring = false);
    void bench();

    // --- windows ---
    MainWindow *newWindow();
    MainWindow *lastActiveWindow() const;
    QList<MainWindow *> windows() const { return m_windows; }
    void windowActivated(MainWindow *w);
    void scheduleEmptyWindowClose(MainWindow *w);

    // --- documents ---
    Document *createDocument(Document::Mode mode);
    Document *docById(const QString &id) const;
    Document *findByPath(const QString &path) const;
    void openFiles(const QStringList &paths, MainWindow *target);
    bool ensureLoaded(Document *d, DocPage *page);
    void closeDocument(Document *d, bool remember = true);
    void moveDocument(Document *d, MainWindow *to, int index);
    void detachToNewWindow(Document *d, MainWindow *from, const QPoint &globalPos);
    void reopenClosed(MainWindow *w, int index = 0);
    void clearClosedTabs();
    void reloadFromDisk(Document *d, bool askIfModified, QWidget *parent);
    void watch(Document *d);
    void unwatch(Document *d);
    void checkExternalChanges(MainWindow *w);
    Session *session() const { return m_session; }
    Updates *updates() const { return m_updates; }
    MainWindow *windowOf(const Document *d) const;
    DocPage *pageOf(const Document *d) const;

    // --- settings ---
    EditorConfig editorConfig() const;
    md::Style style() const;
    void applySettings();
    void applyTheme();
    QString defaultEditorFamily() const;
    QString defaultMonoFamily() const;
    void showPreferences(QWidget *parent, int page = 0);
    void retranslate();
    void addRecent(const QString &path);
    void updateJumpList();
    void rememberFileMode(const QString &path, Document::Mode mode);

    // --- lifecycle ---
    void quitApp();
    bool isQuitting() const { return m_quitting; }
    bool isWayland() const { return m_wayland; }

Q_SIGNALS:
    void closedTabsChanged();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void registerDocument(Document *d);
    void restoreSession();
    QJsonObject layoutJson() const;
    bool forwardToRunningInstance(const QStringList &files, bool newWindow);
    void startServer();
    void handleMessage(const QByteArray &data);
    void handleExternalChange(Document *d);
    void checkMissingFiles();
    void installSignalHandlers();
    void applyLineHeight();
    QString newId() const;

    Session *m_session = nullptr;
    QList<MainWindow *> m_windows;
    QPointer<MainWindow> m_lastActive;
    QHash<QString, Document *> m_docs;
    QFileSystemWatcher *m_watcher = nullptr;
    QLocalServer *m_server = nullptr;
    QLockFile *m_instanceLock = nullptr;   // held while this is the running instance
    Updates *m_updates = nullptr;
    QPointer<PreferencesDialog> m_prefs;
    Settings m_applied;
    bool m_quitting = false;
    bool m_sessionEnding = false;
    bool m_wayland = false;
    QSet<QString> m_reloading;
    QSet<QString> m_missing;   // documents whose file disappeared
};

inline App *inkApp() { return static_cast<App *>(QCoreApplication::instance()); }
