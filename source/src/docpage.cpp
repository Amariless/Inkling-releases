#include "docpage.h"
#include "app.h"
#include "document.h"
#include "editor.h"
#include "icons.h"
#include "theme.h"

#include <QBoxLayout>
#include <QCoreApplication>
#include <QLabel>
#include <QPushButton>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>

DocPage::DocPage(Document *doc, QWidget *parent)
    : QWidget(parent)
    , m_doc(doc)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    m_banner = new QWidget(this);
    m_banner->setObjectName(QStringLiteral("Banner"));
    m_banner->setAttribute(Qt::WA_StyledBackground);
    auto *bl = new QHBoxLayout(m_banner);
    bl->setContentsMargins(14, 6, 8, 6);
    bl->setSpacing(8);
    m_bannerText = new QLabel(m_banner);
    m_bannerText->setWordWrap(true);
    bl->addWidget(m_bannerText, 1);
    m_bannerButtons = new QHBoxLayout;
    m_bannerButtons->setSpacing(6);
    bl->addLayout(m_bannerButtons);
    auto *close = new QToolButton(m_banner);
    close->setIcon(icons::get(Icon::Close, theme::current().text));
    close->setAutoRaise(true);
    close->setToolTip(QCoreApplication::translate("Inkling", "Close"));
    connect(close, &QToolButton::clicked, this, &DocPage::hideBanner);
    bl->addWidget(close);
    m_banner->hide();
    m_layout->addWidget(m_banner);

    connect(doc, &Document::documentReplaced, this, [this] {
        if (!m_editor)
            return;
        saveViewState();
        delete m_editor;
        m_editor = nullptr;
        createEditor();
    });
}

DocPage::~DocPage()
{
    saveViewState();
}

Editor *DocPage::ensureEditor()
{
    if (m_editor || !m_doc)
        return m_editor;
    if (!inkApp()->ensureLoaded(m_doc, this))
        return nullptr;
    if (!m_editor)
        createEditor();
    return m_editor;
}

void DocPage::createEditor()
{
    QTextDocument *td = m_doc->text();
    if (!td)
        return;
    Editor *e = m_doc->mode == Document::Mode::Rich ? static_cast<Editor *>(new RichEditor(td, this))
                                                     : static_cast<Editor *>(new PlainEditor(td, this));
    m_editor = e;
    e->applyConfig(inkApp()->editorConfig());
    e->setZoom(m_doc->zoom);
    m_layout->addWidget(e->widget(), 1);
    restoreViewState();
    Q_EMIT editorCreated(e);
}

void DocPage::restoreViewState()
{
    QTextDocument *td = m_doc->text();
    const int max = td->characterCount() - 1;
    QTextCursor c(td);
    c.setPosition(qBound(0, m_doc->anchorPos, max));
    c.setPosition(qBound(0, m_doc->cursorPos, max), QTextCursor::KeepAnchor);
    m_editor->setTextCursor(c);
    const int scroll = m_doc->scrollPos;
    QPointer<DocPage> self(this);
    QTimer::singleShot(0, this, [self, scroll] {
        if (self && self->m_editor) {
            if (scroll > 0)
                self->m_editor->setScrollValue(scroll);
            else
                self->m_editor->ensureCursorVisible();
        }
    });
}

void DocPage::saveViewState()
{
    if (!m_editor || !m_doc)
        return;
    const QTextCursor c = m_editor->textCursor();
    m_doc->cursorPos = c.position();
    m_doc->anchorPos = c.anchor();
    m_doc->scrollPos = m_editor->scrollValue();
    m_doc->zoom = m_editor->zoom();
}

void DocPage::showBanner(const QString &text, const QList<Action> &actions)
{
    m_bannerText->setText(text);
    while (QLayoutItem *it = m_bannerButtons->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    for (const Action &a : actions) {
        auto *b = new QPushButton(a.first, m_banner);
        const auto fn = a.second;
        connect(b, &QPushButton::clicked, this, [this, fn] {
            hideBanner();
            fn();
        });
        m_bannerButtons->addWidget(b);
    }
    m_banner->show();
}

void DocPage::hideBanner()
{
    m_banner->hide();
}

bool DocPage::bannerVisible() const
{
    return m_banner->isVisible();
}
