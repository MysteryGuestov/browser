#pragma once

#include <Windows.h>
#include <QMainWindow>
#include <QTimer>

class BrowserView;

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

// 主窗口：Qt 框架 + CEF 渲染 + DuiLib 整窗顶部栏
// 顶部（标签/导航/地址/书签/窗口按钮）由 DuiChromeBar（chrome.xml）实现，
// 内容区为 QStackedWidget + BrowserView
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool nativeEvent(const QByteArray& eventType, void* message, long* result) override;

private slots:
    void createNewTab(const QString& url = QString());
    void closeTab(int index);
    void onBack();
    void onForward();
    void onReload();
    void onTabChanged(int index);
    void onCefMessageLoop();
    void bookmarkCurrentPage();

private:
    void updateNavButtons();
    void updateWindowBorder();
    void updateFavStarState();
    BrowserView* currentView() const;

    // 鼠标全局钩子（拦截子窗口上的边框点击与鼠标移动，提供全方位边框缩放能力）
    static LRESULT CALLBACK MouseHookProc(int nCode, WPARAM wParam, LPARAM lParam);
    // 线程消息钩子（拦截子窗口如 CEF 上的 Ctrl+D 快捷键）
    static LRESULT CALLBACK GetMessageHookProc(int nCode, WPARAM wParam, LPARAM lParam);
    static MainWindow* s_instance;
    HHOOK m_mouseHook = nullptr;
    HHOOK m_getMessageHook = nullptr;

    // Qt Designer 生成的 UI（duiChromeBar + stackedWidget）
    Ui::MainWindow* ui = nullptr;

    // CEF 消息循环定时器
    QTimer m_cefTimer;
};
