#pragma once

#include <QWidget>
#include <QPointer>

#include "../browser/BrowserClient.h"

// CEF 浏览器视图：Qt 窗口中嵌入 CEF 渲染区域
// 低优化版本：一个 BrowserView 对应一个 CEF 浏览器实例
class BrowserView : public QWidget
{
    Q_OBJECT

public:
    explicit BrowserView(QWidget* parent = nullptr);
    ~BrowserView() override;

    // 加载 URL
    void loadUrl(const QString& url);

    // 关闭标签页专用：断开回调后异步关闭 CEF 浏览器，
    // 本窗口随即随 Qt 对象一起销毁（CEF 子窗口随父窗口销毁）
    void closeAndDelete();

    // 导航操作
    void goBack();
    void goForward();
    void reload();
    void stop();

    bool canGoBack() const    { return m_canGoBack; }
    bool canGoForward() const { return m_canGoForward; }
    QString currentUrl() const { return m_currentUrl; }
    QString currentTitle() const { return m_currentTitle; }

signals:
    void titleChanged(const QString& title);
    void urlChanged(const QString& url);
    void loadingStateChanged(bool loading, bool canGoBack, bool canGoForward);
    // 网页请求弹出新窗口（target=_blank / window.open），请求改为新标签页打开
    void popupRequested(const QString& url);
    // 网页内按快捷键 Ctrl+D 请求收藏
    void bookmarkRequested();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool nativeEvent(const QByteArray& eventType, void* message, long* result) override;

private:
    void createBrowserIfNeeded();
    void resizeBrowser();
    void subclassCefWindows();

    // 用 CefRefPtr 持有客户端：CEF 在浏览器拆除后会释放自己的引用，
    // 裸指针会变成悬垂指针；这里保活直到视图析构
    CefRefPtr<BrowserClient> m_client;
    bool m_browserCreated = false;
    bool m_closeInitiated = false; // closeAndDelete 已发起关闭，析构时不再重复关闭
    QString m_pendingUrl;   // 浏览器创建前暂存的 URL
    QString m_currentUrl;
    QString m_currentTitle;
    bool m_canGoBack    = false;
    bool m_canGoForward = false;
};
