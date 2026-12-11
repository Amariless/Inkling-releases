// Custom painted tab strip with live reordering and tear-off detection.
#pragma once

#include <QTabBar>
#include <QTimer>

class Document;
class QVariantAnimation;

class TabBar : public QTabBar
{
    Q_OBJECT
public:
    explicit TabBar(QWidget *parent = nullptr);

    Document *docAt(int index) const;
    int indexOf(const Document *d) const;
    void setDropIndex(int index);
    int dropIndexAt(const QPoint &pos) const;
    // Room the strip may take before it starts to scroll.
    void setAvailableWidth(int width);
    bool isDraggingTab() const { return m_dragging; }

Q_SIGNALS:
    void tearOff(Document *doc);
    void renameRequested(int index);
    void contextMenuRequested(int index, const QPoint &globalPos);
    void widthsChanged();   // the tabs' sizes or number changed

protected:
    QSize tabSizeHint(int index) const override;
    QSize minimumTabSizeHint(int index) const override;
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void tabInserted(int index) override;
    void tabRemoved(int index) override;
    void tabLayoutChange() override;

private:
    int naturalWidth(int index) const;
    int capWidth() const;
    void relayout();
    void freezeWidths();
    QRect closeRect(int index) const;
    bool closeVisible(int index) const;
    void paintTab(class QPainter &p, int index, const QRect &r) const;
    void resetDrag();

    int m_hover = -1;
    bool m_hoverClose = false;
    int m_pressClose = -1;
    int m_middle = -1;
    int m_dragIndex = -1;
    QPoint m_pressPos;
    bool m_dragging = false;
    int m_dragOffset = 0;
    int m_dropIndex = -1;
    int m_available = 0;
    int m_frozenCap = 0;
};

// Holds the tab bar at its full width and scrolls it when the tabs do not
// fit: with the wheel or touchpad, by dragging a tab to an edge, or with the
// buttons that appear over a faded edge on the side where tabs are hidden.
class TabStrip : public QWidget
{
    Q_OBJECT
public:
    explicit TabStrip(QWidget *parent = nullptr);

    TabBar *tabBar() const { return m_bar; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    int offset() const { return m_offset; }
    int maxOffset() const;
    // Scrolls by dx pixels (positive: towards the last tab).
    void scrollBy(int dx, bool animated = true);
    void ensureVisible(int index, bool animated = true);

protected:
    bool event(QEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;

private:
    void place();
    void setOffset(int x);
    void scrollTo(int target, bool animated);
    void updateEdges();

    TabBar *m_bar;
    class QAbstractButton *m_left, *m_right;
    QVariantAnimation *m_anim;
    int m_offset = 0;
    int m_target = 0;
    int m_dragDir = 0;        // -1/+1 while a dragged tab is held at an edge
    QTimer m_dragScroll;
    QTimer m_relayout;
};
