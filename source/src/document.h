// One open note: its text, the file it belongs to (if any) and the metadata
// the session needs to bring it back exactly as it was.
#pragma once

#include "mdcodec.h"

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QTextDocument>

class Document : public QObject
{
    Q_OBJECT
public:
    enum class Mode { Rich, Plain };
    enum class Eol { LF, CRLF, CR };
    enum class Enc { Utf8, Utf16LE, Utf16BE, Latin1, System };

    Document(const QString &id, QObject *parent);

    const QString &id() const { return m_id; }

    // --- metadata (persisted in the session) ---
    QString path;
    QString customTitle;
    QString autoTitle;
    bool pinned = false;
    Mode mode = Mode::Rich;
    Enc enc = Enc::Utf8;
    bool bom = false;
    Eol eol = Eol::LF;
    int cursorPos = 0;
    int anchorPos = 0;
    int scrollPos = 0;
    int zoom = 100;
    bool restoredModified = false;   // modified state of a not-yet-loaded document
    bool contentHint = false;        // whether a not-yet-loaded document has text
    int wordsAtStart = -1;           // words when first shown since Inkling started
    QDateTime diskMtime;
    qint64 diskSize = -1;

    // --- change tracking for the session writer ---
    quint64 serial = 1;
    quint64 sessionSerial = 0;
    quint64 snapshotSerial = 0;
    qint64 lastSnapshotMs = 0;

    QTextDocument *text() const { return m_doc; }
    bool isLoaded() const { return m_doc; }
    bool isUntitled() const { return path.isEmpty(); }
    bool isModified() const;
    bool isEmpty() const;
    bool needsSaveConfirmation() const { return isUntitled() ? !isEmpty() : isModified(); }
    QString displayName() const;
    QString fileName() const;
    QString suggestedFileName() const;

    // --- content ---
    void setContent(const QString &text, Mode m, const md::Style &st, bool modified);
    bool loadFile(const md::Style &st, QString *error, bool allowBinary = false);
    QString contentText() const;
    bool saveToFile(const QString &target, QString *error);
    void switchMode(Mode m, const md::Style &st);
    void setModified(bool m);
    void refreshDiskStamp();
    bool diskChangedSinceStamp() const;

    static QString decode(const QByteArray &raw, Enc *enc, bool *bom);
    static QByteArray encode(const QString &text, Enc enc, bool bom);
    // False when some character would be lost (turned into "?") in this encoding.
    static bool canEncode(const QString &text, Enc enc);
    static Eol detectEol(const QByteArray &raw, Eol fallback);
    static Eol defaultEol();
    // The same path with the extension that matches the mode: notes.txt in
    // Markdown becomes notes.md and the reverse. Other extensions stay.
    static QString pathForMode(const QString &path, Mode mode);
    static Mode modeForPath(const QString &path, qint64 size);
    static QString encName(Enc e, bool bom);
    static QString eolName(Eol e);
    static bool looksBinary(const QByteArray &raw);

Q_SIGNALS:
    void contentChanged();
    void modifiedChanged(bool modified);
    void titleChanged();
    void documentReplaced(QTextDocument *old);
    void metaChanged();

private:
    QTextDocument *makeDoc(Mode m);
    void install(QTextDocument *d);
    void updateAutoTitle();

    QString m_id;
    QTextDocument *m_doc = nullptr;
    int m_lastUndoSteps = -1;
};
