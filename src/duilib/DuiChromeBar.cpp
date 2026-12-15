#include "DuiChromeBar.h"

#include <QResizeEvent>
#include <QShowEvent>
#include <QDebug>
#include <QTimer>
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

// DuiLib 头文件
#include "DuiLib/UIlib.h"
#include "../ui/WindowHitTest.h"

#include <Windows.h>
#include <windowsx.h>
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")

using namespace DuiLib;

// ============================================================
// DuiLib 窗口实现（内部类）
// 负责：加载 chrome.xml、事件分发、标签控件动态构建、标题栏拖拽
// ============================================================
class DuiChromeWindow : public WindowImplBase
{
public:
    explicit DuiChromeWindow(DuiChromeBar* qtOwner)
        : m_qtOwner(qtOwner)
    {
        Gdiplus::GdiplusStartupInput gdiInput;
        Gdiplus::GdiplusStartup(&m_gdiplusToken, &gdiInput, nullptr);
    }

    ~DuiChromeWindow() override
    {
        if (m_gdiplusToken)
        {
            Gdiplus::GdiplusShutdown(m_gdiplusToken);
            m_gdiplusToken = 0;
        }
    }

    LPCTSTR GetWindowClassName() const override { return _T("DuiChromeWindow"); }
    CDuiString GetSkinFile() override { return _T("chrome.xml"); }
    CDuiString GetSkinFolder() override { return _T("skin"); }

    // 皮肤加载完成后调用：缓存控件、设置 MDL2 图标字形、同步 Qt 侧初始状态
    void InitWindow() override
    {
        // Segoe MDL2 Assets 图标字形（XML 解析器不支持数值字符引用，运行时设置）
        setBtnText(_T("btn_new_tab"),   L"\xE710"); // 新建标签 "+"（Segoe MDL2 Add 图标）
        setBtnText(_T("btn_min"),       L"\xE921"); // 最小化
        setBtnText(_T("btn_close"),     L"\xE8BB"); // 关闭
        setMaximized(m_qtOwner->m_maximized);

        setBtnText(_T("btn_back"),      L"\xE72B"); // 后退
        setBtnText(_T("btn_forward"),   L"\xE72A"); // 前进
        setBtnText(_T("btn_reload"),    L"\xE72C"); // 刷新
        setBtnText(_T("btn_home"),      L"\xE80F"); // 主页
        setBtnText(_T("btn_fav_star"),  L"\xE734"); // 地址栏右侧收藏星号

        if (auto* lbl = m_PaintManager.FindControl(_T("icon_search")))
            lbl->SetText(L"\xE721"); // 搜索放大镜

        // 把 Qt 侧先于窗口创建产生的状态同步进来
        rebuildTabs();
        rebuildBookmarks();
        if (!m_qtOwner->m_pendingAddress.isEmpty())
            setAddressText(m_qtOwner->m_pendingAddress);
        setNavEnabled(m_qtOwner->m_pendingNavBack, m_qtOwner->m_pendingNavForward);
        setFavStarState(m_qtOwner->m_pendingFavStar);

        // 记录顶层窗口句柄（拖拽/双击/边缘缩放转发目标）
        m_mainHwnd = ::GetAncestor(reinterpret_cast<HWND>(m_qtOwner->winId()), GA_ROOT);

        // 创建时窗口为 0 尺寸，这里多半直接返回；真正的缩放由首个 WM_SIZE 完成
        applyDpiScale();
    }

    void Notify(TNotifyUI& msg) override
    {
        if (msg.sType == DUI_MSGTYPE_CLICK)
        {
            CDuiString name = msg.pSender->GetName();

            if (name == _T("btn_new_tab"))       { emit m_qtOwner->newTabRequested(); return; }
            if (name == _T("btn_min"))           { emit m_qtOwner->minRequested(); return; }
            if (name == _T("btn_max"))           { emit m_qtOwner->maxRequested(); return; }
            if (name == _T("btn_close"))         { emit m_qtOwner->closeRequested(); return; }
            if (name == _T("btn_back"))          { emit m_qtOwner->navBack(); return; }
            if (name == _T("btn_forward"))       { emit m_qtOwner->navForward(); return; }
            if (name == _T("btn_reload"))        { emit m_qtOwner->navReload(); return; }
            if (name == _T("btn_home"))          { emit m_qtOwner->navHome(); return; }

            if (name == _T("btn_fav_star"))      { emit m_qtOwner->favStarClicked(); return; }

            // 动态书签按钮点击
            if (name.Left(7) == _T("bm_dyn_"))
            {
                int bIndex = _ttoi(name.Mid(7).GetData());
                if (bIndex >= 0 && bIndex < m_qtOwner->m_bookmarks.size())
                {
                    emit m_qtOwner->bookmarkClicked(m_qtOwner->m_bookmarks[bIndex].url);
                    return;
                }
            }

            // 动态标签：tab_<id>、tabt_<id> 或 tabi_<id> 激活，tabx_<id> 关闭
            if (name.Left(5) == _T("tabt_") || name.Left(5) == _T("tabi_") || name.Left(5) == _T("tabx_") || name.Left(4) == _T("tab_"))
            {
                int id = 0;
                if (name.Left(4) == _T("tab_"))
                    id = _ttoi(name.Mid(4).GetData());
                else
                    id = _ttoi(name.Mid(5).GetData());
                int index = m_qtOwner->m_tabIds.indexOf(id);
                if (index >= 0)
                {
                    if (name.Left(5) == _T("tabx_"))
                        emit m_qtOwner->tabCloseRequested(index);
                    else
                        emit m_qtOwner->tabActivated(index);
                }
                return;
            }

            if (name == _T("address_box") || name == _T("icon_search"))
            {
                if (auto* edit = m_PaintManager.FindControl(_T("edit_address")))
                    edit->SetFocus();
                return;
            }
        }
        else if (msg.sType == DUI_MSGTYPE_SETFOCUS)
        {
            if (msg.pSender && msg.pSender->GetName() == _T("edit_address"))
                setAddressBoxFocus(true);
        }
        else if (msg.sType == DUI_MSGTYPE_KILLFOCUS)
        {
            if (msg.pSender && msg.pSender->GetName() == _T("edit_address"))
                setAddressBoxFocus(false);
        }
        else if (msg.sType == DUI_MSGTYPE_RETURN)
        {
            // 地址栏回车
            if (msg.pSender->GetName() == _T("edit_address"))
            {
                CDuiString text = msg.pSender->GetText();
                emit m_qtOwner->urlEntered(QString::fromWCharArray(text.GetData()));
                return;
            }
        }
        else if (msg.sType == DUI_MSGTYPE_MENU)
        {
            if (msg.pSender)
            {
                CDuiString name = msg.pSender->GetName();
                if (name.Left(7) == _T("bm_dyn_"))
                {
                    int bIndex = _ttoi(name.Mid(7).GetData());
                    showBookmarkMenu(bIndex);
                    return;
                }
            }
        }

        WindowImplBase::Notify(msg);
    }

