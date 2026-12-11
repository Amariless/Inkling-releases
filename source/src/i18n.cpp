#include "i18n.h"
#include "settings.h"

#include <QCoreApplication>
#include <QHash>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

namespace {

struct Pair {
    const char *en;
    const char *text;
};

const Pair kSpanish[] = {
#include "i18n/es.inc"
};

const Pair kPortuguese[] = {
#include "i18n/pt.inc"
};
const Pair kFrench[] = {
#include "i18n/fr.inc"
};
const Pair kGerman[] = {
#include "i18n/de.inc"
};
const Pair kItalian[] = {
#include "i18n/it.inc"
};

struct Language {
    const char *code;
    const char *name;
    const Pair *pairs;
    int count;
};

template<int N>
constexpr Language lang(const char *code, const char *name, const Pair (&pairs)[N])
{
    return {code, name, pairs, N};
}

const Language kLanguages[] = {
    {"en", "English", nullptr, 0},
    lang("es", "Español", kSpanish),
    lang("pt", "Português", kPortuguese),
    lang("fr", "Français", kFrench),
    lang("de", "Deutsch", kGerman),
    lang("it", "Italiano", kItalian),
};

const Language *findLanguage(const QString &code)
{
    for (const Language &l : kLanguages)
        if (code == QLatin1String(l.code))
            return &l;
    return nullptr;
}

class TableTranslator : public QTranslator
{
public:
    explicit TableTranslator(const Language &l)
    {
        for (int i = 0; i < l.count; ++i)
            m_table.insert(QString::fromUtf8(l.pairs[i].en), QString::fromUtf8(l.pairs[i].text));
    }
    QString translate(const char *, const char *sourceText, const char *, int) const override
    {
        if (!sourceText)
            return {};
        return m_table.value(QString::fromUtf8(sourceText));
    }
    bool isEmpty() const override { return false; }

private:
    QHash<QString, QString> m_table;
};

QList<QTranslator *> g_installed;

} // namespace

namespace i18n {

QString current()
{
    QString lang = cfg().language;
    if (lang == u"system" || lang.isEmpty())
        lang = QLocale::system().name().left(2);
    return findLanguage(lang) ? lang : QStringLiteral("en");
}

QList<QPair<QString, QString>> languages()
{
    QList<QPair<QString, QString>> out;
    for (const Language &l : kLanguages)
        out.append({QLatin1String(l.code), QString::fromUtf8(l.name)});
    return out;
}

void install()
{
    for (QTranslator *t : std::as_const(g_installed)) {
        QCoreApplication::removeTranslator(t);
        delete t;
    }
    g_installed.clear();

    const QString code = current();
    const QLocale locale(QLocale::codeToLanguage(code), QLocale::system().territory());
    QLocale::setDefault(locale);
    const Language *l = findLanguage(code);
    if (!l || !l->pairs)
        return;
    auto *qt = new QTranslator(qApp);
    if (qt->load(locale, QStringLiteral("qtbase"), QStringLiteral("_"), QLibraryInfo::path(QLibraryInfo::TranslationsPath))
        || qt->load(locale, QStringLiteral("qtbase"), QStringLiteral("_"), QCoreApplication::applicationDirPath() + QStringLiteral("/translations"))) {
        QCoreApplication::installTranslator(qt);
        g_installed << qt;
    } else {
        delete qt;
    }
    // Installed last, so it is asked first: our wording wins over Qt's.
    auto *table = new TableTranslator(*l);
    QCoreApplication::installTranslator(table);
    g_installed << table;
}

} // namespace i18n
