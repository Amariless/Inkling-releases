#include "commandpalette.h"

#include <QAction>
#include <QBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QStyledItemDelegate>
#include <algorithm>

namespace {
// Subsequence match; higher is better, -1 means no match.
int score(const QString &text, const QString &query)
{
    if (query.isEmpty())
        return 0;
    const QString t = text.toLower();
    int pos = 0, s = 0, run = 0;
    for (QChar q : query) {
        const int i = int(t.indexOf(q, pos));
        if (i < 0)
            return -1;
        run = i == pos ? run + 1 : 0;
        s += 10 + run * 5 - qMin(i - pos, 10);
        if (i == 0 || !t[i - 1].isLetterOrNumber())
            s += 8;
        pos = i + 1;
    }
    return s;
}

QString plain(QString t)
{
    t.remove(u'&');
    return t;
}

// Draws the command on the left and its shortcut, dimmed, on the right.
class PaletteDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const QString keys = index.data(Qt::UserRole + 1).toString();
        opt.text.clear();
        QStyle *style = opt.widget ? opt.widget->style() : nullptr;
        if (style)
            style->drawControl(QStyle::CE_ItemViewItem, &opt, p, opt.widget);
        const QRect r = opt.rect.adjusted(10, 0, -10, 0);
        p->save();
        p->setPen(opt.palette.color(QPalette::Text));
        const QFontMetrics fm(opt.font);
        const int keysWidth = keys.isEmpty() ? 0 : qMin(fm.horizontalAdvance(keys), r.width() / 2) + 16;
        const QString text = fm.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, r.width() - keysWidth);
        p->drawText(r, Qt::AlignVCenter | Qt::AlignLeft, text);
        if (!keys.isEmpty()) {
            p->setPen(opt.palette.color(QPalette::PlaceholderText));
            p->drawText(r, Qt::AlignVCenter | Qt::AlignRight, fm.elidedText(keys, Qt::ElideMiddle, r.width() / 2));
        }
        p->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize s = QStyledItemDelegate::sizeHint(option, index);
        s.setHeight(qMax(s.height(), 30));
        return s;
    }
};
} // namespace

CommandPalette::CommandPalette(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("Palette"));
    setAttribute(Qt::WA_StyledBackground);
    m_edit = new QLineEdit(this);
    retranslate();
    m_list = new QListWidget(this);
    m_list->setFocusPolicy(Qt::NoFocus);
    m_list->setUniformItemSizes(true);
    m_list->setItemDelegate(new PaletteDelegate(m_list));
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(8, 8, 8, 8);
    v->setSpacing(6);
    v->addWidget(m_edit);
    v->addWidget(m_list);
    m_searchTimer.setSingleShot(true);
    m_searchTimer.setInterval(120);
    connect(&m_searchTimer, &QTimer::timeout, this, [this] { filter(m_edit->text()); });
    connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &t) {
        if (m_search)
            m_searchTimer.start(); // searching every note on each key would lag
        else
            filter(t);
    });
    connect(m_list, &QListWidget::itemClicked, this, [this] { trigger(); });
    m_edit->installEventFilter(this);
    hide();
}

void CommandPalette::retranslate()
{
    if (!m_search)
        m_edit->setPlaceholderText(tr("Type a command…"));
}

void CommandPalette::openSearch(const QString &placeholder, const QString &query, Search search)
{
    m_actions.clear();
    m_search = std::move(search);
    m_edit->setPlaceholderText(placeholder);
    m_edit->blockSignals(true);
    m_edit->setText(query);
    m_edit->blockSignals(false);
    m_edit->selectAll();
    filter(query);
    reposition();
    show();
    raise();
    m_edit->setFocus();
}

void CommandPalette::open(const QList<QAction *> &actions)
{
    m_search = nullptr;
    m_results.clear();
    retranslate();
    m_edit->blockSignals(true);
    m_edit->clear();
    m_edit->blockSignals(false);
    m_actions.clear();
    for (QAction *a : actions)
        m_actions << a;
    filter(QString());
    reposition();
    show();
    raise();
    m_edit->setFocus();
}

