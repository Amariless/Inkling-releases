#include "formatbar.h"

#include <QAction>
#include <QBoxLayout>
#include <QFrame>
#include <QMenu>
#include <QToolButton>

FormatBar::FormatBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("FormatBar"));
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(38);
}

void FormatBar::build(const QHash<QString, QAction *> &a)
{
    auto *h = new QHBoxLayout(this);
    h->setContentsMargins(12, 3, 12, 3);
    h->setSpacing(1);

    m_heading = new QToolButton(this);
    m_heading->setPopupMode(QToolButton::InstantPopup);
    m_heading->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_heading->setFocusPolicy(Qt::NoFocus);
    m_heading->setMinimumWidth(110);
    auto *menu = new QMenu(m_heading);
    for (const char *id : {"format.paragraph", "format.h1", "format.h2", "format.h3", "format.h4", "format.h5", "format.h6"})
        menu->addAction(a.value(QLatin1String(id)));
    m_heading->setMenu(menu);
    h->addWidget(m_heading);

    auto sep = [&] {
        auto *f = new QFrame(this);
        f->setFixedSize(1, 18);
        f->setStyleSheet(QStringLiteral("background: palette(mid);"));
        h->addSpacing(5);
        h->addWidget(f);
        h->addSpacing(5);
    };
    auto add = [&](const char *id) {
        auto *b = new QToolButton(this);
        b->setDefaultAction(a.value(QLatin1String(id)));
        b->setFocusPolicy(Qt::NoFocus);
        b->setIconSize(QSize(16, 16));
        b->setFixedSize(30, 28);
        h->addWidget(b);
    };
    sep();
    for (const char *id : {"format.bold", "format.italic", "format.strike", "format.code", "format.link"})
        add(id);
    sep();
    for (const char *id : {"format.bullets", "format.numbers", "format.tasks"})
        add(id);
    sep();
    for (const char *id : {"format.quote", "format.codeBlock", "format.rule", "format.table", "format.image"})
        add(id);
    sep();
    add("format.clear");
    h->addStretch(1);
}

void FormatBar::setHeadingText(const QString &text)
{
    if (m_heading)
        m_heading->setText(text + QStringLiteral("  ▾"));
}
