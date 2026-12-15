#pragma once

#include "include/cef_client.h"
#include "include/cef_keyboard_handler.h"
#include <functional>
#include <string>

// CEF 浏览器客户端回调
// 处理浏览器事件：加载状态、标题变化、地址变化等
class BrowserClient : public CefClient,
                      public CefDisplayHandler,
                      public CefLifeSpanHandler,
                      public CefLoadHandler,
                      public CefKeyboardHandler
{
public:
    BrowserClient();

    // 获取浏览器实例（OnAfterCreated 后可用）
    CefRefPtr<CefBrowser> GetBrowser() const { return m_browser; }

    // 事件回调（由外部注入，转发到 Qt 信号）
    std::function<void(const std::string&)> onTitleChanged;
    std::function<void(const std::string&)> onAddressChanged;
    std::function<void(bool, bool, bool)>   onLoadingChanged; // loading, canGoBack, canGoForward
    std::function<void(CefRefPtr<CefBrowser>)> onBrowserCreated;
    std::function<void(const std::string&)> onPopupRequested; // 网页请求弹窗（target=_blank 等）
    std::function<void()>                   onBookmarkRequested; // Ctrl+D 网页收藏请求

    // CefClient
    CefRefPtr<CefDisplayHandler>  GetDisplayHandler() override  { return this; }
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefLoadHandler>     GetLoadHandler() override     { return this; }
    CefRefPtr<CefKeyboardHandler> GetKeyboardHandler() override { return this; }

    // CefDisplayHandler
    void OnTitleChange(CefRefPtr<CefBrowser> browser,
                       const CefString& title) override;

    void OnAddressChange(CefRefPtr<CefBrowser> browser,
                         CefRefPtr<CefFrame> frame,
                         const CefString& url) override;

    // CefLifeSpanHandler
    bool OnBeforePopup(CefRefPtr<CefBrowser> browser,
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
                       bool* no_javascript_access) override;
    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
    bool DoClose(CefRefPtr<CefBrowser> browser) override;
    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;

    // CefLoadHandler
    void OnLoadingStateChange(CefRefPtr<CefBrowser> browser,
                              bool isLoading,
                              bool canGoBack,
                              bool canGoForward) override;

    // CefKeyboardHandler
    bool OnPreKeyEvent(CefRefPtr<CefBrowser> browser,
                       const CefKeyEvent& event,
                       CefEventHandle os_event,
                       bool* is_keyboard_shortcut) override;

private:
    CefRefPtr<CefBrowser> m_browser;

    IMPLEMENT_REFCOUNTING(BrowserClient);
    DISALLOW_COPY_AND_ASSIGN(BrowserClient);
};
