// Custom window chrome: title row (menu, centred title, window buttons) and
// tab row. Empty areas move the window; on Windows they are reported to the
// OS as caption so Aero Snap keeps working.
#pragma once

#include <QAbstractButton>
#include <QWidget>

class QMenuBar;
class QToolButton;
class TabBar;

class TitleButton : public QAbstractButton
{
    Q_OBJECT
public:
    enum Kind { Minimize, Maximize, Close };
    TitleButton(Kind kind, QWidget *parent);
    void setMaximized(bool m);
    bool showsRestore() const { return m_max; }
    void setNcHover(bool h);
    QSize sizeHint() const override { return {46, 34}; }

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }

private:
    Kind m_kind;
    bool m_max = false;
    bool m_ncHover = false;
};

class DragArea : public QWidget
{
    Q_OBJECT
public:
    explicit DragArea(QWidget *parent, bool paintsTitle);
    void setTitle(const QString &t);
    void setPixmap(const QPixmap &pm);

Q_SIGNALS:
    void doubleClicked();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private:
    bool m_paintsTitle;
    bool m_pressed = false;
    QPoint m_pressPos;
    QString m_title;
    QPixmap m_pixmap;
};

class Header : public QWidget
{
    Q_OBJECT
public:
    explicit Header(QWidget *parent);

    QMenuBar *menuBar() const { return m_menu; }
    TabBar *tabBar() const { return m_tabs; }
    QToolButton *newTabButton() const { return m_newTab; }
    QToolButton *updateButton() const { return m_update; }
    TitleButton *maxButton() const { return m_max; }
    DragArea *titleArea() const { return m_title; }
    DragArea *tabArea() const { return m_tabSpace; }
    void setTitle(const QString &t);
    void setMaximized(bool m);
    void setTabsVisible(bool v);
    void updateIcons();
    // Tooltips and screen reader names of the window buttons.
    void retranslate();
    // 0 = client, 1 = caption, 2 = maximize button (Windows hit testing).
    int hitTest(const QPoint &posInHeader) const;

Q_SIGNALS:
    void minimizeRequested();
    void maximizeRequested();
    void closeRequested();

protected:
    void paintEvent(QPaintEvent *) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QMenuBar *m_menu;
    TabBar *m_tabs;
    class TabStrip *m_strip;
    QToolButton *m_newTab;
    QToolButton *m_update;
    TitleButton *m_min, *m_max, *m_close;
    DragArea *m_title, *m_tabSpace;
    QWidget *m_tabRow;
    DragArea *m_icon;
};
