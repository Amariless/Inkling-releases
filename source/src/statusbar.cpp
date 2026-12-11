#include "statusbar.h"

#include <QBoxLayout>
#include <QLabel>
#include <QMouseEvent>

namespace {
constexpr int kStepPx = 14; // pointer travel per 10% of zoom
}

ZoomButton::ZoomButton(QWidget *parent)
    : QToolButton(parent)
{
    setCursor(Qt::SizeVerCursor);
}

void ZoomButton::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_startY = int(e->globalPosition().y());
        m_applied = 0;
        m_dragging = false;
        setDown(true);
        return;
    }
    QToolButton::mousePressEvent(e);
}

void ZoomButton::mouseMoveEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton))
        return;
    const int dy = m_startY - int(e->globalPosition().y());
    if (qAbs(dy) > 3)
        m_dragging = true;
    const int steps = dy / kStepPx;
    if (steps != m_applied) {
        Q_EMIT stepRequested(steps - m_applied);
        m_applied = steps;
    }
}

void ZoomButton::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) {
        QToolButton::mouseReleaseEvent(e);
        return;
    }
    setDown(false);
    if (!m_dragging)
        Q_EMIT resetRequested();
    m_dragging = false;
}

// ---------------------------------------------------------------------------

StatusBar::StatusBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("StatusBar"));
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(28);
    auto *h = new QHBoxLayout(this);
    h->setContentsMargins(14, 1, 8, 1);
    h->setSpacing(2);
    m_pos = label();
    m_counts = label();
    m_layout = button();
    m_layout->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_layout->setIconSize(QSize(16, 16));
    m_mode = button();
    m_enc = button();
    m_eol = button();
    m_zoom = new ZoomButton(this);
    m_zoom->setFocusPolicy(Qt::NoFocus);
    m_zoom->setFont(m_mode->font());
    m_zoom->setMinimumWidth(52);
    h->addWidget(m_pos);
    h->addSpacing(18);
    h->addWidget(m_counts);
    h->addStretch(1);
    h->addWidget(m_layout);
    h->addWidget(m_mode);
    h->addWidget(m_enc);
    h->addWidget(m_eol);
    h->addWidget(m_zoom);
}

QLabel *StatusBar::label()
{
    auto *l = new QLabel(this);
    l->setObjectName(QStringLiteral("Hint"));
    QFont f = l->font();
    f.setPointSizeF(f.pointSizeF() * 0.92);
    l->setFont(f);
    return l;
}

QToolButton *StatusBar::button()
{
    auto *b = new QToolButton(this);
    b->setFocusPolicy(Qt::NoFocus);
    b->setPopupMode(QToolButton::InstantPopup);
    b->setToolButtonStyle(Qt::ToolButtonTextOnly);
    b->setCursor(Qt::PointingHandCursor);
    QFont f = b->font();
    f.setPointSizeF(f.pointSizeF() * 0.92);
    b->setFont(f);
    return b;
}