    LRESULT HandleMessage(UINT uMsg, WPARAM wParam, LPARAM lParam) override
    {
        // 快捷键 Ctrl+D 收藏当前网页
        if (uMsg == WM_KEYDOWN && (wParam == 'D' || wParam == 'd'))
        {
            if (::GetKeyState(VK_CONTROL) < 0)
            {
                emit m_qtOwner->favStarClicked();
                return 0;
            }
        }

        // 中键点击书签在新标签页中打开
        if (uMsg == WM_MBUTTONUP)
        {
            POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            CControlUI* pCtrl = m_PaintManager.FindControl(pt);
            if (pCtrl)
            {
                CDuiString name = pCtrl->GetName();
                if (name.Left(7) == _T("bm_dyn_"))
                {
                    int bIndex = _ttoi(name.Mid(7).GetData());
                    if (bIndex >= 0 && bIndex < m_qtOwner->m_bookmarks.size())
                    {
                        emit m_qtOwner->openUrlInNewTab(m_qtOwner->m_bookmarks[bIndex].url);
                        return 0;
                    }
                }
            }
        }

        // 尺寸变化时按实际物理高度重新缩放（先缩放再走基类布局）
        if (uMsg == WM_SIZE)
            applyDpiScale();

        // 边框缩放透传：当鼠标位于顶层窗口缩放边界时，返回 HTTRANSPARENT 交由顶层窗口处理
        if (uMsg == WM_NCHITTEST && m_mainHwnd && !::IsZoomed(m_mainHwnd))
        {
            POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            int ht = HitTestWindowBorder(m_mainHwnd, pt);
            if (ht != HTCLIENT && ht != HTNOWHERE)
                return HTTRANSPARENT;
        }

        // 标签栏空白区：左键拖拽移动窗口，双击切换最大化/还原
        if ((uMsg == WM_LBUTTONDOWN || uMsg == WM_LBUTTONDBLCLK) && m_mainHwnd)
        {
            POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            if (isCaptionHit(pt))
            {
                ::ReleaseCapture();
                if (uMsg == WM_LBUTTONDOWN)
                    ::SendMessage(m_mainHwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                else
                    emit m_qtOwner->maxRequested();
                return 0;
            }
        }
        return WindowImplBase::HandleMessage(uMsg, wParam, lParam);
    }

    // ---------- 供 DuiChromeBar 调用的操作 ----------

// Edge 风格经典自定义标签项：顶部凸圆角、底角经典平滑弧线倒角（外圆角/喇叭口过渡）、抗锯齿矢量填充
class CChromeTabUI : public CHorizontalLayoutUI
{
public:
    CChromeTabUI()
    {
        SetChildVAlign(DT_VCENTER);
    }

    LPCTSTR GetClass() const override { return _T("ChromeTabUI"); }
    LPVOID GetInterface(LPCTSTR pstrName) override
    {
        if (_tcsicmp(pstrName, _T("ChromeTab")) == 0) return this;
        return CHorizontalLayoutUI::GetInterface(pstrName);
    }

    void SetSelected(bool bSelected)
    {
        m_bSelected = bSelected;
        Invalidate();
    }

    bool IsSelected() const { return m_bSelected; }

    void SetScale(double s) { m_scale = s; }

    void PaintBkColor(HDC hDC) override
    {
        RECT rc = m_rcItem;
        Gdiplus::Graphics graphics(hDC);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

        if (m_bSelected)
        {
            // Edge 经典标签页：纯白卡片，顶角柔和凸圆角，底角经典向外平滑弧线倒角（外圆角/喇叭口过渡）
            // 底部平直无缝切入下方白色导航栏，形成浑然一体的现代浏览器视觉
            const float xL = static_cast<float>(rc.left);
            const float xR = static_cast<float>(rc.right);
            const float yT = static_cast<float>(rc.top);
            const float yB = static_cast<float>(rc.bottom);

            const float rT = static_cast<float>(8.0 * m_scale); // 顶角圆角半径
            const float rB = static_cast<float>(9.0 * m_scale); // 底角外扩弧形倒角半径

            Gdiplus::GraphicsPath path;

            // 1. 底左凹圆弧倒角：从 (xL, yB) 平滑向内上方过渡到 (xL + rB, yB - rB)
            // 圆心位于 (xL, yB - rB)，半径 rB，圆包围框 [xL - rB, yB - 2*rB, 2*rB, 2*rB]
            // 从 90度（正下方水平切线）逆时针转到 0度（正右方垂直切线）
            path.AddArc(xL - rB, yB - 2.0f * rB, 2.0f * rB, 2.0f * rB, 90.0f, -90.0f);

            // 2. 左侧垂直边：平滑连接到底左倒角与顶左圆角
            path.AddLine(xL + rB, yB - rB, xL + rB, yT + rT);

            // 3. 顶左凸圆角：圆心 (xL + rB + rT, yT + rT)，从 180度顺时针转到 270度
            path.AddArc(xL + rB, yT, 2.0f * rT, 2.0f * rT, 180.0f, 90.0f);

            // 4. 顶端水平边
            path.AddLine(xL + rB + rT, yT, xR - rB - rT, yT);

            // 5. 顶右凸圆角：圆心 (xR - rB - rT, yT + rT)，从 270度顺时针转到 0度
            path.AddArc(xR - rB - 2.0f * rT, yT, 2.0f * rT, 2.0f * rT, 270.0f, 90.0f);

            // 6. 右侧垂直边
            path.AddLine(xR - rB, yT + rT, xR - rB, yB - rB);

            // 7. 底右凹圆弧倒角：从 (xR - rB, yB - rB) 平滑向下并向右过渡到 (xR, yB)
            // 圆心位于 (xR, yB - rB)，半径 rB，圆包围框 [xR - rB, yB - 2*rB, 2*rB, 2*rB]
            // 从 180度（垂直向下切线）逆时针转到 90度（水平向右切线）
            path.AddArc(xR - rB, yB - 2.0f * rB, 2.0f * rB, 2.0f * rB, 180.0f, -90.0f);

            // 8. 闭合底边：从 (xR, yB) 平直连接回 (xL, yB)
            path.CloseFigure();

            Gdiplus::SolidBrush whiteBrush(Gdiplus::Color(255, 255, 255, 255));
            graphics.FillPath(&whiteBrush, &path);
        }
        else if (m_bHot)
        {
            // 未选中的标签页悬停：浮动圆角胶囊背景（微缩上下边距，呈现 Edge 原生温润悬停反馈）
            const float xL = static_cast<float>(rc.left);
            const float xR = static_cast<float>(rc.right);
            const float yT = static_cast<float>(rc.top);
            const float yB = static_cast<float>(rc.bottom);

            const float padX = static_cast<float>(4.0 * m_scale);
            const float padY = static_cast<float>(3.0 * m_scale);
            const float radius = static_cast<float>(6.0 * m_scale);

            Gdiplus::GraphicsPath hotPath;
            hotPath.AddArc(xL + padX, yT + padY, radius * 2.0f, radius * 2.0f, 180.0f, 90.0f);
            hotPath.AddArc(xR - padX - radius * 2.0f, yT + padY, radius * 2.0f, radius * 2.0f, 270.0f, 90.0f);
            hotPath.AddArc(xR - padX - radius * 2.0f, yB - padY - radius * 2.0f, radius * 2.0f, radius * 2.0f, 0.0f, 90.0f);
            hotPath.AddArc(xL + padX, yB - padY - radius * 2.0f, radius * 2.0f, radius * 2.0f, 90.0f, 90.0f);
            hotPath.CloseFigure();

            Gdiplus::SolidBrush hotBrush(Gdiplus::Color(255, 223, 191, 134)); // #FFDFBF86
            graphics.FillPath(&hotBrush, &hotPath);
        }
    }

    void DoEvent(TEventUI& event) override
    {
        if (event.Type == UIEVENT_MOUSEENTER)
        {
            m_bHot = true;
            Invalidate();
        }
        else if (event.Type == UIEVENT_MOUSELEAVE)
        {
            m_bHot = false;
            Invalidate();
        }
        else if (event.Type == UIEVENT_BUTTONUP)
        {
            if (m_pManager)
                m_pManager->SendNotify(this, DUI_MSGTYPE_CLICK);
            return;
        }
        CHorizontalLayoutUI::DoEvent(event);
    }

private:
    bool m_bSelected = false;
    bool m_bHot = false;
    double m_scale = 1.0;
};

    // 全量重建标签控件（Edge 胶囊卡片风格：包含网页图标、文本与圆角关闭按钮）
    void rebuildTabs()
    {
        auto* tabsLayout = static_cast<CHorizontalLayoutUI*>(
            m_PaintManager.FindControl(_T("tabs_layout")));
        if (!tabsLayout)
            return;

        tabsLayout->RemoveAll();

        // 按当前 DPI 缩放倍率计算标签尺寸（基线为 96dpi 设计值）
        const double s = m_scale;
        const int tabW   = int(210 * s + 0.5);
        const int tabH   = int(35  * s + 0.5); // 仿 Edge 贴底高度（35px，从y=3至y=38底边直接与白色导航栏相接）
        const int iconW  = int(16  * s + 0.5);
        const int closeW = int(20  * s + 0.5);
        const int gap    = int(4   * s + 0.5);
        const int flareR = int(9   * s + 0.5);
        const int leftInset  = flareR + int(3 * s + 0.5);
        const int rightInset = flareR + int(1 * s + 0.5);
        const int childPad   = int(6 * s + 0.5);

        const QVector<int>& ids = m_qtOwner->m_tabIds;
        const QStringList& titles = m_qtOwner->m_tabTitles;
        int current = m_qtOwner->m_currentIndex;

        for (int i = 0; i < ids.size(); ++i)
        {
            wchar_t nameBuf[32];
            bool selected = (i == current);

            auto* tab = new CChromeTabUI;
            swprintf_s(nameBuf, L"tab_%d", ids[i]);
            tab->SetName(nameBuf);
            tab->SetFixedWidth(tabW);
            tab->SetFixedHeight(tabH);
            tab->SetAttribute(_T("valign"), _T("bottom"));

            wchar_t insetBuf[64];
            swprintf_s(insetBuf, L"%d,0,%d,0", leftInset, rightInset);
            tab->SetAttribute(_T("inset"), insetBuf);

            wchar_t padBuf[32];
            swprintf_s(padBuf, L"%d", childPad);
            tab->SetAttribute(_T("childpadding"), padBuf);
            tab->SetSelected(selected);
            tab->SetScale(s);

            // 1. 网页图标（Segoe MDL2 经典 Globe 网页地球图标，清晰高级，与 Edge 完全一致）
            auto* icon = new CButtonUI;
            swprintf_s(nameBuf, L"tabi_%d", ids[i]);
            icon->SetName(nameBuf);
            icon->SetFixedWidth(iconW);
            icon->SetFixedHeight(iconW);
            icon->SetAttribute(_T("font"), _T("1"));
            icon->SetAttribute(_T("align"), _T("center"));
            icon->SetAttribute(_T("bkcolor"), _T("#00000000"));
            icon->SetAttribute(_T("hotbkcolor"), _T("#00000000"));
            icon->SetAttribute(_T("pushedbkcolor"), _T("#00000000"));
            icon->SetAttribute(_T("textcolor"), selected ? _T("#FF2B2B2B") : _T("#FF4A4A4A"));
            icon->SetText(L"\xE774");

            // 2. 标签标题按钮（高度与标签一致，内部文本由 DT_VCENTER 水平基准垂直对齐）
            const int titleW = tabW - leftInset - rightInset - iconW - closeW - (childPad * 2);
            auto* title = new CButtonUI;
            swprintf_s(nameBuf, L"tabt_%d", ids[i]);
            title->SetName(nameBuf);
            title->SetFixedWidth(titleW);
            title->SetFixedHeight(tabH);
            title->SetAttribute(_T("font"), _T("0"));
            title->SetAttribute(_T("align"), _T("left"));
            title->SetAttribute(_T("endellipsis"), _T("true"));
            title->SetTextPadding(CDuiRect(0, 0, int(2 * s + 0.5), 0));
            title->SetAttribute(_T("textcolor"), selected ? _T("#FF111111") : _T("#FF2B2B2B"));
            title->SetAttribute(_T("bkcolor"), _T("#00000000"));
            title->SetAttribute(_T("hotbkcolor"), _T("#00000000"));
            title->SetAttribute(_T("pushedbkcolor"), _T("#00000000"));
            title->SetText(reinterpret_cast<LPCTSTR>(titles[i].utf16()));

            // 3. 关闭按钮（正圆形轻微背景悬停反馈，与图标和标题严格在同一水平线居中）
            auto* close = new CButtonUI;
            swprintf_s(nameBuf, L"tabx_%d", ids[i]);
            close->SetName(nameBuf);
            close->SetFixedWidth(closeW);
            close->SetFixedHeight(closeW);
            close->SetAttribute(_T("align"), _T("center"));
            close->SetAttribute(_T("font"), _T("4"));
            close->SetAttribute(_T("textcolor"), selected ? _T("#FF4A4A4A") : _T("#FF5A5A5A"));
            close->SetAttribute(_T("hottextcolor"), _T("#FF000000"));
            close->SetAttribute(_T("pushedtextcolor"), _T("#FF000000"));
            close->SetAttribute(_T("bkcolor"), _T("#00000000"));
            close->SetAttribute(_T("hotbkcolor"), selected ? _T("#FFE5E5E5") : _T("#FFDFBF86"));
            close->SetAttribute(_T("pushedbkcolor"), selected ? _T("#FFCCCCCC") : _T("#FFCCA865"));
            close->SetBorderRound({ closeW / 2, closeW / 2 });
            close->SetText(L"\xE711");

            tab->Add(icon);
            tab->Add(title);
            tab->Add(close);
            tabsLayout->Add(tab);

            // 未选中标签之间的细竖分隔线（仿 Edge 细节：采自 Edge #B29E78）
            if (i < ids.size() - 1 && i != current && (i + 1) != current)
            {
                auto* sep = new CControlUI;
                sep->SetFixedWidth(int(1 * s + 0.5));
                sep->SetFixedHeight(int(16 * s + 0.5));
                sep->SetAttribute(_T("valign"), _T("center"));
                sep->SetAttribute(_T("bkcolor"), _T("#FFB29E78"));
                tabsLayout->Add(sep);
            }
        }

        // tabs_layout 按标签数量给定固定宽度，剩余空间由 spacer 吸收
        tabsLayout->SetFixedWidth(ids.size() * (tabW + gap) + gap);
        tabsLayout->NeedUpdate();
    }

    void rebuildBookmarks()
    {
        auto* bookmarksLayout = static_cast<CHorizontalLayoutUI*>(
            m_PaintManager.FindControl(_T("bookmarks_layout")));
        if (!bookmarksLayout)
            return;

        bookmarksLayout->RemoveAll();

        const double s = m_scale;
        const int btnH = int(24 * s + 0.5);
        const auto& bookmarks = m_qtOwner->m_bookmarks;

        HDC hdc = ::GetDC(m_hWnd);
        HFONT hFont = m_PaintManager.GetFont(3); // Font 3 is YaHei 12
        HFONT hOldFont = nullptr;
        if (hdc && hFont)
            hOldFont = (HFONT)::SelectObject(hdc, hFont);

        int totalWidth = 0;
        const int gap = int(3 * s + 0.5);

        for (int i = 0; i < bookmarks.size(); ++i)
        {
            const auto& item = bookmarks[i];
            auto* btn = new CButtonUI;
            wchar_t nameBuf[32];
            swprintf_s(nameBuf, L"bm_dyn_%d", i);
            btn->SetName(nameBuf);

            std::wstring displayText = L"🌐 " + item.title.toStdWString();
            btn->SetText(displayText.c_str());

            // 动态测量文本宽度
            int textW = int(80 * s + 0.5);
            if (hdc && hFont)
            {
                RECT rcCalc = { 0, 0, 0, 0 };
                ::DrawTextW(hdc, displayText.c_str(), -1, &rcCalc, DT_CALCRECT | DT_SINGLELINE);
                textW = (rcCalc.right - rcCalc.left) + int(14 * s + 0.5);
            }
            int minW = int(60 * s + 0.5);
            int maxW = int(180 * s + 0.5);
            if (textW < minW) textW = minW;
            if (textW > maxW) textW = maxW;

            btn->SetFixedWidth(textW);
            btn->SetFixedHeight(btnH);
            btn->SetAttribute(_T("font"), _T("3"));
            btn->SetAttribute(_T("textcolor"), _T("#FF1F1F1F"));
            btn->SetAttribute(_T("hotbkcolor"), _T("#FFE8DDD0"));
            btn->SetAttribute(_T("pushedbkcolor"), _T("#FFDDD1C0"));
            btn->SetAttribute(_T("bkcolor"), _T("#00000000"));
            btn->SetAttribute(_T("borderround"), _T("4,4"));
            btn->SetAttribute(_T("valign"), _T("center"));
            btn->SetAttribute(_T("endellipsis"), _T("true"));

            wchar_t padBuf[32];
            swprintf_s(padBuf, L"%d,0,%d,0", int(4 * s + 0.5), int(4 * s + 0.5));
            btn->SetAttribute(_T("textpadding"), padBuf);

            std::wstring tip = item.title.toStdWString() + L"\n" + item.url.toStdWString();
            btn->SetToolTip(tip.c_str());

            bookmarksLayout->Add(btn);
            totalWidth += textW + gap;
        }

        if (hdc)
        {
            if (hOldFont) ::SelectObject(hdc, hOldFont);
            ::ReleaseDC(m_hWnd, hdc);
        }

        bookmarksLayout->SetFixedWidth(totalWidth);
        bookmarksLayout->NeedUpdate();
    }

    void showBookmarkMenu(int index)
    {
        if (index < 0 || index >= m_qtOwner->m_bookmarks.size())
            return;

        POINT pt;
        ::GetCursorPos(&pt);
        HMENU hMenu = ::CreatePopupMenu();
        ::AppendMenuW(hMenu, MF_STRING, 1, L"打开");
        ::AppendMenuW(hMenu, MF_STRING, 2, L"在新标签页中打开");
        ::AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(hMenu, MF_STRING, 3, L"删除收藏");

        ::SetForegroundWindow(m_hWnd);
        int cmd = ::TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_RIGHTBUTTON,
                                   pt.x, pt.y, 0, m_hWnd, nullptr);
        ::DestroyMenu(hMenu);

        if (cmd == 1)
        {
            emit m_qtOwner->bookmarkClicked(m_qtOwner->m_bookmarks[index].url);
        }
        else if (cmd == 2)
        {
            emit m_qtOwner->openUrlInNewTab(m_qtOwner->m_bookmarks[index].url);
        }
        else if (cmd == 3)
        {
            m_qtOwner->removeBookmark(index);
        }
    }

