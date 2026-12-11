#include "document.h"
#include "images.h"
#include "settings.h"

#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QPlainTextDocumentLayout>
#include <QSaveFile>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QAbstractTextDocumentLayout>
#include <QTextBlock>

Document::Document(const QString &id, QObject *parent)
    : QObject(parent)
    , m_id(id)
{
}

bool Document::isModified() const
{
    return m_doc ? m_doc->isModified() : restoredModified;
}

bool Document::isEmpty() const
{
    return m_doc ? m_doc->isEmpty() : !contentHint;
}

QString Document::fileName() const
{
    return QFileInfo(path).fileName();
}

QString Document::displayName() const
{
    if (!customTitle.isEmpty())
        return customTitle;
    if (!path.isEmpty())
        return fileName();
    if (!autoTitle.isEmpty())
        return autoTitle;
    return QCoreApplication::translate("Inkling", "Untitled");
}

QString Document::suggestedFileName() const
{
    QString base = customTitle;
    if (base.isEmpty() && m_doc) {
        // The full first line, not the shortened tab title with its "…".
        for (QTextBlock b = m_doc->firstBlock(); b.isValid() && base.isEmpty(); b = b.next())
            base = b.text().simplified();
    }
    if (base.isEmpty())
        base = autoTitle;
    if (base.endsWith(QStringLiteral("…")))
        base.chop(1);
    static const QString bad = QStringLiteral("\\/:*?\"<>|#");
    for (QChar &c : base)
        if (bad.contains(c) || c.unicode() < 32)
            c = u' ';
    base = base.simplified();
    if (base.size() > 60) {
        // Cut at a word boundary and never leave dots before the extension.
        base = base.left(60);
        const int sp = int(base.lastIndexOf(u' '));
        if (sp > 30)
            base = base.left(sp);
    }
    while (base.endsWith(u'.') || base.endsWith(u' '))
        base.chop(1);
    if (base.isEmpty())
        base = QCoreApplication::translate("Inkling", "Untitled");
    return base + (mode == Mode::Rich ? QStringLiteral(".md") : QStringLiteral(".txt"));
}

QTextDocument *Document::makeDoc(Mode m)
{
    auto *d = new QTextDocument(this);
    d->setUndoRedoEnabled(false);
    if (m == Mode::Plain)
        d->setDocumentLayout(new QPlainTextDocumentLayout(d));
    else
        images::install(d, [this] { return path.isEmpty() ? QString() : QFileInfo(path).absolutePath(); });
    d->setDocumentMargin(m == Mode::Rich ? 22 : 16);
    d->setIndentWidth(26);
    return d;
}

void Document::install(QTextDocument *d)
{
    QTextDocument *old = m_doc;
    m_doc = d;
    m_lastUndoSteps = d->availableUndoSteps() + d->availableRedoSteps() * 100000;
    connect(d, &QTextDocument::contentsChange, this, [this](int, int removed, int added) {
        // Spell checking re-lays out text as (pos, n, n) without editing it.
        // Real edits change the length or touch the undo stack.
        if (!m_doc)
            return;
        const int steps = m_doc->availableUndoSteps() + m_doc->availableRedoSteps() * 100000;
        if (removed == added && steps == m_lastUndoSteps)
            return;
        m_lastUndoSteps = steps;
        ++serial;
        if (isUntitled())
            updateAutoTitle();
        Q_EMIT contentChanged();
    });
    connect(d, &QTextDocument::modificationChanged, this, &Document::modifiedChanged);
    if (isUntitled())
        updateAutoTitle();
    if (old) {
        Q_EMIT documentReplaced(old);
        old->deleteLater();
    }
}

void Document::setContent(const QString &text, Mode m, const md::Style &st, bool modified)
{
    mode = m;
    QTextDocument *d = makeDoc(m);
    if (m == Mode::Rich)
        md::load(d, text, st);
    else
        d->setPlainText(text);
    // Change notifications need a layout; creating it after loading avoids
    // re-laying out the text once per inserted run.
    d->documentLayout();
    d->setUndoRedoEnabled(true);
    d->setModified(modified);
    install(d);
}

