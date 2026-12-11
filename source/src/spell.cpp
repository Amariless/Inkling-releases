#include "spell.h"
#include "mdcodec.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextBlock>
#include <QTextDocument>
#include <thread>

#ifdef INKLING_HAVE_HUNSPELL
#include <hunspell/hunspell.hxx>
#endif

struct SpellChecker::Dict {
#ifdef INKLING_HAVE_HUNSPELL
    std::unique_ptr<Hunspell> h;
#endif
    QByteArray encoding;
    QByteArray encode(const QString &s) const
    {
        if (encoding.isEmpty() || encoding == "UTF-8")
            return s.toUtf8();
        QStringEncoder enc(encoding.constData());
        return enc.isValid() ? QByteArray(enc(s)) : s.toLatin1();
    }
    QString decode(const std::string &s) const
    {
        if (encoding.isEmpty() || encoding == "UTF-8")
            return QString::fromStdString(s);
        QStringDecoder dec(encoding.constData());
        return dec.isValid() ? QString(dec(QByteArrayView(s.data(), qsizetype(s.size())))) : QString::fromLatin1(s.data(), qsizetype(s.size()));
    }
};

SpellChecker *SpellChecker::instance()
{
    static SpellChecker *s = new SpellChecker;
    return s;
}

SpellChecker::SpellChecker()
{
    // Never leave a loader running while the program ends.
    if (QCoreApplication *app = QCoreApplication::instance())
        connect(app, &QCoreApplication::aboutToQuit, this, [this] {
            ++m_generation;
            if (m_loader.joinable())
                m_loader.join();
        });
}

SpellChecker::~SpellChecker()
{
    if (m_loader.joinable())
        m_loader.join();
}

bool SpellChecker::compiledIn()
{
#ifdef INKLING_HAVE_HUNSPELL
    return true;
#else
    return false;
#endif
}

QStringList SpellChecker::searchPaths() const
{
    QStringList p;
    if (!m_extraPath.isEmpty())
        p << m_extraPath;
    p << QCoreApplication::applicationDirPath() + QStringLiteral("/dictionaries");
#ifdef Q_OS_WIN
    p << QCoreApplication::applicationDirPath() + QStringLiteral("/share/hunspell");
#else
    // The AppImage and system installs keep the bundled ones in share/.
    p << QCoreApplication::applicationDirPath() + QStringLiteral("/../share/inkling/dictionaries");
    p << QDir::homePath() + QStringLiteral("/.local/share/hunspell")
      << QStringLiteral("/usr/share/hunspell") << QStringLiteral("/usr/share/myspell")
      << QStringLiteral("/usr/share/myspell/dicts") << QStringLiteral("/usr/local/share/hunspell")
      << QStringLiteral("/app/share/hunspell") << QStringLiteral("/run/host/usr/share/hunspell");
#endif
    return p;
}

void SpellChecker::setExtraSearchPath(const QString &dir)
{
    m_extraPath = dir;
}

QStringList SpellChecker::availableLanguages() const
{
    QStringList langs;
    for (const QString &dir : searchPaths()) {
        const QDir d(dir);
        for (const QString &f : d.entryList({QStringLiteral("*.dic")}, QDir::Files)) {
            const QString base = f.left(f.size() - 4);
            if (d.exists(base + QStringLiteral(".aff")) && !langs.contains(base) && !base.startsWith(u"hyph"))
                langs << base;
        }
    }
    langs.sort();
    return langs;
}

QStringList SpellChecker::defaultLanguages() const
{
    const QStringList avail = availableLanguages();
    QStringList out;
    const QString sys = QLocale::system().name(); // es_ES
    if (avail.contains(sys))
        out << sys;
    else
        for (const QString &l : avail)
            if (l.startsWith(sys.left(2))) {
                out << l;
                break;
            }
    if (!sys.startsWith(u"en")) {
        for (const QString &l : {QStringLiteral("en_US"), QStringLiteral("en_GB")})
            if (avail.contains(l)) {
                out << l;
                break;
            }
    }
    return out;
}

void SpellChecker::setLanguages(const QStringList &langs)
{
    m_langs = langs;
    m_cache.clear();
    const int gen = ++m_generation;
#ifdef INKLING_HAVE_HUNSPELL
    QList<QPair<QString, QString>> files;
    for (const QString &lang : langs) {
        for (const QString &dir : searchPaths()) {
            const QString aff = dir + u'/' + lang + QStringLiteral(".aff");
            const QString dic = dir + u'/' + lang + QStringLiteral(".dic");
            if (QFile::exists(aff) && QFile::exists(dic)) {
                files.append({aff, dic});
                break;
            }
        }
    }
    if (files.isEmpty()) {
        m_dicts.clear();
        m_ready = false;
        Q_EMIT dictionariesChanged();
        return;
    }
    if (m_loader.joinable())
        m_loader.join();
    m_loader = std::thread([this, files, gen] {
        auto loaded = std::make_shared<std::vector<std::unique_ptr<Dict>>>();
        for (const auto &f : files) {
            auto d = std::make_unique<Dict>();
            d->h = std::make_unique<Hunspell>(QFile::encodeName(f.first).constData(), QFile::encodeName(f.second).constData());
            d->encoding = QByteArray::fromStdString(d->h->get_dict_encoding());
            loaded->push_back(std::move(d));
        }
        QMetaObject::invokeMethod(this, [this, loaded, gen] {
            if (gen != m_generation)
                return;
            m_dicts = std::move(*loaded);
            m_cache.clear();
            m_ready = !m_dicts.empty();
            Q_EMIT dictionariesChanged();
        }, Qt::QueuedConnection);
    });
#else
    Q_UNUSED(gen);
#endif
}

