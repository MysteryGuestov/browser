#include "BrowserClient.h"

BrowserClient::BrowserClient() = default;

void BrowserClient::OnTitleChange(CefRefPtr<CefBrowser> browser,
                                   const CefString& title)
{
    if (onTitleChanged)
        onTitleChanged(title.ToString());
}

void BrowserClient::OnAddressChange(CefRefPtr<CefBrowser> browser,
                                    CefRefPtr<CefFrame> frame,
                                    const CefString& url)
{
    if (!frame->IsMain())
        return;

    if (onAddressChanged)
        onAddressChanged(url.ToString());
}

bool BrowserClient::OnBeforePopup(CefRefPtr<CefBrowser> browser,
                                  CefRefPtr<CefFrame> frame,
                                  const CefString& target_url,
                                  const CefString& target_frame_name,
                                  WindowOpenDisposition target_disposition,
                                  bool user_gesture,
                                  const CefPopupFeatures& popupFeatures,
                                  CefWindowInfo& windowInfo,
                                  CefRefPtr<CefClient>& client,
                                  CefBrowserSettings& settings,
                                  CefRefPtr<CefDictionaryValue>& extra_info,
                                  bool* no_javascript_access)
{
    // 拦截网页弹窗请求（target=_blank / window.open），
    // 不创建 CEF 原生弹出窗口，改为通知外层新开浏览器标签页
    if (onPopupRequested && !target_url.empty())
        onPopupRequested(target_url.ToString());

    // 返回 true 表示取消 CEF 默认的弹出窗口创建
    return true;
}

void BrowserClient::OnAfterCreated(CefRefPtr<CefBrowser> browser)
{
    m_browser = browser;
    if (onBrowserCreated)
        onBrowserCreated(browser);
}

bool BrowserClient::DoClose(CefRefPtr<CefBrowser> browser)
{
    // 浏览器内嵌在我们自己的 Qt 窗口里（SetAsChild），窗口生命周期由我们管理。
    // 必须返回 true：若返回 false，CEF 默认会向【顶层窗口】发送 WM_CLOSE，
    // 导致主窗口连同其他标签页被整体销毁，拆除中的 CEF 对象被二次访问而崩溃。
    return true;
}

void BrowserClient::OnBeforeClose(CefRefPtr<CefBrowser> browser)
{
    // 浏览器即将关闭，释放引用
    m_browser = nullptr;
}

void BrowserClient::OnLoadingStateChange(CefRefPtr<CefBrowser> browser,
                                         bool isLoading,
                                         bool canGoBack,
                                         bool canGoForward)
{
    if (onLoadingChanged)
        onLoadingChanged(isLoading, canGoBack, canGoForward);
}

bool BrowserClient::OnPreKeyEvent(CefRefPtr<CefBrowser> browser,
                                  const CefKeyEvent& event,
                                  CefEventHandle os_event,
                                  bool* is_keyboard_shortcut)
{
    // 拦截 Ctrl+D 网页收藏快捷键
    if ((event.type == KEYEVENT_RAWKEYDOWN || event.type == KEYEVENT_KEYDOWN)
        && (event.modifiers & EVENTFLAG_CONTROL_DOWN)
        && (event.windows_key_code == 'D' || event.windows_key_code == 'd'))
    {
        if (onBookmarkRequested)
            onBookmarkRequested();
        if (is_keyboard_shortcut)
            *is_keyboard_shortcut = true;
        return true;
    }
    return false;
}

