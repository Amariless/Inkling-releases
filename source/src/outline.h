// Side panel listing the headings of the current note.
#pragma once

#include <QListWidget>

class QTextDocument;

class Outline : public QListWidget
{
    Q_OBJECT
public:
    explicit Outline(QWidget *parent);
    void rebuild(QTextDocument *doc);
    void highlightBlock(int blockNumber);

Q_SIGNALS:
    void jump(int blockNumber);
};
