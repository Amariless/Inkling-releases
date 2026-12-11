#include "icons.h"

#include <QFont>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <cmath>

namespace icons {

namespace {
QHash<QString, QIcon> &cache()
{
    static QHash<QString, QIcon> c;
    return c;
}

void text(QPainter *p, const QRectF &r, const QString &s, bool bold, bool italic, bool strike, qreal scale = 0.78)
{
    QFont f = QGuiApplication::font();
    f.setPixelSize(qMax(6, int(r.height() * scale)));
    f.setBold(bold);
    f.setItalic(italic);
    f.setStrikeOut(strike);
    p->setFont(f);
    p->drawText(r, Qt::AlignCenter, s);
}
} // namespace

void paint(QPainter *p, Icon id, const QRectF &r, const QColor &color)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->translate(r.topLeft());
    const qreal s = r.width() / 16.0;
    p->scale(s, s);
    QPen pen(color, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p->setPen(pen);
    p->setBrush(Qt::NoBrush);
    const QRectF unit(0, 0, 16, 16);

    switch (id) {
    case Icon::Close:
        p->drawLine(QPointF(4.5, 4.5), QPointF(11.5, 11.5));
        p->drawLine(QPointF(11.5, 4.5), QPointF(4.5, 11.5));
        break;
    case Icon::Minimize:
        p->drawLine(QPointF(3.5, 8), QPointF(12.5, 8));
        break;
    case Icon::Maximize:
        p->drawRoundedRect(QRectF(3.5, 3.5, 9, 9), 1.5, 1.5);
        break;
    case Icon::Restore:
        p->drawRoundedRect(QRectF(3.5, 5.5, 7, 7), 1.2, 1.2);
        p->drawPolyline(QPolygonF({QPointF(5.5, 3.5), QPointF(11, 3.5), QPointF(12.5, 5), QPointF(12.5, 10.5)}));
        break;
    case Icon::Plus:
        p->drawLine(QPointF(8, 3.5), QPointF(8, 12.5));
        p->drawLine(QPointF(3.5, 8), QPointF(12.5, 8));
        break;
    case Icon::Pin: {
        QPainterPath path;
        path.moveTo(6, 2.5);
        path.lineTo(10, 2.5);
        path.lineTo(9.5, 7);
        path.lineTo(11.5, 9);
        path.lineTo(4.5, 9);
        path.lineTo(6.5, 7);
        path.closeSubpath();
        p->drawPath(path);
        p->drawLine(QPointF(8, 9), QPointF(8, 13.5));
        break;
    }
    case Icon::ChevronUp:
        p->drawPolyline(QPolygonF({QPointF(4, 10), QPointF(8, 6), QPointF(12, 10)}));
        break;
    case Icon::ChevronDown:
        p->drawPolyline(QPolygonF({QPointF(4, 6), QPointF(8, 10), QPointF(12, 6)}));
        break;
    case Icon::ChevronRight:
        p->drawPolyline(QPolygonF({QPointF(6, 4), QPointF(10, 8), QPointF(6, 12)}));
        break;
    case Icon::ChevronLeft:
        p->drawPolyline(QPolygonF({QPointF(10, 4), QPointF(6, 8), QPointF(10, 12)}));
        break;
    case Icon::Search:
        p->drawEllipse(QRectF(3, 3, 7.5, 7.5));
        p->drawLine(QPointF(9.5, 9.5), QPointF(13, 13));
        break;
    case Icon::Replace:
        p->drawPolyline(QPolygonF({QPointF(3, 6), QPointF(3, 4), QPointF(11, 4)}));
        p->drawPolyline(QPolygonF({QPointF(9, 2), QPointF(11, 4), QPointF(9, 6)}));
        p->drawPolyline(QPolygonF({QPointF(13, 10), QPointF(13, 12), QPointF(5, 12)}));
        p->drawPolyline(QPolygonF({QPointF(7, 10), QPointF(5, 12), QPointF(7, 14)}));
        break;
    case Icon::Bold:
        text(p, unit, QStringLiteral("B"), true, false, false);
        break;
    case Icon::Italic:
        text(p, unit, QStringLiteral("I"), false, true, false);
        break;
    case Icon::Strike:
        text(p, unit, QStringLiteral("S"), false, false, true);
        break;
    case Icon::Code:
        p->drawPolyline(QPolygonF({QPointF(5.5, 4.5), QPointF(2.5, 8), QPointF(5.5, 11.5)}));
        p->drawPolyline(QPolygonF({QPointF(10.5, 4.5), QPointF(13.5, 8), QPointF(10.5, 11.5)}));
        p->drawLine(QPointF(9, 3.5), QPointF(7, 12.5));
        break;
    case Icon::Link: {
        p->drawRoundedRect(QRectF(1.8, 5.8, 6.8, 4.4), 2.2, 2.2);
        p->drawRoundedRect(QRectF(7.4, 5.8, 6.8, 4.4), 2.2, 2.2);
        break;
    }
    case Icon::ListBullet:
    case Icon::ListNumber:
    case Icon::ListTask:
        for (int i = 0; i < 3; ++i) {
            const qreal y = 4 + i * 4;
            p->drawLine(QPointF(7, y), QPointF(13.5, y));
            if (id == Icon::ListBullet) {
                p->setBrush(color);
                p->drawEllipse(QPointF(3.5, y), 0.9, 0.9);
                p->setBrush(Qt::NoBrush);
            } else if (id == Icon::ListTask) {
                p->drawRect(QRectF(2.3, y - 1.4, 2.8, 2.8));
            } else {
                QFont f = QGuiApplication::font();
                f.setPixelSize(4);
                f.setBold(true);
                p->setFont(f);
                p->drawText(QRectF(1, y - 2.5, 5, 5), Qt::AlignCenter, QString::number(i + 1));
            }
        }
        break;
    case Icon::Quote:
        p->setPen(QPen(color, 2.2, Qt::SolidLine, Qt::RoundCap));
        p->drawLine(QPointF(3.5, 3.5), QPointF(3.5, 12.5));
        p->setPen(pen);
        p->drawLine(QPointF(7, 5), QPointF(13, 5));
        p->drawLine(QPointF(7, 8), QPointF(13, 8));
        p->drawLine(QPointF(7, 11), QPointF(11, 11));
        break;
    case Icon::CodeBlock:
        p->drawRoundedRect(QRectF(2, 2.5, 12, 11), 2, 2);
        p->drawPolyline(QPolygonF({QPointF(6, 6), QPointF(4.5, 8), QPointF(6, 10)}));
        p->drawPolyline(QPolygonF({QPointF(10, 6), QPointF(11.5, 8), QPointF(10, 10)}));
        break;
    case Icon::Rule:
        p->drawLine(QPointF(2, 8), QPointF(14, 8));
        p->setPen(QPen(color, 1, Qt::DotLine));
        p->drawLine(QPointF(4, 4), QPointF(12, 4));
        p->drawLine(QPointF(4, 12), QPointF(12, 12));
        break;
    case Icon::ClearFormat:
        text(p, QRectF(0, 0, 12, 14), QStringLiteral("T"), false, false, false, 0.8);
        p->drawLine(QPointF(9.5, 10), QPointF(14, 14.5));
        p->drawLine(QPointF(14, 10), QPointF(9.5, 14.5));
        break;
    case Icon::Outline:
        p->drawLine(QPointF(2.5, 4), QPointF(13.5, 4));
        p->drawLine(QPointF(5, 8), QPointF(13.5, 8));
        p->drawLine(QPointF(7.5, 12), QPointF(13.5, 12));
        break;
    case Icon::MatchCase:
        text(p, unit, QStringLiteral("Aa"), false, false, false, 0.62);
        break;
    case Icon::WholeWord:
        text(p, QRectF(0, -1, 16, 14), QStringLiteral("ab"), false, false, false, 0.62);
        p->drawPolyline(QPolygonF({QPointF(2.5, 11.5), QPointF(2.5, 13.5), QPointF(13.5, 13.5), QPointF(13.5, 11.5)}));
        break;
    case Icon::Regex:
        text(p, unit, QStringLiteral(".*"), true, false, false, 0.75);
        break;
    case Icon::Dot:
        p->setPen(Qt::NoPen);
        p->setBrush(color);
        p->drawEllipse(QPointF(8, 8), 3.6, 3.6);
        break;
    case Icon::Ring:
        p->drawEllipse(QPointF(8, 8), 3.4, 3.4);
        break;
    case Icon::NewFile:
    case Icon::Pdf: {
        QPainterPath doc;
        doc.moveTo(4, 2.5);
        doc.lineTo(9.5, 2.5);
        doc.lineTo(12.5, 5.5);
        doc.lineTo(12.5, 13.5);
        doc.lineTo(4, 13.5);
        doc.closeSubpath();
        p->drawPath(doc);
        p->drawPolyline(QPolygonF({QPointF(9.5, 2.5), QPointF(9.5, 5.5), QPointF(12.5, 5.5)}));
        if (id == Icon::NewFile) {
            p->drawLine(QPointF(8.2, 7.5), QPointF(8.2, 11.5));
            p->drawLine(QPointF(6.2, 9.5), QPointF(10.2, 9.5));
        } else {
            QFont f = QGuiApplication::font();
            f.setPixelSize(4);
            f.setBold(true);
            p->setFont(f);
            p->drawText(QRectF(3.5, 7, 9.5, 6), Qt::AlignCenter, QStringLiteral("PDF"));
        }
        break;
    }
    case Icon::NewWindow:
    case Icon::Window:
        p->drawRoundedRect(QRectF(2.5, 3.5, 11, 9), 1.5, 1.5);
        p->drawLine(QPointF(2.5, 6), QPointF(13.5, 6));
        if (id == Icon::NewWindow) {
            p->drawLine(QPointF(8, 7.8), QPointF(8, 11));
            p->drawLine(QPointF(6.4, 9.4), QPointF(9.6, 9.4));
        }
        break;
    case Icon::Open:
    case Icon::Folder: {
        QPainterPath f;
        f.moveTo(2.5, 12.5);
        f.lineTo(2.5, 4);
        f.lineTo(6, 4);
        f.lineTo(7.5, 5.5);
        f.lineTo(13.5, 5.5);
        f.lineTo(13.5, 12.5);
        f.closeSubpath();
        p->drawPath(f);
        if (id == Icon::Open)
            p->drawPolyline(QPolygonF({QPointF(6.5, 9.5), QPointF(8, 8), QPointF(9.5, 9.5)}));
        break;
    }
    case Icon::Save:
    case Icon::SaveAs:
    case Icon::SaveAll: {
        const qreal o = id == Icon::SaveAll ? 1.5 : 0;
        QPainterPath f;
        f.moveTo(3 + o, 2.5);
        f.lineTo(10.5, 2.5);
        f.lineTo(13, 5);
        f.lineTo(13, 13.5 - o);
        f.lineTo(3 + o, 13.5 - o);
        f.closeSubpath();
        p->drawPath(f);
        p->drawRect(QRectF(5.5 + o, 2.5, 4.5, 3));
        p->drawRect(QRectF(5 + o, 8.5, 6 - o, 5 - o));
        if (id == Icon::SaveAll)
            p->drawPolyline(QPolygonF({QPointF(1.5, 4.5), QPointF(1.5, 14.5), QPointF(11.5, 14.5)}));
        if (id == Icon::SaveAs) {
            p->setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap));
            p->drawLine(QPointF(10.5, 14.5), QPointF(14.5, 10.5));
        }
        break;
    }
    case Icon::Reload:
        p->drawArc(QRectF(3, 3, 10, 10), 30 * 16, 290 * 16);
        p->drawPolyline(QPolygonF({QPointF(13.2, 2.8), QPointF(13.2, 6.3), QPointF(9.8, 6.3)}));
        break;
    case Icon::Rename: {
        p->drawLine(QPointF(3, 13), QPointF(5.5, 12.5));
        QPainterPath pen2;
        pen2.moveTo(3, 13);
        pen2.lineTo(3.5, 10.5);
        pen2.lineTo(10.5, 3.5);
        pen2.lineTo(12.5, 5.5);
        pen2.lineTo(5.5, 12.5);
        pen2.closeSubpath();
        p->drawPath(pen2);
        break;
    }
    case Icon::History:
        p->drawEllipse(QPointF(8, 8), 5.5, 5.5);
        p->drawPolyline(QPolygonF({QPointF(8, 5), QPointF(8, 8), QPointF(10.2, 9.5)}));
        break;
    case Icon::Print:
        p->drawRect(QRectF(5, 2.5, 6, 3.5));
        p->drawRoundedRect(QRectF(2.5, 6, 11, 5.5), 1.2, 1.2);
        p->drawRect(QRectF(5, 9.5, 6, 4));
        break;
    case Icon::CopyPath:
    case Icon::Copy:
    case Icon::Duplicate:
        p->drawRoundedRect(QRectF(5.5, 5.5, 8, 8), 1.5, 1.5);
        p->drawPolyline(QPolygonF({QPointF(3.5, 10.5), QPointF(2.5, 10.5), QPointF(2.5, 2.5), QPointF(10.5, 2.5), QPointF(10.5, 3.5)}));
        if (id == Icon::Duplicate) {
            p->drawLine(QPointF(9.5, 7.5), QPointF(9.5, 11.5));
            p->drawLine(QPointF(7.5, 9.5), QPointF(11.5, 9.5));
        }
        break;
    case Icon::Quit:
        p->drawArc(QRectF(3, 3.5, 10, 10), 120 * 16, 300 * 16);
        p->drawLine(QPointF(8, 2), QPointF(8, 7.5));
        break;
    case Icon::Undo:
    case Icon::Redo: {
        p->save();
        if (id == Icon::Redo) {
            p->translate(16, 0);
            p->scale(-1, 1);
        }
        QPainterPath a;
        a.moveTo(4, 7);
        a.lineTo(10, 7);
        a.cubicTo(14, 7, 14, 13, 10, 13);
        a.lineTo(6, 13);
        p->drawPath(a);
        p->drawPolyline(QPolygonF({QPointF(6.5, 4.5), QPointF(4, 7), QPointF(6.5, 9.5)}));
        p->restore();
        break;
    }
    case Icon::Cut:
        p->drawEllipse(QPointF(4.5, 11.5), 2, 2);
        p->drawEllipse(QPointF(11.5, 11.5), 2, 2);
        p->drawLine(QPointF(6, 10), QPointF(11.5, 2.5));
        p->drawLine(QPointF(10, 10), QPointF(4.5, 2.5));
        break;
    case Icon::Paste:
    case Icon::PastePlain:
        p->drawRoundedRect(QRectF(3, 3.5, 10, 10.5), 1.5, 1.5);
        p->drawRoundedRect(QRectF(5.5, 2, 5, 3), 1, 1);
        if (id == Icon::PastePlain) {
            QFont f = QGuiApplication::font();
            f.setPixelSize(6);
            p->setFont(f);
            p->drawText(QRectF(3, 6, 10, 7.5), Qt::AlignCenter, QStringLiteral("T"));
        }
        break;
    case Icon::SelectAll:
        p->setPen(QPen(color, 1.2, Qt::DashLine));
        p->drawRect(QRectF(2.5, 2.5, 11, 11));
        p->setPen(pen);
        p->drawLine(QPointF(5.5, 6), QPointF(10.5, 6));
        p->drawLine(QPointF(5.5, 10), QPointF(10.5, 10));
        break;
    case Icon::ArrowUp:
    case Icon::ArrowDown: {
        p->save();
        if (id == Icon::ArrowDown) {
            p->translate(0, 16);
            p->scale(1, -1);
        }
        p->drawLine(QPointF(8, 13), QPointF(8, 3.5));
        p->drawPolyline(QPolygonF({QPointF(4.5, 7), QPointF(8, 3.5), QPointF(11.5, 7)}));
        p->restore();
        break;
    }
    case Icon::GotoLine:
        p->drawLine(QPointF(2.5, 4), QPointF(13.5, 4));
        p->drawLine(QPointF(2.5, 12), QPointF(13.5, 12));
        p->drawLine(QPointF(6, 8), QPointF(13.5, 8));
        p->drawPolyline(QPolygonF({QPointF(2.5, 6.2), QPointF(4.3, 8), QPointF(2.5, 9.8)}));
        break;
    case Icon::Trash:
        p->drawLine(QPointF(2.5, 4.5), QPointF(13.5, 4.5));
        p->drawPolyline(QPolygonF({QPointF(6, 4.5), QPointF(6, 2.5), QPointF(10, 2.5), QPointF(10, 4.5)}));
        p->drawPolyline(QPolygonF({QPointF(4, 4.5), QPointF(4.8, 13.5), QPointF(11.2, 13.5), QPointF(12, 4.5)}));
        break;
    case Icon::Sort:
        p->drawLine(QPointF(2.5, 4), QPointF(8.5, 4));
        p->drawLine(QPointF(2.5, 8), QPointF(7, 8));
        p->drawLine(QPointF(2.5, 12), QPointF(5.5, 12));
        p->drawLine(QPointF(12, 3), QPointF(12, 13));
        p->drawPolyline(QPolygonF({QPointF(10, 11), QPointF(12, 13), QPointF(14, 11)}));
        break;
    case Icon::Case:
        text(p, unit, QStringLiteral("Aa"), true, false, false, 0.62);
        break;
    case Icon::Calendar:
        p->drawRoundedRect(QRectF(2.5, 3.5, 11, 10), 1.5, 1.5);
        p->drawLine(QPointF(2.5, 6.5), QPointF(13.5, 6.5));
        p->drawLine(QPointF(5.5, 2), QPointF(5.5, 4.5));
        p->drawLine(QPointF(10.5, 2), QPointF(10.5, 4.5));
        p->setBrush(color);
        p->drawEllipse(QPointF(6, 9.5), 0.6, 0.6);
        p->drawEllipse(QPointF(8.5, 9.5), 0.6, 0.6);
        p->drawEllipse(QPointF(11, 9.5), 0.6, 0.6);
        break;
    case Icon::Gear: {
        p->drawEllipse(QPointF(8, 8), 2, 2);
        QPainterPath g;
        for (int i = 0; i < 8; ++i) {
            const qreal a0 = (i * 45 - 10) * M_PI / 180, a1 = (i * 45 + 10) * M_PI / 180;
            const qreal b0 = (i * 45 + 22.5 - 12) * M_PI / 180, b1 = (i * 45 + 22.5 + 12) * M_PI / 180;
            auto pt = [](qreal a, qreal r) { return QPointF(8 + r * std::cos(a), 8 + r * std::sin(a)); };
            if (i == 0)
                g.moveTo(pt(a0, 6));
            g.lineTo(pt(a0, 6));
            g.lineTo(pt(a1, 6));
            g.lineTo(pt(b0, 4.4));
            g.lineTo(pt(b1, 4.4));
        }
        g.closeSubpath();
        p->drawPath(g);
        break;
    }
    case Icon::Heading:
        text(p, unit, QStringLiteral("H"), true, false, false, 0.8);
        break;
    case Icon::Paragraph:
        text(p, unit, QStringLiteral("¶"), false, false, false, 0.85);
        break;
    case Icon::Indent:
    case Icon::Outdent:
        p->drawLine(QPointF(7, 4), QPointF(13.5, 4));
        p->drawLine(QPointF(7, 8), QPointF(13.5, 8));
        p->drawLine(QPointF(7, 12), QPointF(13.5, 12));
        if (id == Icon::Indent)
            p->drawPolyline(QPolygonF({QPointF(2.5, 5.8), QPointF(4.7, 8), QPointF(2.5, 10.2)}));
        else
            p->drawPolyline(QPolygonF({QPointF(4.7, 5.8), QPointF(2.5, 8), QPointF(4.7, 10.2)}));
        break;
    case Icon::ZoomIn:
    case Icon::ZoomOut:
    case Icon::ZoomReset:
        p->drawEllipse(QRectF(2.5, 2.5, 8.5, 8.5));
        p->drawLine(QPointF(10, 10), QPointF(13.5, 13.5));
        if (id != Icon::ZoomReset)
            p->drawLine(QPointF(4.8, 6.75), QPointF(8.7, 6.75));
        if (id == Icon::ZoomIn)
            p->drawLine(QPointF(6.75, 4.8), QPointF(6.75, 8.7));
        if (id == Icon::ZoomReset)
            text(p, QRectF(2.5, 2.5, 8.5, 8.5), QStringLiteral("1"), true, false, false, 0.75);
        break;
    case Icon::Wrap:
        p->drawLine(QPointF(2.5, 4), QPointF(13.5, 4));
        p->drawLine(QPointF(2.5, 12), QPointF(6, 12));
        p->drawPolyline(QPolygonF({QPointF(2.5, 8), QPointF(11.5, 8)}));
        p->drawArc(QRectF(9.5, 8, 4, 4), 90 * 16, -180 * 16);
        p->drawPolyline(QPolygonF({QPointF(9.5, 10.5), QPointF(8, 12), QPointF(9.5, 13.5)}));
        break;
    case Icon::LayoutCentered: // a page with a narrow column of text in the middle
        p->drawRoundedRect(QRectF(1.5, 2.5, 13, 11), 2, 2);
        p->drawLine(QPointF(5.5, 5.7), QPointF(10.5, 5.7));
        p->drawLine(QPointF(5.5, 8), QPointF(10.5, 8));
        p->drawLine(QPointF(5.5, 10.3), QPointF(9, 10.3));
        break;
    case Icon::LineNumbers: // a short column of digits beside lines of text
        text(p, QRectF(0.5, 1.5, 5, 5), QStringLiteral("1"), false, false, false, 0.95);
        text(p, QRectF(0.5, 9.5, 5, 5), QStringLiteral("2"), false, false, false, 0.95);
        p->drawLine(QPointF(7.5, 4), QPointF(14.5, 4));
        p->drawLine(QPointF(7.5, 12), QPointF(12.5, 12));
        break;
    case Icon::Table:
        p->drawRoundedRect(QRectF(1.5, 2.5, 13, 11), 1.5, 1.5);
        p->drawLine(QPointF(1.5, 6.2), QPointF(14.5, 6.2));
        p->drawLine(QPointF(1.5, 9.9), QPointF(14.5, 9.9));
        p->drawLine(QPointF(6.2, 2.5), QPointF(6.2, 13.5));
        p->drawLine(QPointF(10.4, 6.2), QPointF(10.4, 13.5));
        break;
    case Icon::Image: { // a picture: frame, sun and hill
        p->drawRoundedRect(QRectF(1.5, 2.5, 13, 11), 1.5, 1.5);
        p->drawEllipse(QPointF(5.5, 6), 1.3, 1.3);
        p->drawPolyline(QPolygonF({QPointF(1.8, 12.5), QPointF(6.5, 8.5), QPointF(9, 10.5), QPointF(11.5, 8), QPointF(14.2, 10.5)}));
        break;
    }
    case Icon::Update: // an arrow down into a tray
        p->drawLine(QPointF(8, 2), QPointF(8, 10));
        p->drawPolyline(QPolygonF({QPointF(4.8, 7), QPointF(8, 10.2), QPointF(11.2, 7)}));
        p->drawPolyline(QPolygonF({QPointF(2.5, 10.5), QPointF(2.5, 13.5), QPointF(13.5, 13.5), QPointF(13.5, 10.5)}));
        break;
    case Icon::LayoutFull: // a page with an arrow reaching both edges
        p->drawRoundedRect(QRectF(1.5, 2.5, 13, 11), 2, 2);
        p->drawLine(QPointF(4, 8), QPointF(12, 8));
        p->drawPolyline(QPolygonF({QPointF(6, 6), QPointF(4, 8), QPointF(6, 10)}));
        p->drawPolyline(QPolygonF({QPointF(10, 6), QPointF(12, 8), QPointF(10, 10)}));
        break;
    case Icon::Fullscreen:
        p->drawPolyline(QPolygonF({QPointF(2.5, 6), QPointF(2.5, 2.5), QPointF(6, 2.5)}));
        p->drawPolyline(QPolygonF({QPointF(10, 2.5), QPointF(13.5, 2.5), QPointF(13.5, 6)}));
        p->drawPolyline(QPolygonF({QPointF(13.5, 10), QPointF(13.5, 13.5), QPointF(10, 13.5)}));
        p->drawPolyline(QPolygonF({QPointF(6, 13.5), QPointF(2.5, 13.5), QPointF(2.5, 10)}));
        break;
    case Icon::Focus:
        p->drawEllipse(QPointF(8, 8), 5.5, 5.5);
        p->drawEllipse(QPointF(8, 8), 2.5, 2.5);
        break;
    case Icon::Terminal:
        p->drawRoundedRect(QRectF(2, 3, 12, 10), 1.5, 1.5);
        p->drawPolyline(QPolygonF({QPointF(4.5, 6), QPointF(6.8, 8), QPointF(4.5, 10)}));
        p->drawLine(QPointF(8, 10.5), QPointF(11.5, 10.5));
        break;
    case Icon::Keyboard:
        p->drawRoundedRect(QRectF(1.5, 4, 13, 8), 1.5, 1.5);
        for (int i = 0; i < 4; ++i)
            p->drawPoint(QPointF(4.5 + i * 2.3, 6.8));
        p->drawLine(QPointF(5, 9.5), QPointF(11, 9.5));
        break;
    case Icon::Info:
        p->drawEllipse(QPointF(8, 8), 5.8, 5.8);
        p->drawLine(QPointF(8, 7.3), QPointF(8, 11));
        p->setBrush(color);
        p->drawEllipse(QPointF(8, 5), 0.5, 0.5);
        break;
    case Icon::Theme: {
        p->drawEllipse(QPointF(8, 8), 5.5, 5.5);
        QPainterPath half;
        half.moveTo(8, 2.5);
        half.arcTo(QRectF(2.5, 2.5, 11, 11), 90, 180);
        half.closeSubpath();
        p->setBrush(color);
        p->drawPath(half);
        break;
    }
    case Icon::Markdown:
        p->drawRoundedRect(QRectF(1.5, 4, 13, 8), 1.5, 1.5);
        p->drawPolyline(QPolygonF({QPointF(3.8, 10), QPointF(3.8, 6), QPointF(5.6, 8), QPointF(7.4, 6), QPointF(7.4, 10)}));
        p->drawLine(QPointF(11, 6), QPointF(11, 10));
        p->drawPolyline(QPolygonF({QPointF(9.5, 8.5), QPointF(11, 10), QPointF(12.5, 8.5)}));
        break;
    case Icon::TabNext:
    case Icon::TabPrev:
        p->drawRoundedRect(QRectF(2, 4, 12, 9), 1.5, 1.5);
        p->drawLine(QPointF(2, 6.5), QPointF(8, 6.5));
        if (id == Icon::TabNext)
            p->drawPolyline(QPolygonF({QPointF(7.5, 8), QPointF(9.5, 10), QPointF(7.5, 12)}));
        else
            p->drawPolyline(QPolygonF({QPointF(9.5, 8), QPointF(7.5, 10), QPointF(9.5, 12)}));
        break;
    case Icon::Menu:
        p->drawLine(QPointF(3, 4.5), QPointF(13, 4.5));
        p->drawLine(QPointF(3, 8), QPointF(13, 8));
        p->drawLine(QPointF(3, 11.5), QPointF(13, 11.5));
        break;
    }
    p->restore();
}

QIcon get(Icon id, const QColor &color, int size)
{
    const QString key = QString::number(int(id)) + u'/' + color.name(QColor::HexArgb) + u'/' + QString::number(size);
    auto it = cache().constFind(key);
    if (it != cache().cend())
        return *it;
    QIcon icon;
    for (qreal dpr : {1.0, 2.0}) {
        QPixmap pm(QSize(size, size) * dpr);
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, id, QRectF(0, 0, size, size), color);
        p.end();
        icon.addPixmap(pm);
    }
    cache().insert(key, icon);
    return icon;
}

void clearCache()
{
    cache().clear();
}

QIcon appIcon()
{
    static QIcon icon = [] {
        QIcon i;
        for (int s : {16, 32, 48, 64, 128, 256})
            i.addFile(QStringLiteral(":/icons/inkling-%1.png").arg(s), QSize(s, s));
        return i;
    }();
    return icon;
}

} // namespace icons
