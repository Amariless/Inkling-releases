// Floating find / replace panel anchored to the top-right of the editor.
#pragma once

#include <QFrame>

class QLineEdit;
class QLabel;
class QToolButton;

class FindBar : public QFrame
{
    Q_OBJECT
public:
    explicit FindBar(QWidget *parent);

    void open(bool withReplace, const QString &seed);
    QString pattern() const;
    QString replacement() const;
    bool caseSensitive() const;
    bool wholeWord() const;
    bool regex() const;
    void setResult(int current, int total, bool invalid);
    void reposition();
    void updateIcons();
    void retranslate();

Q_SIGNALS:
    void changed();
    void next();
    void prev();
    void replaceOne();
    void replaceAll();
    void closed();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QToolButton *tool(int icon, bool checkable);

    QLineEdit *m_find;
    QLineEdit *m_replace;
    QLabel *m_count;
    QToolButton *m_case, *m_word, *m_regex, *m_prev, *m_next, *m_toggle, *m_close;
    QToolButton *m_one, *m_all;
    QWidget *m_replaceRow;
};
