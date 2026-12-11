#include "framedialog.h"
#include "header.h"
#include "theme.h"
#include "winframe.h"

#include <QBoxLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QWindow>

namespace frame {

static bool g_edgeCursor = false;

void clearEdgeCursor()
{
    if (g_edgeCursor) {
        QGuiApplication::restoreOverrideCursor();
        g_edgeCursor = false;
    }
}

bool handleEdge(QWidget *top, QWidget *w, QMouseEvent *e)
{
    if (!top->property("inklingResizable").toBool() || top->isMaximized() || top->isFullScreen() || !top->windowHandle()) {
        clearEdgeCursor();
        return false;
    }
    const QPoint p = w->mapTo(top, e->position().toPoint());
    constexpr int m = 6;
    Qt::Edges edges;
    if (p.x() < m)
        edges |= Qt::LeftEdge;
    if (p.x() >= top->width() - m)
        edges |= Qt::RightEdge;
    if (p.y() < m - 2)
        edges |= Qt::TopEdge;
    if (p.y() >= top->height() - m)
        edges |= Qt::BottomEdge;
    if (e->type() == QEvent::MouseMove && e->buttons() == Qt::NoButton) {
        if (!edges) {
            clearEdgeCursor();
            return false;
        }
        Qt::CursorShape shape = Qt::SizeHorCursor;
        if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge))
            shape = Qt::SizeFDiagCursor;
        else if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge))
            shape = Qt::SizeBDiagCursor;
        else if (edges & (Qt::TopEdge | Qt::BottomEdge))
            shape = Qt::SizeVerCursor;
        if (g_edgeCursor)
            QGuiApplication::changeOverrideCursor(shape);
        else
            QGuiApplication::setOverrideCursor(shape);
        g_edgeCursor = true;
        return false;
    }
    if (e->type() == QEvent::MouseButtonPress && e->button() == Qt::LeftButton && edges) {
        clearEdgeCursor();
        top->windowHandle()->startSystemResize(edges);
        return true;
    }
    return false;
}

} // namespace frame

// ---------------------------------------------------------------------------

DialogTitleBar::DialogTitleBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(34);
    m_title = new QLabel(this);
    m_title->setAttribute(Qt::WA_TransparentForMouseEvents);
    QFont f = m_title->font();
    f.setPointSizeF(f.pointSizeF() * 0.95);
    m_title->setFont(f);
    m_close = new TitleButton(TitleButton::Close, this);
    connect(m_close, &QAbstractButton::clicked, this, [this] { window()->close(); });
    auto *h = new QHBoxLayout(this);
    h->setContentsMargins(14, 0, 0, 0);
    h->setSpacing(0);
    h->addWidget(m_title, 1);
    h->addWidget(m_close);
}

void DialogTitleBar::setTitle(const QString &t)
{
    m_title->setText(t);
}

bool DialogTitleBar::isCaption(const QPoint &pos) const
{
    return rect().contains(pos) && !m_close->geometry().contains(pos);
}

void DialogTitleBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), theme::current().chrome);
    p.fillRect(QRect(0, height() - 1, width(), 1), theme::current().border);
}

void DialogTitleBar::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && window()->windowHandle()) {
        window()->windowHandle()->startSystemMove();
        return;
    }
    QWidget::mousePressEvent(e);
}

// ---------------------------------------------------------------------------

FramedDialog::FramedDialog(QWidget *parent, bool resizable)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint)
{
    setProperty("inklingResizable", resizable);
    setAttribute(Qt::WA_AlwaysShowToolTips);
    m_bar = new DialogTitleBar(this);
    m_body = new QWidget(this);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(1, 1, 1, 1);
    v->setSpacing(0);
    v->addWidget(m_bar);
    v->addWidget(m_body, 1);
}

void FramedDialog::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), theme::current().surface);
    p.setPen(theme::current().border);
    p.drawRect(rect().adjusted(0, 0, -1, -1));
}

void FramedDialog::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::WindowTitleChange)
        m_bar->setTitle(windowTitle());
    QDialog::changeEvent(e);
}

void FramedDialog::showEvent(QShowEvent *e)
{
    QDialog::showEvent(e);
    if (!m_frameReady) {
        m_frameReady = true;
        winframe::setup(this);
    }
}

bool FramedDialog::nativeEvent(const QByteArray &type, void *message, qintptr *result)
{
    auto hit = [this](const QPoint &local) { return m_bar->isCaption(m_bar->mapFrom(this, local)) ? 1 : 0; };
    if (winframe::handle(this, type, message, result, hit, nullptr))
        return true;
    return QDialog::nativeEvent(type, message, result);
}
