#include "CefManager.h"

#include "include/cef_browser.h"
#include "include/cef_command_line.h"

#include "../browser/BrowserApp.h"
#include "../browser/BrowserClient.h"

CefManager& CefManager::instance()
{
    static CefManager inst;
    return inst;
}

bool CefManager::initialize(HINSTANCE hInstance, int& exitCode)
{
    if (m_initialized)
        return true;

    CefMainArgs mainArgs(hInstance);
    m_app = new BrowserApp();

    // 子进程入口：如果不是浏览器进程，直接返回子进程退出码
    exitCode = CefExecuteProcess(mainArgs, m_app, nullptr);
    if (exitCode >= 0)
        return false; // 子进程，调用方应立即退出

    CefSettings settings;
    settings.no_sandbox = true;
    settings.multi_threaded_message_loop = false; // 使用外部消息泵集成 Qt
    settings.windowless_rendering_enabled = false;

    // 缓存路径（低优化版本：放当前目录）
    CefString(&settings.cache_path) = "cef_cache";
    CefString(&settings.log_file) = "cef_debug.log";
    settings.log_severity = LOGSEVERITY_WARNING;

    bool result = CefInitialize(mainArgs, settings, m_app, nullptr);
    m_initialized = result;
    return result;
}

void CefManager::shutdown()
{
    if (!m_initialized)
        return;

    CefShutdown();
    m_initialized = false;
}

BrowserClient* CefManager::createBrowser(HWND parentHwnd, const std::string& url)
{
    if (!m_initialized || !parentHwnd)
        return nullptr;

    CefRefPtr<BrowserClient> client = new BrowserClient();

    CefWindowInfo windowInfo;
    RECT rect;
    ::GetClientRect(parentHwnd, &rect);
    CefRect cefRect(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top);
    windowInfo.SetAsChild(parentHwnd, cefRect);

    CefBrowserSettings browserSettings;
    browserSettings.background_color = CefColorSetARGB(255, 255, 255, 255);

    CefBrowserHost::CreateBrowser(windowInfo, client, url, browserSettings,
                                   nullptr, nullptr);

    // 返回裸指针供外部绑定回调，由 CEF 引用计数管理生命周期
    return client.get();
}

void CefManager::doMessageLoopWork()
{
    if (m_initialized)
        CefDoMessageLoopWork();
}