void Document::updateAutoTitle()
{
    QString t;
    int n = 0;
    for (QTextBlock b = m_doc->firstBlock(); b.isValid() && n < 20; b = b.next(), ++n) {
        t = b.text().simplified();
        if (!t.isEmpty())
            break;
    }
    t.remove(QChar::ObjectReplacementCharacter);
    if (t.size() > 40)
        t = t.left(38).trimmed() + QStringLiteral("…");
    if (t != autoTitle) {
        autoTitle = t;
        contentHint = !t.isEmpty();
        Q_EMIT titleChanged();
    }
}

QString Document::contentText() const
{
    if (!m_doc)
        return {};
    if (mode == Mode::Rich)
        return md::save(m_doc);
    return m_doc->toPlainText();
}

void Document::setModified(bool m)
{
    if (m_doc)
        m_doc->setModified(m);
    restoredModified = m;
}

bool Document::looksBinary(const QByteArray &raw)
{
    const qsizetype n = qMin<qsizetype>(raw.size(), 8000);
    if (raw.startsWith("\xFF\xFE") || raw.startsWith("\xFE\xFF"))
        return false;
    return QByteArrayView(raw.constData(), n).contains('\0');
}

QString Document::decode(const QByteArray &raw, Enc *enc, bool *bom)
{
    *bom = false;
    if (raw.startsWith("\xEF\xBB\xBF")) {
        *enc = Enc::Utf8;
        *bom = true;
        return QString::fromUtf8(raw.constData() + 3, raw.size() - 3);
    }
    if (raw.startsWith("\xFF\xFE")) {
        *enc = Enc::Utf16LE;
        *bom = true;
        QStringDecoder d(QStringConverter::Utf16LE);
        return d(QByteArrayView(raw).mid(2));
    }
    if (raw.startsWith("\xFE\xFF")) {
        *enc = Enc::Utf16BE;
        *bom = true;
        QStringDecoder d(QStringConverter::Utf16BE);
        return d(QByteArrayView(raw).mid(2));
    }
    QStringDecoder utf8(QStringConverter::Utf8, QStringConverter::Flag::Stateless);
    QString s = utf8(raw);
    if (!utf8.hasError()) {
        *enc = Enc::Utf8;
        return s;
    }
#ifdef Q_OS_WIN
    *enc = Enc::System;
    QStringDecoder sys(QStringConverter::System);
    return sys(raw);
#else
    *enc = Enc::Latin1;
    return QString::fromLatin1(raw);
#endif
}

QByteArray Document::encode(const QString &text, Enc enc, bool bom)
{
    QStringConverter::Encoding e = QStringConverter::Utf8;
    switch (enc) {
    case Enc::Utf8: e = QStringConverter::Utf8; break;
    case Enc::Utf16LE: e = QStringConverter::Utf16LE; break;
    case Enc::Utf16BE: e = QStringConverter::Utf16BE; break;
    case Enc::Latin1: e = QStringConverter::Latin1; break;
    case Enc::System: e = QStringConverter::System; break;
    }
    QStringEncoder encoder(e, bom ? QStringConverter::Flag::WriteBom : QStringConverter::Flag::Default);
    return encoder(text);
}

bool Document::canEncode(const QString &text, Enc enc)
{
    if (enc != Enc::Latin1 && enc != Enc::System)
        return true;
    const QByteArray data = encode(text, enc, false);
    if (enc == Enc::Latin1)
        return QString::fromLatin1(data) == text;
    QStringDecoder sys(QStringConverter::System);
    return QString(sys(data)) == text;
}

Document::Eol Document::detectEol(const QByteArray &raw, Eol fallback)
{
    const qsizetype n = qMin<qsizetype>(raw.size(), 1 << 16);
    int crlf = 0, lf = 0, cr = 0;
    for (qsizetype i = 0; i < n; ++i) {
        if (raw[i] == '\r') {
            if (i + 1 < raw.size() && raw[i + 1] == '\n') {
                ++crlf;
                ++i;
            } else {
                ++cr;
            }
        } else if (raw[i] == '\n') {
            ++lf;
        }
    }
    if (!crlf && !lf && !cr)
        return fallback;
    if (crlf >= lf && crlf >= cr)
        return Eol::CRLF;
    if (cr > lf)
        return Eol::CR;
    return Eol::LF;
}

Document::Eol Document::defaultEol()
{
    const QString &e = cfg().defaultEol;
    if (e == u"lf")
        return Eol::LF;
    if (e == u"crlf")
        return Eol::CRLF;
#ifdef Q_OS_WIN
    return Eol::CRLF;
#else
    return Eol::LF;
#endif
}

