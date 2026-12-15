#include "BrowserView.h"

#include <QResizeEvent>
#include <QDebug>

#include "../core/CefManager.h"
#include "../browser/BrowserClient.h"
#include "include/cef_browser.h"
#include "WindowHitTest.h"

#include <Windows.h>
#include <windowsx.h>
#include <commctrl.h>

// CEF 子窗口过程拦截：当鼠标位于顶层窗口缩放边界时，返回 HTTRANSPARENT 传递给顶层窗口
static LRESULT CALLBACK CefSubclassProc(
    HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
    UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    if (uMsg == WM_NCHITTEST)
    {
        HWND topLevel = reinterpret_cast<HWND>(dwRefData);
        if (topLevel && ::IsWindow(topLevel) && !::IsZoomed(topLevel))
        {
            POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            int ht = HitTestWindowBorder(topLevel, pt);
            if (ht != HTCLIENT && ht != HTNOWHERE)
                return HTTRANSPARENT;
        }
    }
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

BrowserView::BrowserView(QWidget* parent)
    : QWidget(parent)
{
    // 必须设置：让 Qt 不要自动填充背景，避免和 CEF 冲突
    setAttribute(Qt::WA_NativeWindow);
    setAttribute(Qt::WA_DontCreateNativeAncestors);
    setAutoFillBackground(false);
}

BrowserView::~BrowserView()
{
    if (!m_client)
        return;

    // 先断开所有指向本对象的回调：std::function 捕获的是 this 裸指针，
    // 而 BrowserClient 在浏览器完全关闭前仍被 CEF 持有，
    // 析构后 CEF 再触发回调（关闭流程中的异步加载事件）会访问已释放内存。
    m_client->onTitleChanged   = nullptr;
    m_client->onAddressChanged = nullptr;
    m_client->onLoadingChanged = nullptr;
    m_client->onPopupRequested = nullptr;
    m_client->onBrowserCreated = nullptr;
    m_client->onBookmarkRequested = nullptr;

    // closeAndDelete 已经发起过关闭的不要重复关；
    // 窗口随析构销毁后，CEF 会自己完成浏览器拆除
    if (!m_closeInitiated && m_client->GetBrowser())
        m_client->GetBrowser()->GetHost()->CloseBrowser(true);
}

void BrowserView::closeAndDelete()
{
    if (!m_client || !m_client->GetBrowser())
    {
        // 浏览器还没创建完成，直接删除即可
        // （晚到的浏览器实例由 onBrowserCreated 的 QPointer 判活逻辑关闭）
        deleteLater();
        return;
    }

    // 先隐藏并断开业务回调，然后异步关闭浏览器
    hide();
    m_client->onTitleChanged   = nullptr;
    m_client->onAddressChanged = nullptr;
    m_client->onLoadingChanged = nullptr;
    m_client->onPopupRequested = nullptr;
    m_client->onBrowserCreated = nullptr;
    m_client->onBookmarkRequested = nullptr;

    // 用 false（常规关闭，经 DoClose）+ DoClose 返回 true：
    // CEF 不再向顶层窗口发 WM_CLOSE，窗口销毁由我们负责。
    // 随即 deleteLater 销毁本窗口，CEF 子窗口随之销毁，
    // 浏览器对象由 CEF 内部完成拆除（m_client 的 CefRefPtr 保活到析构，
    // 之后由 CEF 自己释放，两不悬空）
    m_closeInitiated = true;
    m_client->GetBrowser()->GetHost()->CloseBrowser(false);
    deleteLater();
}

void BrowserView::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    createBrowserIfNeeded();
}

