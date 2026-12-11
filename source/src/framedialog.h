// Dialog with the same custom chrome as the main window: a slim title bar
// with the window title and a close button, a 1px border, and (optionally)
// resize handles. Every secondary window of the app derives from it.
#pragma once

#include <QDialog>

class QLabel;
class TitleButton;

namespace frame {
// Shared by every frameless top-level: resize cursor and system resize near
// the edges (Linux; Windows uses native hit testing).
bool handleEdge(QWidget *top, QWidget *w, class QMouseEvent *e);
void clearEdgeCursor();
} // namespace frame

class DialogTitleBar : public QWidget
{
    Q_OBJECT
public:
    explicit DialogTitleBar(QWidget *parent);
    void setTitle(const QString &t);
    TitleButton *closeButton() const { return m_close; }
    bool isCaption(const QPoint &pos) const;

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;

private:
    QLabel *m_title;
    TitleButton *m_close;
};

class FramedDialog : public QDialog
{
    Q_OBJECT
public:
    explicit FramedDialog(QWidget *parent, bool resizable = false);
    // Put the dialog's content here (it has no layout yet).
    QWidget *body() const { return m_body; }

protected:
    void paintEvent(QPaintEvent *) override;
    void changeEvent(QEvent *e) override;
    void showEvent(QShowEvent *e) override;
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;

private:
    DialogTitleBar *m_bar;
    QWidget *m_body;
    bool m_frameReady = false;
};