    void setFavStarState(bool isBookmarked)
    {
        auto* btn = static_cast<CButtonUI*>(m_PaintManager.FindControl(_T("btn_fav_star")));
        if (!btn)
            return;

        if (isBookmarked)
        {
            btn->SetText(L"\xE735"); // Segoe MDL2 Assets 实心星号 ★
            btn->SetTextColor(0xFF0F6CBD); // 亮蓝高亮
            btn->SetToolTip(_T("已收藏此网页 (再次点击取消收藏)"));
        }
        else
        {
            btn->SetText(L"\xE734"); // Segoe MDL2 Assets 空心星号 ☆
            btn->SetTextColor(0xFF655E59); // 灰色
            btn->SetToolTip(_T("收藏此网页 (Ctrl+D)"));
        }
        btn->Invalidate();
    }

    void setAddressText(const QString& text)
    {
        if (auto* edit = static_cast<CEditUI*>(m_PaintManager.FindControl(_T("edit_address"))))
            edit->SetText(reinterpret_cast<LPCTSTR>(text.utf16()));
    }

    void setAddressBoxFocus(bool bFocus)
    {
        auto* box = m_PaintManager.FindControl(_T("address_box"));
        auto* edit = static_cast<CEditUI*>(m_PaintManager.FindControl(_T("edit_address")));
        auto* icon = static_cast<CLabelUI*>(m_PaintManager.FindControl(_T("icon_search")));
        if (!box || !edit)
            return;

        if (bFocus)
        {
            // 聚焦状态：纯白背景 + Edge 经典聚焦蓝边框
            box->SetBkColor(0xFFFFFFFF);
            box->SetBorderColor(0xFF0F6CBD);
            box->SetBorderSize(1);
            edit->SetBkColor(0xFFFFFFFF);
            edit->SetNativeEditBkColor(0xFFFFFFFF);
            if (icon) icon->SetTextColor(0xFF0F6CBD);
        }
        else
        {
            // 闲置状态：Edge 经典温润软灰底色 #FFDDD8CD + 柔和细边框 #FFC5C1B7
            box->SetBkColor(0xFFDDD8CD);
            box->SetBorderColor(0xFFC5C1B7);
            box->SetBorderSize(1);
            edit->SetBkColor(0xFFDDD8CD);
            edit->SetNativeEditBkColor(0xFFDDD8CD);
            if (icon) icon->SetTextColor(0xFF655E59);
        }
        box->Invalidate();
    }

