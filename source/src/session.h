// Crash-proof persistence. Every note is written to the session folder a few
// hundred milliseconds after the last keystroke, atomically and off the UI
// thread, so closing the app or losing power never loses text.
#pragma once

#include <QHash>
#include <QSet>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

class Document;

class AsyncWriter
{
public:
    AsyncWriter();
    ~AsyncWriter();
    void write(const QString &path, QByteArray data);
    void remove(const QString &path);
    void removeTree(const QString &dir);
    void prune(const QString &dir, int keep);
    void flush();
    // Called from the writer thread after every file written or removed:
    // the path, whether it worked and the error.
    using ResultHandler = std::function<void(const QString &, bool, const QString &)>;
    void setResultHandler(ResultHandler f);

private:
    struct Job {
        enum Kind { Write, Remove, RemoveTree, Prune } kind;
        QString path;
        QByteArray data;
        int keep = 0;
    };
    void run();
    void push(Job j);

    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::condition_variable m_idle;
    std::deque<Job> m_queue;
    bool m_stop = false;
    bool m_busy = false;
    ResultHandler m_onResult;
    std::thread m_thread;
};

class Session : public QObject
{
    Q_OBJECT
public:
    struct Closed {
        QString id;
        QString title;
        QString path;
        QString mode;
        int enc = 0;
        bool bom = false;
        int eol = 0;
        bool modified = false;
        bool hasContent = false;
        qint64 closedAt = 0;
        int cursor = 0;
    };
    struct Snapshot {
        qint64 ms;
        QString file;
        qint64 size;
    };

    explicit Session(QObject *parent);
    ~Session() override;

    void setLayoutProvider(std::function<QJsonObject()> f) { m_layout = std::move(f); }
    QJsonObject load();
    QStringList orphanIds(const QJsonObject &root) const;
    QString contentPath(const QString &id) const;
    bool hasContent(const QString &id) const;
    QString readContent(const QString &id) const;

    void touch(Document *d);
    void metaChanged();
    void flushNow(bool wait);
    void forget(const QString &id, bool keepHistory);

    void pushClosed(Document *d);
    QList<Closed> closed() const { return m_closed; }
    bool takeClosed(int index, Closed *out, QString *content);
    void purgeClosed();

    void snapshot(Document *d, const QString &text);
    QList<Snapshot> history(const QString &id) const;
    QString readSnapshot(const QString &id, const Snapshot &s) const;

    static QJsonObject docMeta(const Document *d, bool storedContent);
    static void applyMeta(Document *d, const QJsonObject &o);

    QString root() const { return m_root; }
    // Once the final save on exit is done, nothing may overwrite the index
    // with a half-closed layout.
    void setFrozen(bool f) { m_frozen = f; }
    // Empty when the last write worked.
    QString storageError() const { return m_storageError; }

Q_SIGNALS:
    // The notes can (no longer) be written to disk: full disk, no permission…
    void storageErrorChanged(const QString &error);

private:
    void flushDocs();
    void writeMeta();
    void writeClosed();
    int delayFor(const Document *d) const;

    QString m_root;
    AsyncWriter m_writer;
    QTimer m_docTimer;
    QTimer m_metaTimer;
    qint64 m_firstPending = 0;
    QHash<Document *, QPointer<Document>> m_pending;
    QHash<QString, bool> m_stored;
    QList<Closed> m_closed;
    std::function<QJsonObject()> m_layout;
    bool m_frozen = false;
    QString m_storageError;
    QSet<QString> m_failing; // session files whose last write failed
    QHash<QString, QPointer<Document>> m_written; // content file -> its note
    QTimer m_retryTimer;
};
