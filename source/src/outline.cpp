#include "outline.h"
#include <QCoreApplication>

#include <QTextBlock>
#include <QTextDocument>

Outline::Outline(QWidget *parent)
    : QListWidget(parent)
{
    setAccessibleName(QCoreApplication::translate("Inkling", "Outline"));
    setObjectName(QStringLiteral("Outline"));
    setFixedWidth(240);
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::NoFocus);
    setTextElideMode(Qt::ElideRight);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(this, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) {
        Q_EMIT jump(it->data(Qt::UserRole).toInt());
    });
}

void Outline::rebuild(QTextDocument *doc)
{
    clear();
    if (!doc)
        return;
    const QFont base = font();
    for (QTextBlock b = doc->firstBlock(); b.isValid(); b = b.next()) {
        const int level = b.blockFormat().headingLevel();
        if (level <= 0)
            continue;
        const QString text = b.text().simplified();
        if (text.isEmpty())
            continue;
        auto *it = new QListWidgetItem(QString((level - 1) * 3, u' ') + text, this);
        it->setData(Qt::UserRole, b.blockNumber());
        it->setToolTip(text);
        QFont f = base;
        if (level == 1)
            f.setBold(true);
        it->setFont(f);
    }
    if (count() == 0) {
        auto *it = new QListWidgetItem(tr("No headings yet.\nType “# ” to create one."), this);
        it->setFlags(Qt::NoItemFlags);
    }
}

void Outline::highlightBlock(int blockNumber)
{
    QListWidgetItem *best = nullptr;
    for (int i = 0; i < count(); ++i) {
        QListWidgetItem *it = item(i);
        if (!(it->flags() & Qt::ItemIsEnabled))
            continue;
        if (it->data(Qt::UserRole).toInt() <= blockNumber)
            best = it;
        else
            break;
    }
    if (best && best != currentItem())
        setCurrentItem(best);
}
