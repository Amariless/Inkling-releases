// Ctrl+Shift+P: fuzzy search over every command. Also hosts other searches
// (text in all tabs) that give their own results.
#pragma once

#include <QFrame>
#include <QList>
#include <QPointer>
#include <QTimer>
#include <functional>

class QAction;
class QLineEdit;
class QListWidget;

class CommandPalette : public QFrame
{
    Q_OBJECT
public:
    explicit CommandPalette(QWidget *parent);
    void open(const QList<QAction *> &actions);

    struct Result {
        QString text;     // left
        QString detail;   // right, dimmed
        std::function<void()> go;
    };
    using Search = std::function<QList<Result>(const QString &query)>;
    void openSearch(const QString &placeholder, const QString &query, Search search);

    void retranslate();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void filter(const QString &text);
    void trigger();
    void reposition();

    QLineEdit *m_edit;
    QListWidget *m_list;
    QList<QPointer<QAction>> m_actions;
    Search m_search;           // set in search mode
    QList<Result> m_results;
    QTimer m_searchTimer;
};
