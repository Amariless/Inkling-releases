#include "header.h"
#include "icons.h"
#include "tabbar.h"
#include "theme.h"

#include <QBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <QWindow>

// ---------------------------------------------------------------------------

TitleButton::TitleButton(Kind kind, QWidget *parent)
    : QAbstractButton(parent)
    , m_kind(kind)
{
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void TitleButton::setMaximized(bool m)
{
    m_max = m;
    update();
}

void TitleButton::setNcHover(bool h)
{
    if (h != m_ncHover) {
        m_ncHover = h;
        update();
    }
}

void TitleButton::paintEvent(QPaintEvent *)
{
    const Theme &t = theme::current();
    QPainter p(this);
    const bool hov = underMouse() || m_ncHover;
    QColor fg = t.text;
    if (hov || isDown()) {
        QColor bg = t.hover();
        if (m_kind == Close) {
            bg = QColor(0xe8, 0x11, 0x23);
            fg = Qt::white;
            if (isDown())
                bg = bg.darker(115);
        } else if (isDown()) {
            bg.setAlphaF(bg.alphaF() * 1.8);
        }
        p.fillRect(rect(), bg);
    }
    const Icon ic = m_kind == Close ? Icon::Close : m_kind == Minimize ? Icon::Minimize : (m_max ? Icon::Restore : Icon::Maximize);
    const QRectF r(width() / 2.0 - 7, height() / 2.0 - 7, 14, 14);
    icons::paint(&p, ic, r, fg);
}

// ---------------------------------------------------------------------------

DragArea::DragArea(QWidget *parent, bool paintsTitle)
    : QWidget(parent)
    , m_paintsTitle(paintsTitle)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setMinimumWidth(24);
}

void DragArea::setTitle(const QString &t)
{
    if (t != m_title) {
        m_title = t;
        update();
    }
}

void DragArea::setPixmap(const QPixmap &pm)
{
    m_pixmap = pm;
    update();
}

void DragArea::paintEvent(QPaintEvent *)
{
    if (!m_pixmap.isNull()) {
        QPainter p(this);
        const QSize s = m_pixmap.deviceIndependentSize().toSize();
        p.drawPixmap((width() - s.width()) / 2, (height() - s.height()) / 2, m_pixmap);
    }
    if (!m_paintsTitle || m_title.isEmpty())
        return;
    QPainter p(this);
    QFont f = font();
    f.setPointSizeF(f.pointSizeF() * 0.95);
    p.setFont(f);
    const QFontMetrics fm(f);
    const int avail = width() - 16;
    const QString text = fm.elidedText(m_title, Qt::ElideMiddle, avail);
    const int tw = fm.horizontalAdvance(text);
    // Centre on the whole header, not just on this widget.
    const QWidget *h = parentWidget();
    int x = h->width() / 2 - tw / 2 - this->x();
    x = qBound(8, x, qMax(8, width() - tw - 8));
    p.setPen(theme::current().muted);
    p.drawText(QRect(x, 0, tw + 2, height()), Qt::AlignVCenter | Qt::AlignLeft, text);
}

void DragArea::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_pressed = true;
        m_pressPos = e->position().toPoint();
        e->accept();
        return;
    }
    QWidget::mousePressEvent(e);
}

void DragArea::mouseMoveEvent(QMouseEvent *e)
{
    // Starting the move only once the pointer travels keeps double clicks working.
    if (m_pressed && (e->buttons() & Qt::LeftButton)
        && (e->position().toPoint() - m_pressPos).manhattanLength() > 3 && window()->windowHandle()) {
        m_pressed = false;
        window()->windowHandle()->startSystemMove();
    }
}

void DragArea::mouseReleaseEvent(QMouseEvent *)
{
    m_pressed = false;
}

void DragArea::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton)
        Q_EMIT doubleClicked();
}

// ---------------------------------------------------------------------------

