#pragma once

#include "include/cef_app.h"

// CEF 浏览器进程 App
// 低优化版本：仅实现必需的接口
class BrowserApp : public CefApp, public CefBrowserProcessHandler
{
public:
    BrowserApp() = default;

    // CefApp
    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override
    {
        return this;
    }

    // CefBrowserProcessHandler
    void OnContextInitialized() override;

private:
    IMPLEMENT_REFCOUNTING(BrowserApp);
    DISALLOW_COPY_AND_ASSIGN(BrowserApp);
};
