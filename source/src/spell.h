// Optional Hunspell based spell checking. Dictionaries load on a worker thread
// so they never delay startup.
#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <memory>
#include <thread>
#include <vector>

class QTextBlock;

class SpellChecker : public QObject
{
    Q_OBJECT
public:
    static SpellChecker *instance();
    ~SpellChecker() override;

    static bool compiledIn();
    QStringList searchPaths() const;
    void setExtraSearchPath(const QString &dir);
    QStringList availableLanguages() const;          // "es_ES", "en_US", ...
    QStringList defaultLanguages() const;
    void setLanguages(const QStringList &langs);       // asynchronous
    QStringList languages() const { return m_langs; }
    bool isReady() const { return m_ready; }

    bool check(const QString &word) const;            // true if correct or unknown
    QStringList suggest(const QString &word) const;
    void addToPersonal(const QString &word);
    void ignoreWord(const QString &word);
    void setPersonalDictionaryPath(const QString &path);

    // Misspelled words of a block as (start, length), skipping code spans,
    // links, URLs and identifiers.
    QList<QPair<int, int>> misspelled(const QTextBlock &blk, const QString &text) const;
    static bool wordAt(const QString &text, int pos, int *start, int *len);

Q_SIGNALS:
    void dictionariesChanged();

private:
    SpellChecker();
    struct Dict;
    std::vector<std::unique_ptr<Dict>> m_dicts;
    QStringList m_langs;
    QString m_extraPath;
    QString m_personalPath;
    QSet<QString> m_personal;
    QSet<QString> m_ignored;
    mutable QHash<QString, bool> m_cache;
    bool m_ready = false;
    int m_generation = 0;
    std::thread m_loader;   // joined before the next load and when quitting
};
