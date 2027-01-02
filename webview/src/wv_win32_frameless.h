#pragma once

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace zwv {
namespace win32 {

// Computes Win32 GWL_STYLE for both decorated and frameless windows while keeping
// WS_THICKFRAME / WS_MAXIMIZEBOX whenever `resizable` is enabled so Aero Snap
// and native edge resize work in frameless windows too.
inline LONG_PTR computeWindowStyle(LONG_PTR currentStyle, bool frameless, bool resizable) {
    LONG_PTR style = currentStyle;
    if (frameless) {
        style &= ~(WS_CAPTION | WS_OVERLAPPED);
        style |= WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU;
    } else {
        style &= ~WS_POPUP;
        style |= WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    }
    if (resizable) {
        style |= WS_THICKFRAME | WS_MAXIMIZEBOX;
    } else {
        style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
    }
    return style;
}

// Computes MINMAXINFO ptMaxPosition / ptMaxSize constrained to `rcWork` so maximizing
// a frameless window never covers the Windows taskbar.
inline void computeWorkAreaMaxBounds(const RECT& rcMonitor, const RECT& rcWork,
                                     POINT& outMaxPos, POINT& outMaxSize) {
    outMaxPos.x  = rcWork.left   - rcMonitor.left;
    outMaxPos.y  = rcWork.top    - rcMonitor.top;
    outMaxSize.x = rcWork.right  - rcWork.left;
    outMaxSize.y = rcWork.bottom - rcWork.top;
}

// Hit-tests screen coordinates `(x, y)` against the outer `border` pixels of `winRect`
// for native edge/corner resizing on frameless windows.
inline LRESULT framelessEdgeHitTest(LONG x, LONG y, const RECT& winRect, int border) {
    if (border <= 0) return HTCLIENT;
    bool onLeft   = (x >= winRect.left   && x <  winRect.left   + border);
    bool onRight  = (x <= winRect.right  && x >= winRect.right  - border);
    bool onTop    = (y >= winRect.top    && y <  winRect.top    + border);
    bool onBottom = (y <= winRect.bottom && y >= winRect.bottom - border);

    if (onTop    && onLeft)  return HTTOPLEFT;
    if (onTop    && onRight) return HTTOPRIGHT;
    if (onBottom && onLeft)  return HTBOTTOMLEFT;
    if (onBottom && onRight) return HTBOTTOMRIGHT;
    if (onLeft)              return HTLEFT;
    if (onRight)             return HTRIGHT;
    if (onTop)               return HTTOP;
    if (onBottom)            return HTBOTTOM;
    return HTCLIENT;
}

} // namespace win32
} // namespace zwv

#endif // _WIN32
