#pragma once

#include <QToolButton>
#include <QWidget>

class QLabel;

// Click resets the zoom; press and drag up or down to change it in steps.
class ZoomButton : public QToolButton
{
    Q_OBJECT
public:
    explicit ZoomButton(QWidget *parent);

Q_SIGNALS:
    void stepRequested(int steps);
    void resetRequested();

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    int m_startY = 0;
    int m_applied = 0;
    bool m_dragging = false;
};

class StatusBar : public QWidget
{
    Q_OBJECT
public:
    explicit StatusBar(QWidget *parent);

    QLabel *position() const { return m_pos; }
    QLabel *counts() const { return m_counts; }
    QToolButton *widthButton() const { return m_layout; }
    QToolButton *mode() const { return m_mode; }
    QToolButton *encoding() const { return m_enc; }
    QToolButton *eol() const { return m_eol; }
    ZoomButton *zoom() const { return m_zoom; }

private:
    QToolButton *button();
    QLabel *label();
    QLabel *m_pos, *m_counts;
    QToolButton *m_layout, *m_mode, *m_enc, *m_eol;
    ZoomButton *m_zoom;
};
