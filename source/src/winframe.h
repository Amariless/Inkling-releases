// Native frame integration for Windows: keeps Aero Snap, Snap Layouts,
// shadows, rounded corners and minimise/maximise animations on a window that
// draws its own title bar. On other platforms these are no-ops.
#pragma once

#include <QByteArray>
#include <QPoint>
#include <functional>

class QWidget;
class TitleButton;

namespace winframe {
void setup(QWidget *w);
// `hit` maps a window-local point to 0 = client, 1 = caption, 2 = maximise button.
bool handle(QWidget *w, const QByteArray &type, void *message, qintptr *result,
            const std::function<int(const QPoint &)> &hit, TitleButton *maxButton);
} // namespace winframe