void CommandPalette::reposition()
{
    QWidget *p = parentWidget();
    const int w = qMin(600, p->width() - 40);
    const int rows = qBound(1, m_list->count(), 12);
    const int h = qMin(rows * 30 + m_edit->sizeHint().height() + 30, p->height() - 120);
    setGeometry((p->width() - w) / 2, 80, w, h);
}

void CommandPalette::filter(const QString &text)
{
    if (m_search) {
        m_results = text.trimmed().isEmpty() ? QList<Result>() : m_search(text);
        m_list->clear();
        for (int i = 0; i < m_results.size(); ++i) {
            auto *it = new QListWidgetItem(m_results[i].text, m_list);
            it->setData(Qt::UserRole + 1, m_results[i].detail);
            it->setData(Qt::UserRole + 2, i);
        }
        if (text.trimmed().size() && m_results.isEmpty()) {
            auto *it = new QListWidgetItem(tr("No results"), m_list);
            it->setFlags(Qt::NoItemFlags);
            it->setData(Qt::UserRole + 2, -1);
        }
        if (m_list->count())
            m_list->setCurrentRow(0);
        reposition();
        return;
    }
    struct Hit {
        int score;
        QAction *a;
    };
    QList<Hit> hits;
    const QString q = text.trimmed().toLower();
    for (const QPointer<QAction> &a : m_actions) {
        if (!a || !a->isEnabled() || a->text().isEmpty())
            continue;
        const int s = score(plain(a->text()), q);
        if (s >= 0)
            hits.append({s, a});
    }
    if (!q.isEmpty())
        std::stable_sort(hits.begin(), hits.end(), [](const Hit &x, const Hit &y) { return x.score > y.score; });
    m_list->clear();
    for (const Hit &h : hits) {
        QString label = plain(h.a->text());
        if (h.a->isCheckable() && h.a->isChecked())
            label += QStringLiteral("  ✓");
        const QString keys = h.a->shortcut().toString(QKeySequence::NativeText);
        auto *it = new QListWidgetItem(label, m_list);
        it->setData(Qt::UserRole + 1, keys);
        it->setData(Qt::UserRole, QVariant::fromValue(static_cast<QObject *>(h.a)));
    }
    if (m_list->count())
        m_list->setCurrentRow(0);
    reposition();
}

void CommandPalette::trigger()
{
    QListWidgetItem *it = m_list->currentItem();
    if (m_search) {
        if (m_searchTimer.isActive()) { // Enter right after typing
            m_searchTimer.stop();
            filter(m_edit->text());
            it = m_list->currentItem();
        }
        const int i = it ? it->data(Qt::UserRole + 2).toInt() : -1;
        if (i < 0 || i >= m_results.size())
            return;
        const std::function<void()> go = m_results[i].go;
        hide();
        go();
        return;
    }
    QAction *a = it ? qobject_cast<QAction *>(it->data(Qt::UserRole).value<QObject *>()) : nullptr;
    hide();
    if (a)
        a->trigger();
}

bool CommandPalette::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_edit && e->type() == QEvent::KeyPress) {
        auto *k = static_cast<QKeyEvent *>(e);
        switch (k->key()) {
        case Qt::Key_Escape:
            hide();
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            trigger();
            return true;
        case Qt::Key_Down:
        case Qt::Key_Up: {
            const int n = m_list->count();
            if (n) {
                const int d = k->key() == Qt::Key_Down ? 1 : -1;
                m_list->setCurrentRow((m_list->currentRow() + d + n) % n);
            }
            return true;
        }
        default:
            break;
        }
    }
    if (o == m_edit && e->type() == QEvent::FocusOut)
        hide();
    return QFrame::eventFilter(o, e);
}