void BrowserView::createBrowserIfNeeded()
{
    if (m_browserCreated)
        return;

    HWND hwnd = reinterpret_cast<HWND>(winId());
    std::string url = m_pendingUrl.isEmpty()
        ? "https://www.baidu.com"
        : m_pendingUrl.toStdString();
    m_pendingUrl.clear();

    m_client = CefManager::instance().createBrowser(hwnd, url);
    if (!m_client)
    {
        qWarning() << "创建 CEF 浏览器失败";
        return;
    }

    // 绑定 CEF 事件到 Qt 信号
    m_client->onTitleChanged = [this](const std::string& title) {
        m_currentTitle = QString::fromStdString(title);
        emit titleChanged(m_currentTitle);
    };

    m_client->onAddressChanged = [this](const std::string& url) {
        m_currentUrl = QString::fromStdString(url);
        emit urlChanged(m_currentUrl);
    };

    m_client->onLoadingChanged = [this](bool loading, bool canGoBack, bool canGoForward) {
        m_canGoBack = canGoBack;
        m_canGoForward = canGoForward;
        emit loadingStateChanged(loading, canGoBack, canGoForward);
    };

    m_client->onBookmarkRequested = [this]() {
        emit bookmarkRequested();
    };

    // CreateBrowser 是异步的：创建完成前收到的 resize 都会被丢弃，
    // 因此在 OnAfterCreated 后补一次尺寸同步；
    // 创建完成前暂存的待加载 URL 也在此时真正加载。
    // 用 QPointer 判活：若视图在浏览器创建完成前就被销毁（快速关标签页），
    // 晚到的浏览器实例直接关闭，避免成为无人管理的孤儿窗口
    QPointer<BrowserView> guard = this;
    m_client->onBrowserCreated = [guard](CefRefPtr<CefBrowser> browser) {
        if (!guard)
        {
            browser->GetHost()->CloseBrowser(true);
            return;
        }
        guard->resizeBrowser();
        guard->subclassCefWindows();
        if (!guard->m_pendingUrl.isEmpty())
        {
            QString pending = guard->m_pendingUrl;
            guard->m_pendingUrl.clear();
            guard->loadUrl(pending);
        }
    };

    // 网页弹窗（target=_blank 等）转发为 Qt 信号，由主窗口新开标签页
    m_client->onPopupRequested = [this](const std::string& url) {
        emit popupRequested(QString::fromStdString(url));
    };

    m_browserCreated = true;
}

void BrowserView::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    resizeBrowser();
}

void BrowserView::resizeBrowser()
{
    if (!m_client || !m_client->GetBrowser())
        return;

    HWND browserHwnd = m_client->GetBrowser()->GetHost()->GetWindowHandle();
    if (browserHwnd)
    {
        // 高DPI下 Qt 的 width()/height() 是逻辑像素，而 Win32 使用物理像素，
        // 必须用 GetClientRect 读取本机窗口的真实物理尺寸
        RECT rc;
        ::GetClientRect(reinterpret_cast<HWND>(winId()), &rc);
        ::SetWindowPos(browserHwnd, nullptr, 0, 0,
                       rc.right - rc.left, rc.bottom - rc.top,
                       SWP_NOZORDER | SWP_NOACTIVATE);
        subclassCefWindows();
    }
}

void BrowserView::loadUrl(const QString& url)
{
    // 浏览器尚未就绪（CreateBrowser 异步，GetBrowser() 为空）时暂存，
    // 由 onBrowserCreated 回调统一加载，避免 LoadURL 被静默丢弃
    if (!m_client || !m_client->GetBrowser())
    {
        m_pendingUrl = url;
        return;
    }

    QString finalUrl = url;
    // 低优化版本：简单补全协议
    if (!url.contains("://"))
        finalUrl = "https://" + url;

    CefString cefUrl = finalUrl.toStdString();
    m_client->GetBrowser()->GetMainFrame()->LoadURL(cefUrl);
}

void BrowserView::goBack()
{
    if (m_client && m_client->GetBrowser())
        m_client->GetBrowser()->GoBack();
}

void BrowserView::goForward()
{
    if (m_client && m_client->GetBrowser())
        m_client->GetBrowser()->GoForward();
}

void BrowserView::reload()
{
    if (m_client && m_client->GetBrowser())
        m_client->GetBrowser()->Reload();
}

void BrowserView::stop()
{
    if (m_client && m_client->GetBrowser())
        m_client->GetBrowser()->StopLoad();
}

void BrowserView::subclassCefWindows()
{
    if (!m_client || !m_client->GetBrowser())
        return;
    HWND browserHwnd = m_client->GetBrowser()->GetHost()->GetWindowHandle();
    if (!browserHwnd || !::IsWindow(browserHwnd))
        return;
    HWND topLevel = ::GetAncestor(reinterpret_cast<HWND>(winId()), GA_ROOT);
    if (!topLevel)
        return;

    SetWindowSubclass(browserHwnd, CefSubclassProc, reinterpret_cast<UINT_PTR>(CefSubclassProc), reinterpret_cast<DWORD_PTR>(topLevel));
    ::EnumChildWindows(browserHwnd, [](HWND child, LPARAM lp) -> BOOL {
        SetWindowSubclass(child, CefSubclassProc, reinterpret_cast<UINT_PTR>(CefSubclassProc), static_cast<DWORD_PTR>(lp));
        return TRUE;
    }, reinterpret_cast<LPARAM>(topLevel));
}

bool BrowserView::nativeEvent(const QByteArray& eventType, void* message, long* result)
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
