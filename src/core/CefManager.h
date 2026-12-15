#pragma once

#include <Windows.h>
#include <string>

#include "include/cef_app.h"
#include "include/cef_browser.h"

class BrowserApp;
class BrowserClient;

// CEF 管理器：负责初始化、消息循环集成、创建浏览器
// 低优化版本：使用 CEF 外部消息泵（CefDoMessageLoopWork）集成到 Qt 事件循环
class CefManager
{
public:
    static CefManager& instance();

    // 初始化 CEF（必须在 Qt 事件循环启动前调用）
    bool initialize(HINSTANCE hInstance, int& exitCode);

    // 关闭 CEF
    void shutdown();

    // 创建浏览器窗口（嵌入到指定父窗口）
    // parentHwnd: 父窗口句柄
    // url: 初始 URL
    // 返回 BrowserClient 用于事件绑定
    BrowserClient* createBrowser(HWND parentHwnd, const std::string& url);

    // 触发 CEF 消息循环（由 Qt 定时器周期调用）
    void doMessageLoopWork();

    bool isInitialized() const { return m_initialized; }

private:
    CefManager() = default;
    ~CefManager() = default;
    CefManager(const CefManager&) = delete;
    CefManager& operator=(const CefManager&) = delete;

    bool m_initialized = false;
    CefRefPtr<BrowserApp> m_app;
};