    void setNavEnabled(bool back, bool forward)
    {
        if (auto* btn = m_PaintManager.FindControl(_T("btn_back")))
            btn->SetEnabled(back);
        if (auto* btn = m_PaintManager.FindControl(_T("btn_forward")))
            btn->SetEnabled(forward);
    }

    void setMaximized(bool maximized)
    {
        // 最大化时显示"还原"字形，否则显示"最大化"字形
        setBtnText(_T("btn_max"), maximized ? L"\xE923" : L"\xE922");
    }

private:
    void setBtnText(LPCTSTR name, LPCTSTR text)
    {
        if (auto* btn = m_PaintManager.FindControl(name))
            btn->SetText(text);
    }

    // ---------- DPI 缩放 ----------
    // DuiLib 直接按物理像素渲染，不像 Qt 控件会被系统自动乘 devicePixelRatio；
    // 以 XML 的 112px 为 96dpi 设计基线，按窗口实际物理高度推导倍率并整体放大。

    static RECT ScaleRect(RECT rc, double f)
    {
        RECT out = { int(rc.left * f + 0.5), int(rc.top * f + 0.5),
                     int(rc.right * f + 0.5), int(rc.bottom * f + 0.5) };
        return out;
    }

    // 递归缩放控件树：固定宽高、内边距、圆角、文本边距、容器 inset/childpadding
    void scaleControlTree(CControlUI* pCtrl, double f)
    {
        if (!pCtrl)
            return;

        if (pCtrl->GetFixedWidth()  > 0) pCtrl->SetFixedWidth (int(pCtrl->GetFixedWidth()  * f + 0.5));
        if (pCtrl->GetFixedHeight() > 0) pCtrl->SetFixedHeight(int(pCtrl->GetFixedHeight() * f + 0.5));
        pCtrl->SetPadding(ScaleRect(pCtrl->GetPadding(), f));

        SIZE round = pCtrl->GetBorderRound();
        if (round.cx > 0 || round.cy > 0)
        {
            SIZE scaled = { int(round.cx * f + 0.5), int(round.cy * f + 0.5) };
            pCtrl->SetBorderRound(scaled);
        }

        // 边框宽度按 DPI 缩放，保证高分屏下边框清晰醒目
        RECT bs = pCtrl->GetBorderSize();
        if (bs.left > 0 || bs.top > 0 || bs.right > 0 || bs.bottom > 0)
        {
            RECT scaledBs = {
                bs.left   > 0 ? max(1, int(bs.left   * f + 0.5)) : 0,
                bs.top    > 0 ? max(1, int(bs.top    * f + 0.5)) : 0,
                bs.right  > 0 ? max(1, int(bs.right  * f + 0.5)) : 0,
                bs.bottom > 0 ? max(1, int(bs.bottom * f + 0.5)) : 0,
            };
            pCtrl->SetBorderSize(scaledBs);
        }

        // textpadding 定义在 CLabelUI 上（Button/Edit 的基类）
        if (auto* pLabel = dynamic_cast<CLabelUI*>(pCtrl))
        {
            RECT tp = pLabel->GetTextPadding();
            if (tp.left || tp.top || tp.right || tp.bottom)
                pLabel->SetTextPadding(ScaleRect(tp, f));
        }

        if (auto* pContainer = dynamic_cast<CContainerUI*>(pCtrl))
        {
            pContainer->SetInset(ScaleRect(pContainer->GetInset(), f));
            if (pContainer->GetChildPadding() > 0)
                pContainer->SetChildPadding(int(pContainer->GetChildPadding() * f + 0.5));
            for (int i = 0; i < pContainer->GetCount(); ++i)
                scaleControlTree(pContainer->GetItemAt(i), f);
        }
    }