Header::Header(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("Header"));

    m_icon = new DragArea(this, false);
    m_icon->setPixmap(icons::appIcon().pixmap(18, 18));
    m_icon->setFixedSize(24, 34);
    m_icon->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    m_menu = new QMenuBar(this);
    m_menu->setNativeMenuBar(false);
    m_menu->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    m_title = new DragArea(this, true);
    m_update = new QToolButton(this);
    m_update->setObjectName(QStringLiteral("UpdateNotice"));
    m_update->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_update->setIconSize(QSize(14, 14));
    m_update->setFocusPolicy(Qt::NoFocus);
    m_update->setCursor(Qt::PointingHandCursor);
    m_update->hide();
    m_min = new TitleButton(TitleButton::Minimize, this);
    m_max = new TitleButton(TitleButton::Maximize, this);
    m_close = new TitleButton(TitleButton::Close, this);
    connect(m_min, &QAbstractButton::clicked, this, &Header::minimizeRequested);
    connect(m_max, &QAbstractButton::clicked, this, &Header::maximizeRequested);
    connect(m_close, &QAbstractButton::clicked, this, &Header::closeRequested);
    connect(m_title, &DragArea::doubleClicked, this, &Header::maximizeRequested);
    connect(m_icon, &DragArea::doubleClicked, this, &Header::maximizeRequested);

    auto *titleRow = new QHBoxLayout;
    titleRow->setContentsMargins(10, 0, 0, 0);
    titleRow->setSpacing(4);
    titleRow->addWidget(m_icon);
    titleRow->addWidget(m_menu, 0, Qt::AlignVCenter);
    titleRow->addWidget(m_title, 1);
    titleRow->addWidget(m_update, 0, Qt::AlignVCenter);
    titleRow->addSpacing(6);
    titleRow->addWidget(m_min);
    titleRow->addWidget(m_max);
    titleRow->addWidget(m_close);

    m_tabRow = new QWidget(this);
    m_strip = new TabStrip(m_tabRow);
    m_tabs = m_strip->tabBar();
    m_newTab = new QToolButton(m_tabRow);
    m_newTab->setFixedSize(30, 30);
    m_newTab->setFocusPolicy(Qt::NoFocus);
    m_tabSpace = new DragArea(m_tabRow, false);
    auto *tabRow = new QHBoxLayout(m_tabRow);
    tabRow->setContentsMargins(6, 0, 6, 0);
    tabRow->setSpacing(2);
    tabRow->addWidget(m_strip, 0, Qt::AlignBottom);
    tabRow->addWidget(m_newTab, 0, Qt::AlignVCenter);
    tabRow->addWidget(m_tabSpace, 1);
    m_tabRow->setFixedHeight(40);
    m_tabRow->installEventFilter(this);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    v->addLayout(titleRow);
    v->addWidget(m_tabRow);
    updateIcons();
}

void Header::updateIcons()
{
    m_newTab->setIcon(icons::get(Icon::Plus, theme::current().text));
    m_update->setIcon(icons::get(Icon::Update, theme::current().accent));
    update();
}

void Header::setTitle(const QString &t)
{
    m_title->setTitle(t);
}

void Header::setMaximized(bool m)
{
    m_max->setMaximized(m);
    retranslate();
}

void Header::retranslate()
{
    const QList<QPair<QAbstractButton *, QString>> buttons = {
        {m_min, tr("Minimize")},
        {m_max, m_max->showsRestore() ? tr("Restore window") : tr("Maximize")},
        {m_close, tr("Close")},
    };
    for (const auto &[b, text] : buttons) {
        b->setToolTip(text);
        b->setAccessibleName(text);
    }
}

void Header::setTabsVisible(bool v)
{
    m_tabRow->setVisible(v);
}

int Header::hitTest(const QPoint &pos) const
{
    QWidget *child = childAt(pos);
    if (!child || child == m_title || child == m_tabSpace || child == m_icon || child == m_tabRow || child == m_strip)
        return 1;
    if (child == m_max)
        return 2;
    return 0;
}

bool Header::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_tabRow && e->type() == QEvent::Resize) {
        // Everything in the row but the tabs: margins, spacing, the + button
        // and a strip of free space left to drag the window by.
        const QMargins m = m_tabRow->layout()->contentsMargins();
        const int spacing = m_tabRow->layout()->spacing();
        m_tabs->setAvailableWidth(m_tabRow->width() - m.left() - m.right() - 2 * spacing - m_newTab->width()
                                  - m_tabSpace->minimumWidth());
    }
    return QWidget::eventFilter(o, e);
}

void Header::paintEvent(QPaintEvent *)
{
    const Theme &t = theme::current();
    QPainter p(this);
    p.fillRect(rect(), t.chrome);
    if (m_tabRow->isVisible())
        p.fillRect(QRect(0, height() - 1, width(), 1), t.border);
}