namespace {
bool isMarkdownSuffix(const QString &suffix)
{
    static const QStringList rich = {QStringLiteral("md"), QStringLiteral("markdown"), QStringLiteral("mdown"),
                                     QStringLiteral("mkd"), QStringLiteral("mkdn")};
    return rich.contains(suffix.toLower());
}
} // namespace

Document::Mode Document::modeForPath(const QString &path, qint64 size)
{
    if (size > qint64(cfg().largeFileMB) * 1024 * 1024)
        return Mode::Plain;
    const auto chosen = cfg().fileModes.constFind(QFileInfo(path).absoluteFilePath());
    if (chosen != cfg().fileModes.cend())
        return *chosen == u"rich" ? Mode::Rich : Mode::Plain;
    return isMarkdownSuffix(QFileInfo(path).suffix()) ? Mode::Rich : Mode::Plain;
}

QString Document::pathForMode(const QString &path, Mode mode)
{
    const QFileInfo fi(path);
    const QString suffix = fi.suffix();
    QString wanted;
    if (mode == Mode::Rich && suffix.compare(u"txt", Qt::CaseInsensitive) == 0)
        wanted = QStringLiteral("md");
    else if (mode == Mode::Plain && isMarkdownSuffix(suffix))
        wanted = QStringLiteral("txt");
    if (wanted.isEmpty() || fi.completeBaseName().isEmpty())
        return path;
    return fi.dir().filePath(fi.completeBaseName() + u'.' + wanted);
}

QString Document::encName(Enc e, bool bom)
{
    switch (e) {
    case Enc::Utf8: return bom ? QStringLiteral("UTF-8 BOM") : QStringLiteral("UTF-8");
    case Enc::Utf16LE: return QStringLiteral("UTF-16 LE");
    case Enc::Utf16BE: return QStringLiteral("UTF-16 BE");
    case Enc::Latin1: return QStringLiteral("ISO-8859-1");
    case Enc::System: return QStringLiteral("ANSI");
    }
    return {};
}

QString Document::eolName(Eol e)
{
    switch (e) {
    case Eol::LF: return QStringLiteral("LF");
    case Eol::CRLF: return QStringLiteral("CRLF");
    case Eol::CR: return QStringLiteral("CR");
    }
    return {};
}

bool Document::loadFile(const md::Style &st, QString *error, bool allowBinary)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = f.errorString();
        return false;
    }
    const QByteArray raw = f.readAll();
    f.close();
    if (!allowBinary && looksBinary(raw)) {
        *error = QStringLiteral("binary");
        return false;
    }
    Enc e;
    bool b;
    QString text = decode(raw, &e, &b);
    enc = e;
    bom = b;
    eol = detectEol(raw, defaultEol());
    if (text.contains(u'\r')) {
        text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        text.replace(u'\r', u'\n');
    }
    setContent(text, modeForPath(path, raw.size()), st, false);
    refreshDiskStamp();
    return true;
}

bool Document::saveToFile(const QString &target, QString *error)
{
    QString text = contentText();
    if (eol == Eol::CRLF)
        text.replace(u'\n', QStringLiteral("\r\n"));
    else if (eol == Eol::CR)
        text.replace(u'\n', u'\r');
    const QByteArray data = encode(text, enc, bom);
    QSaveFile f(target);
    f.setDirectWriteFallback(true);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
        *error = f.errorString();
        return false;
    }
    const bool renamed = path != target;
    path = target;
    customTitle.clear();
    setModified(false);
    refreshDiskStamp();
    if (renamed)
        Q_EMIT titleChanged();
    Q_EMIT metaChanged();
    return true;
}

void Document::switchMode(Mode m, const md::Style &st)
{
    if (m == mode || !m_doc)
        return;
    const QString text = contentText();
    const bool mod = m_doc->isModified();
    setContent(text, m, st, mod);
    ++serial;
    Q_EMIT metaChanged();
}

void Document::refreshDiskStamp()
{
    const QFileInfo fi(path);
    diskMtime = fi.exists() ? fi.lastModified() : QDateTime();
    diskSize = fi.exists() ? fi.size() : -1;
}

bool Document::diskChangedSinceStamp() const
{
    if (path.isEmpty())
        return false;
    const QFileInfo fi(path);
    if (!fi.exists())
        return diskSize >= 0;
    return fi.lastModified() != diskMtime || fi.size() != diskSize;
}
