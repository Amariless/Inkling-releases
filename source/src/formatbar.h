#pragma once

#include <QHash>
#include <QWidget>

class QAction;
class QToolButton;

class FormatBar : public QWidget
{
    Q_OBJECT
public:
    explicit FormatBar(QWidget *parent);
    void build(const QHash<QString, QAction *> &actions);
    void setHeadingText(const QString &text);

private:
    QToolButton *m_heading = nullptr;
};