bool SpellChecker::check(const QString &word) const
{
    if (!m_ready || word.size() < 2)
        return true;
    if (m_personal.contains(word) || m_ignored.contains(word) || m_personal.contains(word.toLower()))
        return true;
    auto it = m_cache.constFind(word);
    if (it != m_cache.cend())
        return *it;
    bool ok = false;
#ifdef INKLING_HAVE_HUNSPELL
    for (const auto &d : m_dicts) {
        const QByteArray w = d->encode(word);
        if (d->h->spell(std::string(w.constData(), size_t(w.size())))) {
            ok = true;
            break;
        }
    }
#else
    ok = true;
#endif
    if (m_cache.size() > 50000)
        m_cache.clear();
    m_cache.insert(word, ok);
    return ok;
}

QStringList SpellChecker::suggest(const QString &word) const
{
    QStringList out;
#ifdef INKLING_HAVE_HUNSPELL
    for (const auto &d : m_dicts) {
        const QByteArray w = d->encode(word);
        for (const std::string &s : d->h->suggest(std::string(w.constData(), size_t(w.size())))) {
            const QString q = d->decode(s);
            if (!out.contains(q))
                out << q;
            if (out.size() >= 8)
                return out;
        }
    }
#else
    Q_UNUSED(word);
#endif
    return out;
}

void SpellChecker::setPersonalDictionaryPath(const QString &path)
{
    m_personalPath = path;
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QStringList words = QString::fromUtf8(f.readAll()).split(u'\n', Qt::SkipEmptyParts);
        for (const QString &w : words)
            m_personal.insert(w.trimmed());
    }
}

void SpellChecker::addToPersonal(const QString &word)
{
    m_personal.insert(word);
    m_cache.remove(word);
    if (!m_personalPath.isEmpty()) {
        QDir().mkpath(QFileInfo(m_personalPath).absolutePath());
        QFile f(m_personalPath);
        if (f.open(QIODevice::Append))
            f.write(word.toUtf8() + '\n');
    }
    Q_EMIT dictionariesChanged();
}

void SpellChecker::ignoreWord(const QString &word)
{
    m_ignored.insert(word);
    m_cache.remove(word);
    Q_EMIT dictionariesChanged();
}

// ============================================================================

static bool isWordChar(QChar c)
{
    return c.isLetter() || c.isMark();
}

bool SpellChecker::wordAt(const QString &text, int pos, int *start, int *len)
{
    if (text.isEmpty())
        return false;
    int s = qBound(0, pos, int(text.size()));
    if (s == text.size() || !isWordChar(text[s])) {
        if (s > 0 && isWordChar(text[s - 1]))
            --s;
        else
            return false;
    }
    while (s > 0 && (isWordChar(text[s - 1]) || ((text[s - 1] == u'\'' || text[s - 1] == u'’') && s > 1 && isWordChar(text[s - 2]))))
        --s;
    int e = s;
    while (e < text.size() && (isWordChar(text[e]) || ((text[e] == u'\'' || text[e] == u'’') && e + 1 < text.size() && isWordChar(text[e + 1]))))
        ++e;
    *start = s;
    *len = e - s;
    return e > s;
}

QList<QPair<int, int>> SpellChecker::misspelled(const QTextBlock &blk, const QString &text) const
{
    QList<QPair<int, int>> bad;
    if (!m_ready || text.isEmpty() || blk.blockFormat().boolProperty(md::CodeBlockProp))
        return bad;

    // Code spans and links are never checked.
    QList<QPair<int, int>> skip;
    for (auto it = blk.begin(); !it.atEnd(); ++it) {
        const QTextFragment fr = it.fragment();
        const QTextCharFormat f = fr.charFormat();
        if (f.isAnchor() || md::isCodeFormat(f))
            skip.append({fr.position() - blk.position(), fr.position() - blk.position() + fr.length()});
    }

    const int n = int(text.size());
    int i = 0;
    while (i < n) {
        if (!isWordChar(text[i])) {
            // Skip URLs and paths entirely.
            if (text[i] == u'/' || text[i] == u'@' || text[i] == u':') {
                while (i < n && !text[i].isSpace())
                    ++i;
            } else {
                ++i;
            }
            continue;
        }
        int s, len;
        wordAt(text, i, &s, &len);
        const int e = s + len;
        const bool touchesDigit = (s > 0 && text[s - 1].isDigit()) || (e < n && text[e].isDigit());
        const bool inUrl = (e < n && (text[e] == u'.' || text[e] == u'/' || text[e] == u'@') && e + 1 < n && text[e + 1].isLetterOrNumber())
            || (s > 0 && (text[s - 1] == u'/' || text[s - 1] == u'@' || text[s - 1] == u'.'));
        bool skipped = touchesDigit || inUrl || len < 2;
        for (const auto &r : skip)
            if (s < r.second && e > r.first)
                skipped = true;
        if (!skipped) {
            const QString w = text.mid(s, len);
            // ACRONYMS and camelCase identifiers are left alone.
            bool upperInside = false;
            for (int k = 1; k < w.size(); ++k)
                upperInside |= w[k].isUpper();
            if (!upperInside && !check(w))
                bad.append({s, len});
        }
        i = e;
    }
    return bad;
}