    // 按绝对倍率重建字体（RemoveFont+AddFont 会刷新 TEXTMETRIC，
    // 原生地址栏编辑框首次点击创建时读取的就是缩放后的字体）
    void scaleFonts(double s)
    {
        static const struct { int id; LPCTSTR face; int base; } kFonts[] = {
            { 0, _T("Microsoft YaHei UI"), 13 },
            { 1, _T("Segoe MDL2 Assets"),  12 },
            { 2, _T("Microsoft YaHei UI"), 15 },
            { 3, _T("Microsoft YaHei UI"), 12 },
            { 4, _T("Segoe MDL2 Assets"),  11 },
        };
        for (const auto& f : kFonts)
        {
            m_PaintManager.RemoveFont(f.id);
            m_PaintManager.AddFont(f.id, f.face, int(f.base * s + 0.5), false, false, false);
        }
        // 未显式指定 font 的控件使用的默认字体
        m_PaintManager.SetDefaultFont(_T("Microsoft YaHei UI"), int(13 * s + 0.5),
                                      false, false, false);
    }

    void applyDpiScale()
    {
        if (!m_hWnd)
            return;
        RECT rc;
        ::GetClientRect(m_hWnd, &rc);
        int total = rc.bottom - rc.top;
        if (total <= 0)
            return;

        double s = total / 112.0;      // 绝对倍率（基线 = 设计高度 112px）
        double f = s / m_scale;        // 相对已应用倍率的增量
        if (f > 0.99 && f < 1.01)
            return;

        // 控件尺寸按相对倍率缩放（树上现存值已是 m_scale 倍）
        scaleControlTree(m_PaintManager.GetRoot(), f);
        scaleFonts(s);
        m_scale = s;

        // 三行高度与分隔线按绝对值重设（38 + 41 + 1 + 31 + 1 = 112）
        int r1 = int(38 * s + 0.5);
        int r2 = int(41 * s + 0.5);
        int sep1 = max(1, int(1 * s + 0.5));
        int sep2 = max(1, int(1 * s + 0.5));
        if (auto* row = m_PaintManager.FindControl(_T("row_tabs")))      row->SetFixedHeight(r1);
        if (auto* row = m_PaintManager.FindControl(_T("row_nav")))       row->SetFixedHeight(r2);
        if (auto* sep = m_PaintManager.FindControl(_T("div_nav")))       sep->SetFixedHeight(sep1);
        if (auto* sep = m_PaintManager.FindControl(_T("div_bottom")))    sep->SetFixedHeight(sep2);
        if (auto* row = m_PaintManager.FindControl(_T("row_bookmarks"))) row->SetFixedHeight(total - r1 - r2 - sep1 - sep2);
        m_captionH = r1;

        // 窗口控制三按钮与容器按 DPI 同步缩放，确保贴顶满高无缝隙
        int btnW = int(46 * s + 0.5);
        if (auto* ctrl = m_PaintManager.FindControl(_T("window_controls")))
        {
            ctrl->SetFixedHeight(r1);
            ctrl->SetFixedWidth(btnW * 3);
        }
        if (auto* btn = m_PaintManager.FindControl(_T("btn_min")))   { btn->SetFixedHeight(r1); btn->SetFixedWidth(btnW); }
        if (auto* btn = m_PaintManager.FindControl(_T("btn_max")))   { btn->SetFixedHeight(r1); btn->SetFixedWidth(btnW); }
        if (auto* btn = m_PaintManager.FindControl(_T("btn_close"))) { btn->SetFixedHeight(r1); btn->SetFixedWidth(btnW); }

        // 地址栏胶囊药丸：高度 32px，圆角直径等于高度（确保两端为完美全半圆弧），1px 细边框
        if (auto* box = m_PaintManager.FindControl(_T("address_box")))
        {
            int boxH = int(32 * s + 0.5);
            box->SetFixedHeight(boxH);
            box->SetBorderRound({ boxH, boxH });
            int bw = max(1, int(1 * s + 0.5));
            box->SetBorderSize(bw);
        }

        // 地址栏内部编辑框文本垂直居中（高度 22px，在 32px 胶囊内垂直居中）
        if (auto* edit = static_cast<CEditUI*>(m_PaintManager.FindControl(_T("edit_address"))))
        {
            int editH = int(22 * s + 0.5);
            edit->SetFixedHeight(editH);
            CDuiRect tp(int(2 * s + 0.5), int(1 * s + 0.5), int(2 * s + 0.5), int(1 * s + 0.5));
            edit->SetTextPadding(tp);
        }

        rebuildTabs();
        rebuildBookmarks();
    }

