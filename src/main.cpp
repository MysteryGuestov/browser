#include <QApplication>
#include <QDebug>
#include <Windows.h>

#include "core/CefManager.h"
#include "ui/MainWindow.h"

// ============================================================
// 程序入口
// 集成顺序：CEF 子进程检测 → Qt 初始化 → CEF 初始化 → 主窗口
// ============================================================
int main(int argc, char* argv[])
{
    // ---------- 0. 进程级 DPI 感知（必须在任何窗口创建之前） ----------
    // 不设置的话顶层窗口会被 DWM 当作 DPI 不感知做位图缩放，
    // 表现为整个窗口内容被放大、右侧控件被裁出窗口外
    if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
        SetProcessDPIAware(); // 老系统兜底

    // ---------- 1. CEF 子进程检测（必须在 Qt 之前） ----------
    HINSTANCE hInstance = GetModuleHandle(nullptr);
    int cefExitCode = 0;

    // 仅做子进程检测，不真正初始化
    {
        CefMainArgs mainArgs(hInstance);
        cefExitCode = CefExecuteProcess(mainArgs, nullptr, nullptr);
        if (cefExitCode >= 0)
        {
            // 这是 CEF 子进程，直接返回
            return cefExitCode;
        }
    }

    // ---------- 2. Qt 初始化 ----------
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    // 使用系统真实缩放比例（150% 就是 1.5），不要取整成 2.0，
    // 否则窗口会比原生程序大 1/3，还原时甚至超出屏幕
    QApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("天际快车浏览器"));
    app.setOrganizationName(QStringLiteral("Demo"));

    // ---------- 3. CEF 初始化 ----------
    int exitCode = 0;
    if (!CefManager::instance().initialize(hInstance, exitCode))
    {
        if (exitCode >= 0)
            return exitCode; // 子进程

        qWarning() << "CEF init failed!";
        return -1;
    }

    qDebug() << "CEF init success";

    // ---------- 4. 显示主窗口（最大化） ----------
    MainWindow mainWindow;
    mainWindow.showMaximized();

    // ---------- 5. Qt 事件循环 ----------
    int result = app.exec();

    // ---------- 6. 清理 ----------
    CefManager::instance().shutdown();

    return result;
}
