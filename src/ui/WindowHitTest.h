#pragma once

#include <Windows.h>

// 检测鼠标物理屏幕坐标是否落在顶层窗口的 8 方向缩放边框或四角内
// 返回标准 Win32 HitTest 码：
// HTLEFT, HTRIGHT, HTTOP, HTBOTTOM, HTTOPLEFT, HTTOPRIGHT, HTBOTTOMLEFT, HTBOTTOMRIGHT,
// 或 HTCLIENT（客户区）, HTNOWHERE（窗口外）
inline int HitTestWindowBorder(HWND hTopLevel, POINT pt)
{
    if (!hTopLevel || !::IsWindow(hTopLevel) || ::IsZoomed(hTopLevel) || ::IsIconic(hTopLevel))
        return HTCLIENT;

    RECT rc;
    if (!::GetWindowRect(hTopLevel, &rc))
        return HTCLIENT;

    // 不在窗口外接矩形内
    if (pt.x < rc.left || pt.x >= rc.right || pt.y < rc.top || pt.y >= rc.bottom)
        return HTNOWHERE;

    const int border = 6;   // 边缘缩放边框厚度（6 物理像素，既容易抓取又不会侵入交互控件）
    const int corner = 16;  // 四角缩放判定厚度（16 物理像素，角部更容易命中斜向缩放）

    bool onLeft   = (pt.x < rc.left + border);
    bool onRight  = (pt.x >= rc.right - border);
    bool onTop    = (pt.y < rc.top + border);
    bool onBottom = (pt.y >= rc.bottom - border);

    bool inLeftCorner   = (pt.x < rc.left + corner);
    bool inRightCorner  = (pt.x >= rc.right - corner);
    bool inTopCorner    = (pt.y < rc.top + corner);
    bool inBottomCorner = (pt.y >= rc.bottom - corner);

    // 四个角优先判定（角部判定区域放宽到 16px，但必须靠近任一边缘）
    if (inLeftCorner && inTopCorner && (onLeft || onTop))
        return HTTOPLEFT;
    if (inRightCorner && inTopCorner && (onRight || onTop))
        return HTTOPRIGHT;
    if (inLeftCorner && inBottomCorner && (onLeft || onBottom))
        return HTBOTTOMLEFT;
    if (inRightCorner && inBottomCorner && (onRight || onBottom))
        return HTBOTTOMRIGHT;

    // 四条边判定
    if (onLeft)   return HTLEFT;
    if (onRight)  return HTRIGHT;
    if (onTop)    return HTTOP;
    if (onBottom) return HTBOTTOM;

    return HTCLIENT;
}

// 根据 HitTest 码返回对应的 Win32 调整大小鼠标光标
inline LPCTSTR GetResizeCursor(int hitTest)
{
    switch (hitTest)
    {
    case HTLEFT:
    case HTRIGHT:
        return IDC_SIZEWE;
    case HTTOP:
    case HTBOTTOM:
        return IDC_SIZENS;
    case HTTOPLEFT:
    case HTBOTTOMRIGHT:
        return IDC_SIZENWSE;
    case HTTOPRIGHT:
    case HTBOTTOMLEFT:
        return IDC_SIZENESW;
    default:
        return nullptr;
    }
}