    // 是否点在"标题栏空白区"：第一行内且不是按钮/编辑框等交互控件
    bool isCaptionHit(POINT pt)
    {
        if (pt.y > m_captionH)
            return false;
        CControlUI* pHit = m_PaintManager.FindControl(pt);
        if (!pHit)
            return true;
        LPCTSTR cls = pHit->GetClass();
        if (_tcsicmp(cls, DUI_CTR_BUTTON) == 0 ||
            _tcsicmp(cls, DUI_CTR_EDIT) == 0 ||
            _tcsicmp(cls, DUI_CTR_OPTION) == 0)
            return false;
        if (pHit->GetName() == _T("window_controls"))
            return false;
        CDuiString name = pHit->GetName();
        if (name.Left(4) == _T("tab_") || name.Left(5) == _T("tabt_") ||
            name.Left(5) == _T("tabi_") || name.Left(5) == _T("tabx_"))
            return false;
        return true;
    }

    DuiChromeBar* m_qtOwner;
    HWND m_mainHwnd = nullptr;
    ULONG_PTR m_gdiplusToken = 0;
    double m_scale = 1.0;   // 已应用的 DPI 缩放倍率（1.0 = XML 基线）
    int m_captionH = 36;    // 标签栏行高（标题栏拖拽判定用，随缩放更新）
};

