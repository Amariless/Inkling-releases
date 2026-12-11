#include "findbar.h"
#include "icons.h"
#include "theme.h"

#include <QBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>

FindBar::FindBar(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("FindBar"));
    setAttribute(Qt::WA_StyledBackground);

    m_find = new QLineEdit(this);
    m_find->setClearButtonEnabled(true);
    m_find->setMinimumWidth(220);
    m_count = new QLabel(this);
    m_count->setObjectName(QStringLiteral("Hint"));
    m_count->setMinimumWidth(64);
    m_count->setAlignment(Qt::AlignCenter);
    m_case = tool(int(Icon::MatchCase), true);
    m_word = tool(int(Icon::WholeWord), true);
    m_regex = tool(int(Icon::Regex), true);
    m_prev = tool(int(Icon::ChevronUp), false);
    m_next = tool(int(Icon::ChevronDown), false);
    m_toggle = tool(int(Icon::Replace), true);
    m_close = tool(int(Icon::Close), false);

    m_replace = new QLineEdit(this);
    m_one = new QToolButton(this);
    m_all = new QToolButton(this);
    retranslate();

    auto *row1 = new QHBoxLayout;
    row1->setSpacing(2);
    row1->addWidget(m_toggle);
    row1->addWidget(m_find, 1);
    row1->addWidget(m_count);
    row1->addWidget(m_case);
    row1->addWidget(m_word);
    row1->addWidget(m_regex);
    row1->addSpacing(4);
    row1->addWidget(m_prev);
    row1->addWidget(m_next);
    row1->addWidget(m_close);

    m_replaceRow = new QWidget(this);
    auto *row2 = new QHBoxLayout(m_replaceRow);
    row2->setContentsMargins(0, 0, 0, 0);
    row2->setSpacing(4);
    row2->addSpacing(30);
    row2->addWidget(m_replace, 1);
    row2->addWidget(m_one);
    row2->addWidget(m_all);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(8, 6, 6, 6);
    v->setSpacing(6);
    v->addLayout(row1);
    v->addWidget(m_replaceRow);
    m_replaceRow->hide();

    connect(m_find, &QLineEdit::textChanged, this, &FindBar::changed);
    for (QToolButton *b : {m_case, m_word, m_regex})
        connect(b, &QToolButton::toggled, this, &FindBar::changed);
    connect(m_next, &QToolButton::clicked, this, &FindBar::next);
    connect(m_prev, &QToolButton::clicked, this, &FindBar::prev);
    connect(m_one, &QToolButton::clicked, this, &FindBar::replaceOne);
    connect(m_all, &QToolButton::clicked, this, &FindBar::replaceAll);
    connect(m_close, &QToolButton::clicked, this, [this] {
        hide();
        Q_EMIT closed();
    });
    connect(m_toggle, &QToolButton::toggled, this, [this](bool on) {
        m_replaceRow->setVisible(on);
        adjustSize();
        reposition();
    });
    m_find->installEventFilter(this);
    m_replace->installEventFilter(this);
    hide();
}

void FindBar::retranslate()
{
    m_find->setPlaceholderText(tr("Find"));
    m_find->setAccessibleName(tr("Find"));
    m_case->setToolTip(tr("Match case"));
    m_word->setToolTip(tr("Whole word"));
    m_regex->setToolTip(tr("Regular expression"));
    m_prev->setToolTip(tr("Previous match (Shift+Enter)"));
    m_next->setToolTip(tr("Next match (Enter)"));
    m_toggle->setToolTip(tr("Replace"));
    m_close->setToolTip(tr("Close (Esc)"));
    m_replace->setPlaceholderText(tr("Replace with"));
    m_replace->setAccessibleName(tr("Replace with"));
    m_one->setText(tr("Replace"));
    m_all->setText(tr("All"));
    m_one->setToolTip(tr("Replace this match"));
    m_all->setToolTip(tr("Replace all matches"));
}

QToolButton *FindBar::tool(int icon, bool checkable)
{
    auto *b = new QToolButton(this);
    b->setProperty("iconId", icon);
    b->setCheckable(checkable);
    b->setFocusPolicy(Qt::NoFocus);
    b->setIconSize(QSize(16, 16));
    b->setIcon(icons::get(Icon(icon), theme::current().text));
    return b;
}

void FindBar::updateIcons()
{
    for (QToolButton *b : findChildren<QToolButton *>()) {
        const QVariant id = b->property("iconId");
        if (id.isValid())
            b->setIcon(icons::get(Icon(id.toInt()), theme::current().text));
    }
}

void FindBar::open(bool withReplace, const QString &seed)
{
    m_toggle->setChecked(withReplace);
    m_replaceRow->setVisible(withReplace);
    if (!seed.isEmpty() && !seed.contains(QChar::ParagraphSeparator) && !seed.contains(u'\n'))
        m_find->setText(seed);
    show();
    adjustSize();
    reposition();
    raise();
    m_find->setFocus();
    m_find->selectAll();
    Q_EMIT changed();
}

void FindBar::reposition()
{
    if (!parentWidget())
        return;
    const int w = qMin(parentWidget()->width() - 24, qMax(460, sizeHint().width()));
    resize(w, sizeHint().height());
    move(parentWidget()->width() - w - 18, 10);
}

QString FindBar::pattern() const { return m_find->text(); }
QString FindBar::replacement() const { return m_replace->text(); }
bool FindBar::caseSensitive() const { return m_case->isChecked(); }
bool FindBar::wholeWord() const { return m_word->isChecked(); }
bool FindBar::regex() const { return m_regex->isChecked(); }

void FindBar::setResult(int current, int total, bool invalid)
{
    if (invalid)
        m_count->setText(tr("Invalid"));
    else if (m_find->text().isEmpty())
        m_count->clear();
    else if (total == 0)
        m_count->setText(tr("No results"));
    else
        m_count->setText(tr("%1 of %2").arg(current + 1).arg(total));
}

bool FindBar::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::KeyPress) {
        auto *k = static_cast<QKeyEvent *>(e);
        if (k->key() == Qt::Key_Escape) {
            hide();
            Q_EMIT closed();
            return true;
        }
        if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
            if (o == m_replace)
                Q_EMIT (k->modifiers() & Qt::ControlModifier ? replaceAll() : replaceOne());
            else if (k->modifiers() & Qt::ShiftModifier)
                Q_EMIT prev();
            else
                Q_EMIT next();
            return true;
        }
        if (k->key() == Qt::Key_F3) {
            Q_EMIT (k->modifiers() & Qt::ShiftModifier ? prev() : next());
            return true;
        }
    }
    return QFrame::eventFilter(o, e);
}
