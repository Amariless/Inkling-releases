#include "historydialog.h"
#include "document.h"
#include "mdcodec.h"
#include "textops.h"
#include "theme.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QFontDatabase>
#include <QTextBlock>
#include <QTextCursor>
#include <QClipboard>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QGuiApplication>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QSplitter>
#include <QTextEdit>

HistoryDialog::HistoryDialog(Session *session, Document *doc, QWidget *parent)
    : FramedDialog(parent, true)
    , m_session(session)
    , m_doc(doc)
{
    setWindowTitle(tr("Version history: %1").arg(doc->displayName()));
    resize(860, 560);

    m_list = new QListWidget(body());
    m_list->setMinimumWidth(220);
    m_preview = new QTextEdit(body());
    m_preview->setReadOnly(true);
    m_preview->document()->setDocumentMargin(18);

    auto *split = new QSplitter(body());
    split->addWidget(m_list);
    split->addWidget(m_preview);
    split->setStretchFactor(1, 1);

    auto *hint = new QLabel(tr("Inkling keeps a copy every few minutes while you write and every time you save. "
                               "Restoring can be undone with Ctrl+Z."), body());
    hint->setObjectName(QStringLiteral("Hint"));
    hint->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, body());
    QPushButton *restore = buttons->addButton(tr("Restore this version"), QDialogButtonBox::AcceptRole);
    QPushButton *copy = buttons->addButton(tr("Copy"), QDialogButtonBox::ActionRole);
    restore->setDefault(true);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(restore, &QPushButton::clicked, this, [this] {
        if (!m_current.isNull()) {
            Q_EMIT restoreRequested(m_current);
            accept();
        }
    });
    connect(copy, &QPushButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(m_current); });

    m_compare = new QCheckBox(tr("Show what changed since this version"), body());
    m_summary = new QLabel(body());
    m_summary->setObjectName(QStringLiteral("Hint"));
    connect(m_compare, &QCheckBox::toggled, this, [this] { showSnapshot(m_row); });
    auto *compareRow = new QHBoxLayout;
    compareRow->addWidget(m_compare);
    compareRow->addStretch(1);
    compareRow->addWidget(m_summary);

    auto *v = new QVBoxLayout(body());
    v->setContentsMargins(14, 10, 14, 12);
    v->addWidget(hint);
    v->addLayout(compareRow);
    v->addWidget(split, 1);
    v->addWidget(buttons);

    m_snaps = session->history(doc->id());
    const QLocale loc;
    for (const Session::Snapshot &s : m_snaps) {
        const QDateTime dt = QDateTime::fromMSecsSinceEpoch(s.ms);
        auto *it = new QListWidgetItem(loc.toString(dt, QLocale::ShortFormat) + QStringLiteral("\n")
                                       + tr("%1 KB").arg(QString::number(s.size / 1024.0, 'f', 1)), m_list);
        it->setSizeHint(QSize(0, 46));
    }
    if (m_snaps.isEmpty()) {
        auto *it = new QListWidgetItem(tr("No saved versions yet."), m_list);
        it->setFlags(Qt::NoItemFlags);
        restore->setEnabled(false);
        copy->setEnabled(false);
    }
    connect(m_list, &QListWidget::currentRowChanged, this, &HistoryDialog::showSnapshot);
    if (!m_snaps.isEmpty())
        m_list->setCurrentRow(0);
}

void HistoryDialog::showSnapshot(int row)
{
    if (row < 0 || row >= m_snaps.size())
        return;
    m_row = row;
    m_current = m_session->readSnapshot(m_doc->id(), m_snaps[row]);
    m_summary->clear();
    if (m_compare->isChecked()) {
        showChanges();
        return;
    }
    if (m_snaps[row].file.endsWith(QStringLiteral(".md"))) {
        md::Style st;
        st.monoFamilies = {QStringLiteral("monospace")};
        md::load(m_preview->document(), m_current, st);
    } else {
        m_preview->setPlainText(m_current);
    }
}

// The saved version against the text as it is now, line by line: removed
// lines in red, added ones in green, long unchanged stretches folded.
void HistoryDialog::showChanges()
{
    auto lines = [](QString t) {
        t.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        if (t.endsWith(u'\n'))
            t.chop(1);
        return t.isEmpty() ? QStringList() : t.split(u'\n');
    };
    const QList<ops::DiffLine> diff = ops::diffLines(lines(m_current), lines(m_doc->contentText()));

    QTextDocument *td = m_preview->document();
    td->clear();
    const Theme &pal = theme::current();
    QTextCharFormat plain;
    plain.setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    plain.setForeground(pal.text);
    QTextCharFormat muted = plain;
    muted.setForeground(pal.muted);
    QTextBlockFormat same, added, removed, fold;
    added.setBackground(theme::mix(pal.editor, QColor(0x2e, 0xa0, 0x43), 0.22));
    removed.setBackground(theme::mix(pal.editor, QColor(0xd7, 0x3a, 0x49), 0.22));
    fold.setTopMargin(4);
    fold.setBottomMargin(4);

    constexpr int context = 3;
    QTextCursor c(td);
    bool first = true;
    auto line = [&](const QTextBlockFormat &bf, const QTextCharFormat &cf, const QString &text) {
        if (first)
            c.setBlockFormat(bf);
        else
            c.insertBlock(bf);
        first = false;
        c.setCharFormat(cf);
        c.insertText(text, cf);
    };
    int plus = 0, minus = 0;
    const qsizetype n = diff.size();
    for (qsizetype i = 0; i < n;) {
        if (diff[i].kind != ops::DiffLine::Same) {
            const bool add = diff[i].kind == ops::DiffLine::Added;
            (add ? plus : minus)++;
            line(add ? added : removed, plain, (add ? QStringLiteral("+ ") : QStringLiteral("\u2212 ")) + diff[i].text);
            ++i;
            continue;
        }
        qsizetype j = i;
        while (j < n && diff[j].kind == ops::DiffLine::Same)
            ++j;
        // Keep a few lines around each change; fold the rest.
        const qsizetype keepHead = i == 0 ? 0 : context, keepTail = j == n ? 0 : context;
        if (j - i > keepHead + keepTail + 1) {
            for (qsizetype k = i; k < i + keepHead; ++k)
                line(same, plain, QStringLiteral("  ") + diff[k].text);
            line(fold, muted, QStringLiteral("  \u22EF ") + tr("%1 unchanged lines").arg(j - i - keepHead - keepTail)); // always two or more
            for (qsizetype k = j - keepTail; k < j; ++k)
                line(same, plain, QStringLiteral("  ") + diff[k].text);
        } else {
            for (qsizetype k = i; k < j; ++k)
                line(same, plain, QStringLiteral("  ") + diff[k].text);
        }
        i = j;
    }
    if (plus == 0 && minus == 0) {
        td->clear();
        QTextCursor(td).insertText(tr("This version is the same as the current text."), muted);
    }
    m_summary->setText(tr("%1 added, %2 removed").arg(QStringLiteral("+%1").arg(plus), QStringLiteral("\u2212%1").arg(minus)));
    m_preview->moveCursor(QTextCursor::Start);
}