// ============================================================
// DuiChromeBar Qt 包装
// ============================================================
DuiChromeBar::DuiChromeBar(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_NativeWindow);
    setAttribute(Qt::WA_DontCreateNativeAncestors);
    setAutoFillBackground(false);
}

DuiChromeBar::~DuiChromeBar()
{
    destroyDuiWindow();
}

int DuiChromeBar::addTab(const QString& title)
{
    m_tabIds.append(m_nextTabId++);
    m_tabTitles.append(title);
    if (m_duiCreated && m_duiWindow)
        m_duiWindow->rebuildTabs();
    return m_tabIds.size() - 1;
}

void DuiChromeBar::removeTab(int index)
{
    if (index < 0 || index >= m_tabIds.size())
        return;
    m_tabIds.removeAt(index);
    m_tabTitles.removeAt(index);
    if (m_currentIndex >= m_tabIds.size())
        m_currentIndex = m_tabIds.size() - 1;
    if (m_duiCreated && m_duiWindow)
        m_duiWindow->rebuildTabs();
}

void DuiChromeBar::setCurrentTab(int index)
{
    if (index == m_currentIndex)
        return;
    m_currentIndex = index;
    if (m_duiCreated && m_duiWindow)
        m_duiWindow->rebuildTabs();
}

void DuiChromeBar::setTabTitle(int index, const QString& title)
{
    if (index < 0 || index >= m_tabTitles.size())
        return;
    m_tabTitles[index] = title;
    if (m_duiCreated && m_duiWindow)
        m_duiWindow->rebuildTabs();
}

void DuiChromeBar::setAddressText(const QString& text)
{
    m_pendingAddress = text;
    if (m_duiCreated && m_duiWindow)
        m_duiWindow->setAddressText(text);
}

void DuiChromeBar::setNavEnabled(bool back, bool forward)
{
    m_pendingNavBack = back;
    m_pendingNavForward = forward;
    if (m_duiCreated && m_duiWindow)
        m_duiWindow->setNavEnabled(back, forward);
}

void DuiChromeBar::setMaximized(bool maximized)
{
    m_maximized = maximized;
    if (m_duiCreated && m_duiWindow)
        m_duiWindow->setMaximized(maximized);
}

static QString normalizeBookmarkUrl(QString u)
{
    u = u.trimmed();
    while (u.endsWith(QLatin1Char('/')))
        u.chop(1);
    return u.toLower();
}

void DuiChromeBar::setFavStarState(bool isBookmarked)
{
    m_pendingFavStar = isBookmarked;
    if (m_duiCreated && m_duiWindow)
        m_duiWindow->setFavStarState(isBookmarked);
}

void DuiChromeBar::addBookmark(const QString& title, const QString& url)
{
    if (url.trimmed().isEmpty())
        return;

    QString norm = normalizeBookmarkUrl(url);
    for (auto& item : m_bookmarks)
    {
        if (normalizeBookmarkUrl(item.url) == norm)
        {
            if (!title.trimmed().isEmpty())
                item.title = title.trimmed();
            saveBookmarks();
            if (m_duiCreated && m_duiWindow)
                m_duiWindow->rebuildBookmarks();
            emit bookmarksChanged();
            return;
        }
    }

    BookmarkItem item;
    item.title = title.trimmed().isEmpty() ? url.trimmed() : title.trimmed();
    item.url = url.trimmed();
    m_bookmarks.append(item);

    saveBookmarks();
    if (m_duiCreated && m_duiWindow)
        m_duiWindow->rebuildBookmarks();
    emit bookmarksChanged();
}

void DuiChromeBar::removeBookmark(int index)
{
    if (index >= 0 && index < m_bookmarks.size())
    {
        m_bookmarks.removeAt(index);
        saveBookmarks();
        if (m_duiCreated && m_duiWindow)
            m_duiWindow->rebuildBookmarks();
        emit bookmarksChanged();
    }
}

