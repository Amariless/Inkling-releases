#include "winframe.h"
#include "header.h"

#include <QWidget>

#ifdef Q_OS_WIN
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

namespace winframe {

void setup(QWidget *w)
{
    HWND hwnd = reinterpret_cast<HWND>(w->winId());
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_THICKFRAME | WS_CAPTION | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_SYSMENU);
    const MARGINS margins = {1, 1, 1, 1};
    DwmExtendFrameIntoClientArea(hwnd, &margins);
    const DWORD round = 2; // DWMWCP_ROUND, ignored before Windows 11
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static int frameThickness(HWND hwnd)
{
    const UINT dpi = GetDpiForWindow(hwnd);
    return GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

bool handle(QWidget *w, const QByteArray &type, void *message, qintptr *result,
            const std::function<int(const QPoint &)> &hit, TitleButton *maxButton)
{
    if (type != "windows_generic_MSG")
        return false;
    MSG *msg = static_cast<MSG *>(message);
    switch (msg->message) {
    case WM_NCCALCSIZE:
        if (msg->wParam) {
            // The whole window is client area; when maximised Windows makes the
            // window larger than the screen by the frame size, so trim it back.
            if (IsZoomed(msg->hwnd)) {
                auto *p = reinterpret_cast<NCCALCSIZE_PARAMS *>(msg->lParam);
                const int f = frameThickness(msg->hwnd);
                p->rgrc[0].left += f;
                p->rgrc[0].top += f;
                p->rgrc[0].right -= f;
                p->rgrc[0].bottom -= f;
            }
            *result = 0;
            return true;
        }
        break;
    case WM_NCHITTEST: {
        RECT wr;
        GetWindowRect(msg->hwnd, &wr);
        const POINT pt{GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam)};
        if (!IsZoomed(msg->hwnd) && !w->isFullScreen() && w->property("inklingResizable").toBool()) {
            const int b = frameThickness(msg->hwnd);
            const bool left = pt.x < wr.left + b, right = pt.x >= wr.right - b;
            const bool top = pt.y < wr.top + b, bottom = pt.y >= wr.bottom - b;
            if (top && left) { *result = HTTOPLEFT; return true; }
            if (top && right) { *result = HTTOPRIGHT; return true; }
            if (bottom && left) { *result = HTBOTTOMLEFT; return true; }
            if (bottom && right) { *result = HTBOTTOMRIGHT; return true; }
            if (left) { *result = HTLEFT; return true; }
            if (right) { *result = HTRIGHT; return true; }
            if (top) { *result = HTTOP; return true; }
            if (bottom) { *result = HTBOTTOM; return true; }
        }
        const qreal dpr = w->devicePixelRatioF();
        const QPoint local(int((pt.x - wr.left) / dpr), int((pt.y - wr.top) / dpr));
        switch (hit(local)) {
        case 1: *result = HTCAPTION; return true;
        case 2: *result = HTMAXBUTTON; return true;
        default: *result = HTCLIENT; return true;
        }
    }
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (msg->wParam == HTMAXBUTTON) {
            *result = 0;
            return true;
        }
        break;
    case WM_NCLBUTTONUP:
        if (msg->wParam == HTMAXBUTTON) {
            w->isMaximized() ? w->showNormal() : w->showMaximized();
            *result = 0;
            return true;
        }
        break;
    case WM_NCMOUSEMOVE:
        if (maxButton)
            maxButton->setNcHover(msg->wParam == HTMAXBUTTON);
        break;
    case WM_NCMOUSELEAVE:
    case WM_MOUSELEAVE:
        if (maxButton)
            maxButton->setNcHover(false);
        break;
    default:
        break;
    }
    return false;
}

} // namespace winframe

#else

namespace winframe {
void setup(QWidget *) {}
bool handle(QWidget *, const QByteArray &, void *, qintptr *, const std::function<int(const QPoint &)> &, TitleButton *)
{
    return false;
}
} // namespace winframe

#endif
