#include "BrowserApp.h"

void BrowserApp::OnContextInitialized()
{
    // CEF 上下文初始化完成
    // 此处可注册自定义 scheme、创建初始浏览器等
    // 低优化版本：留空，由 Qt 侧主动创建浏览器窗口
}