void DuiChromeBar::removeBookmarkByUrl(const QString& url)
{
    QString norm = normalizeBookmarkUrl(url);
    for (int i = 0; i < m_bookmarks.size(); ++i)
    {
        if (normalizeBookmarkUrl(m_bookmarks[i].url) == norm)
        {
            m_bookmarks.removeAt(i);
            saveBookmarks();
            if (m_duiCreated && m_duiWindow)
                m_duiWindow->rebuildBookmarks();
            emit bookmarksChanged();
            return;
        }
    }
}

bool DuiChromeBar::hasBookmark(const QString& url) const
{
    QString norm = normalizeBookmarkUrl(url);
    for (const auto& item : m_bookmarks)
    {
        if (normalizeBookmarkUrl(item.url) == norm)
            return true;
    }
    return false;
}

void DuiChromeBar::updateBookmarkTitle(const QString& url, const QString& title)
{
    if (title.trimmed().isEmpty())
        return;
    QString norm = normalizeBookmarkUrl(url);
    for (auto& item : m_bookmarks)
    {
        if (normalizeBookmarkUrl(item.url) == norm)
        {
            if (item.title != title.trimmed())
            {
                item.title = title.trimmed();
                saveBookmarks();
                if (m_duiCreated && m_duiWindow)
                    m_duiWindow->rebuildBookmarks();
            }
            return;
        }
    }
}

void DuiChromeBar::loadBookmarks()
{
    m_bookmarks.clear();
    QString path = QCoreApplication::applicationDirPath() + QStringLiteral("/bookmarks.json");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return;

    QByteArray data = file.readAll();
    file.close();

    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isArray())
        return;

    QJsonArray arr = doc.array();
    for (const auto& val : arr)
    {
        if (val.isObject())
        {
            QJsonObject obj = val.toObject();
            BookmarkItem item;
            item.title = obj.value(QStringLiteral("title")).toString();
            item.url = obj.value(QStringLiteral("url")).toString();
            if (!item.url.isEmpty())
            {
                if (item.title.isEmpty())
                    item.title = item.url;
                m_bookmarks.append(item);
            }
        }
    }
    if (m_duiCreated && m_duiWindow)
        m_duiWindow->rebuildBookmarks();
    emit bookmarksChanged();
}

void DuiChromeBar::saveBookmarks()
{
    QString path = QCoreApplication::applicationDirPath() + QStringLiteral("/bookmarks.json");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;

    QJsonArray arr;
    for (const auto& item : m_bookmarks)
    {
        QJsonObject obj;
        obj[QStringLiteral("title")] = item.title;
        obj[QStringLiteral("url")] = item.url;
        arr.append(obj);
    }

    QJsonDocument doc(arr);
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();
}

void DuiChromeBar::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (!m_duiCreated)
        createDuiWindow();
}

void DuiChromeBar::createDuiWindow()
{
    if (m_duiCreated)
        return;

    // 显式设置实例句柄与皮肤目录绝对路径（exe所在目录\skin\），
    // 不依赖 DuiLib 的 GetInstancePath 推导和进程工作目录
    CPaintManagerUI::SetInstance(::GetModuleHandle(nullptr));

    TCHAR szModule[MAX_PATH] = { 0 };
    ::GetModuleFileName(nullptr, szModule, MAX_PATH);
    CDuiString skinDir = szModule;
    int pos = skinDir.ReverseFind(_T('\\'));
    if (pos >= 0)
        skinDir = skinDir.Left(pos + 1);
    skinDir += _T("skin\\");
    CPaintManagerUI::SetResourcePath(skinDir.GetData());

    HWND parentHwnd = reinterpret_cast<HWND>(winId());

    m_duiWindow = std::make_unique<DuiChromeWindow>(this);

    // 先以 0 尺寸创建，创建完成后由 updateDuiSize 统一设置物理像素尺寸
    HWND duiHwnd = m_duiWindow->Create(parentHwnd,
        _T("DuiChromeBar"),
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        0,
        0, 0, 0, 0,
        nullptr);

    if (duiHwnd)
    {
        m_duiCreated = true;
        qDebug() << "DuiLib 顶部栏窗口创建成功";

        // showEvent 触发时 Qt 布局尚未把最终尺寸同步到原生句柄，
        // 等事件循环空闲、布局完成后再补一次尺寸同步
        QTimer::singleShot(0, this, [this]() { updateDuiSize(); });
    }
    else
    {
        qWarning() << "DuiLib 顶部栏窗口创建失败";
    }
}

void DuiChromeBar::destroyDuiWindow()
{
    if (m_duiWindow)
    {
        if (m_duiWindow->GetHWND())
            ::DestroyWindow(m_duiWindow->GetHWND());
        m_duiWindow.reset();
        m_duiCreated = false;
    }
}

void DuiChromeBar::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateDuiSize();
}

void DuiChromeBar::updateDuiSize()
{
    if (m_duiCreated && m_duiWindow && m_duiWindow->GetHWND())
    {
        // 高DPI下 Qt 的 width()/height() 是逻辑像素，Win32 用物理像素，
        // 必须用 GetClientRect 读取本机窗口的真实物理尺寸
        RECT rc;
        ::GetClientRect(reinterpret_cast<HWND>(winId()), &rc);
        ::SetWindowPos(m_duiWindow->GetHWND(), nullptr,
                       0, 0, rc.right - rc.left, rc.bottom - rc.top,
                       SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

bool DuiChromeBar::nativeEvent(const QByteArray& eventType, void* message, long* result)
{
    MSG* msg = static_cast<MSG*>(message);
    if (msg->message == WM_NCHITTEST)
    {
        HWND topLevel = ::GetAncestor(reinterpret_cast<HWND>(winId()), GA_ROOT);
        if (topLevel && !::IsZoomed(topLevel))
        {
            POINT pt = { GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam) };
            int ht = HitTestWindowBorder(topLevel, pt);
            if (ht != HTCLIENT && ht != HTNOWHERE)
            {
                *result = HTTRANSPARENT;
                return true;
            }
        }
    }
    return QWidget::nativeEvent(eventType, message, result);
}
