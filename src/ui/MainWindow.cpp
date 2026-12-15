#include "MainWindow.h"
#include "ui_MainWindow.h"

#include "BrowserView.h"
#include "../core/CefManager.h"
#include "../duilib/DuiChromeBar.h"
#include "WindowHitTest.h"

#include <QStackedWidget>
#include <QCloseEvent>
#include <QShortcut>
#include <QDateTime>
#include <Windows.h>
#include <windowsx.h>
#include <dwmapi.h>

MainWindow* MainWindow::s_instance = nullptr;

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    // 无边框窗口：标题栏由 DuiChromeBar（chrome.xml）实现
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);

    // 加载 Qt Designer 设计的界面（窗口标题/初始尺寸在 .ui 中配置）
    ui->setupUi(this);

    // 顶部栏设计高度 112（36+40+36），单位为 Qt 逻辑像素：
    // Qt 会按 devicePixelRatio 换算成物理像素设置原生窗口尺寸，
    // DuiLib 侧再按实际物理高度等比放大内容（DuiChromeWindow::applyDpiScale）
    ui->duiChromeBar->setFixedHeight(112);

    // 启动 CEF 消息循环定时器（10ms 触发一次）
    connect(&m_cefTimer, &QTimer::timeout, this, &MainWindow::onCefMessageLoop);
    m_cefTimer.start(10);

    // ============ 顶部栏信号（全部来自 DuiChromeBar） ============
    auto* chrome = ui->duiChromeBar;

    // 标签
    connect(chrome, &DuiChromeBar::newTabRequested, this, [this]() { createNewTab(); });
    connect(chrome, &DuiChromeBar::tabActivated, this, &MainWindow::onTabChanged);
    connect(chrome, &DuiChromeBar::tabCloseRequested, this, &MainWindow::closeTab);

    // 导航
    connect(chrome, &DuiChromeBar::navBack, this, &MainWindow::onBack);
    connect(chrome, &DuiChromeBar::navForward, this, &MainWindow::onForward);
    connect(chrome, &DuiChromeBar::navReload, this, &MainWindow::onReload);
    connect(chrome, &DuiChromeBar::navHome, this, [this]() {
        BrowserView* view = currentView();
        if (view)
            view->loadUrl(QStringLiteral("https://www.baidu.com"));
    });
    connect(chrome, &DuiChromeBar::urlEntered, this, [this](const QString& url) {
        BrowserView* view = currentView();
        if (view && !url.trimmed().isEmpty())
            view->loadUrl(url.trimmed());
    });

    // 书签与收藏
    chrome->loadBookmarks();
    connect(chrome, &DuiChromeBar::bookmarkClicked, this, [this](const QString& url) {
        BrowserView* view = currentView();
        if (view)
        {
            ui->duiChromeBar->setAddressText(url);
            view->loadUrl(url);
        }
    });
    connect(chrome, &DuiChromeBar::openUrlInNewTab, this, [this](const QString& url) {
        createNewTab(url);
    });
    connect(chrome, &DuiChromeBar::favStarClicked, this, &MainWindow::bookmarkCurrentPage);
    connect(chrome, &DuiChromeBar::bookmarksChanged, this, &MainWindow::updateFavStarState);

    // Ctrl+D 收藏当前网页
    auto* favShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+D")), this);
    connect(favShortcut, &QShortcut::activated, this, &MainWindow::bookmarkCurrentPage);

    // 窗口按钮 / 双击标题栏
    connect(chrome, &DuiChromeBar::minRequested, this, &QWidget::showMinimized);
    connect(chrome, &DuiChromeBar::maxRequested, this, [this]() {
        if (isMaximized())
            showNormal();
        else
            showMaximized();
    });
    connect(chrome, &DuiChromeBar::closeRequested, this, &QWidget::close);

    // Ctrl+W 关闭当前标签页（与 Edge 一致）
    auto* closeShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+W")), this);
    connect(closeShortcut, &QShortcut::activated, this, [this]() {
        closeTab(ui->stackedWidget->currentIndex());
    });

    // 开启 Windows DWM 原生阴影
    HWND hwnd = reinterpret_cast<HWND>(winId());
    MARGINS margins = { 0, 0, 0, 1 };
    ::DwmExtendFrameIntoClientArea(hwnd, &margins);

    // 设置窗口原生图标（确保任务栏与 Alt+Tab 在深色背景下清晰无白边）
    HINSTANCE hInst = ::GetModuleHandleW(nullptr);
    HICON hIconBig = (HICON)::LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
        ::GetSystemMetrics(SM_CXICON), ::GetSystemMetrics(SM_CYICON), LR_SHARED);
    HICON hIconSmall = (HICON)::LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
        ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    if (hIconBig) ::SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)hIconBig);
    if (hIconSmall) ::SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hIconSmall);

    // 初始化窗口外边框（非最大化时保留 1px 高对比度边框）
    updateWindowBorder();

    // 注册全局鼠标与消息钩子，让拖拽缩放与 Ctrl+D 快捷键在 CEF/DuiLib 子窗口下也能稳定触发
    s_instance = this;
    m_mouseHook = ::SetWindowsHookEx(WH_MOUSE, MouseHookProc, nullptr, ::GetCurrentThreadId());
    m_getMessageHook = ::SetWindowsHookEx(WH_GETMESSAGE, GetMessageHookProc, nullptr, ::GetCurrentThreadId());

    // 默认创建一个标签页
    createNewTab("https://www.baidu.com");
}

MainWindow::~MainWindow()
{
    if (m_getMessageHook)
    {
        ::UnhookWindowsHookEx(m_getMessageHook);
        m_getMessageHook = nullptr;
    }
    if (m_mouseHook)
    {
        ::UnhookWindowsHookEx(m_mouseHook);
        m_mouseHook = nullptr;
    }
    if (s_instance == this)
        s_instance = nullptr;

    m_cefTimer.stop();
    delete ui;
}

void MainWindow::createNewTab(const QString& url)
{
    auto* view = new BrowserView(ui->stackedWidget);
    int index = ui->stackedWidget->addWidget(view);

    QString title = QStringLiteral("新标签页");
    ui->duiChromeBar->addTab(title);
    ui->duiChromeBar->setCurrentTab(index);
    ui->stackedWidget->setCurrentIndex(index);

    // 绑定标签页事件
    connect(view, &BrowserView::titleChanged, this, [this, view](const QString& t) {
        int idx = ui->stackedWidget->indexOf(view);
        if (idx >= 0)
            ui->duiChromeBar->setTabTitle(idx, t.isEmpty() ? QStringLiteral("新标签页") : t.left(20));

        if (view == currentView())
        {
            QString u = view->currentUrl();
            if (!u.isEmpty() && !t.trimmed().isEmpty())
                ui->duiChromeBar->updateBookmarkTitle(u, t.trimmed());
        }
    });

    connect(view, &BrowserView::urlChanged, this, [this, view](const QString& u) {
        if (view == currentView())
        {
            ui->duiChromeBar->setAddressText(u);
            updateFavStarState();
        }
    });

    connect(view, &BrowserView::loadingStateChanged, this,
            [this](bool, bool, bool) { updateNavButtons(); });

    // 网页请求弹窗改为新标签页打开
    connect(view, &BrowserView::popupRequested, this,
            [this](const QString& u) { createNewTab(u); });

    // 网页内按下 Ctrl+D
    connect(view, &BrowserView::bookmarkRequested, this, &MainWindow::bookmarkCurrentPage);

    if (!url.isEmpty())
        view->loadUrl(url);
}

void MainWindow::closeTab(int index)
{
    QWidget* w = ui->stackedWidget->widget(index);
    ui->duiChromeBar->removeTab(index);
    ui->stackedWidget->removeWidget(w);

    // 先移出布局再销毁：closeAndDelete 会关闭 CEF 浏览器并 deleteLater
    auto* view = qobject_cast<BrowserView*>(w);
    if (view)
        view->closeAndDelete();
    else if (w)
        w->deleteLater();

    // 至少保留一个标签页
    if (ui->stackedWidget->count() == 0)
    {
        createNewTab();
        return;
    }

    // 同步剩余标签的选中态与地址栏/导航按钮
    onTabChanged(ui->stackedWidget->currentIndex());
}

void MainWindow::onBack()
{
    BrowserView* view = currentView();
    if (view)
        view->goBack();
}

void MainWindow::onForward()
{
    BrowserView* view = currentView();
    if (view)
        view->goForward();
}

void MainWindow::onReload()
{
    BrowserView* view = currentView();
    if (view)
        view->reload();
}

void MainWindow::onTabChanged(int index)
{
    // 同步内容区
    if (index >= 0 && index < ui->stackedWidget->count())
        ui->stackedWidget->setCurrentIndex(index);
    ui->duiChromeBar->setCurrentTab(ui->stackedWidget->currentIndex());

    BrowserView* view = currentView();
    if (view)
        ui->duiChromeBar->setAddressText(view->currentUrl());
    else
        ui->duiChromeBar->setAddressText(QString());
    updateNavButtons();
    updateFavStarState();
}

void MainWindow::onCefMessageLoop()
{
    CefManager::instance().doMessageLoopWork();
}

void MainWindow::updateNavButtons()
{
    BrowserView* view = currentView();
    if (view)
        ui->duiChromeBar->setNavEnabled(view->canGoBack(), view->canGoForward());
    else
        ui->duiChromeBar->setNavEnabled(false, false);
}

BrowserView* MainWindow::currentView() const
{
    return qobject_cast<BrowserView*>(ui->stackedWidget->currentWidget());
}

void MainWindow::bookmarkCurrentPage()
{
    static qint64 s_lastTick = 0;
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - s_lastTick < 300)
        return;
    s_lastTick = now;

    BrowserView* view = currentView();
    if (!view)
        return;

    QString url = view->currentUrl().trimmed();
    if (url.isEmpty() || url == QStringLiteral("about:blank"))
        return;

    QString title = view->currentTitle().trimmed();
    if (title.isEmpty())
        title = url;

    if (ui->duiChromeBar->hasBookmark(url))
    {
        ui->duiChromeBar->removeBookmarkByUrl(url);
    }
    else
    {
        ui->duiChromeBar->addBookmark(title, url);
    }

    updateFavStarState();
}

void MainWindow::updateFavStarState()
{
    BrowserView* view = currentView();
    if (!view)
    {
        ui->duiChromeBar->setFavStarState(false);
        return;
    }
    QString url = view->currentUrl().trimmed();
    bool isBookmarked = !url.isEmpty() && ui->duiChromeBar->hasBookmark(url);
    ui->duiChromeBar->setFavStarState(isBookmarked);
}

// ============================================================
// 无边框窗口与边框渲染支持
// ============================================================
void MainWindow::updateWindowBorder()
{
    if (isMaximized())
    {
        ui->mainLayout->setContentsMargins(0, 0, 0, 0);
        setStyleSheet(QStringLiteral(
            "QMainWindow, QWidget#centralwidget { background: #FFFFFF; border: none; }"
            "QStackedWidget#stackedWidget { background: #FFFFFF; border: none; }"));
    }
    else
    {
        // 还原状态下四周预留 1 像素高对比度深色边框（#707070），在任何白色背景下都有清晰边界
        ui->mainLayout->setContentsMargins(1, 1, 1, 1);
        setStyleSheet(QStringLiteral(
            "QMainWindow { background: #707070; border: none; }"
            "QWidget#centralwidget { background: #707070; border: none; }"
            "QStackedWidget#stackedWidget { background: #FFFFFF; border: none; }"));
    }
}

void MainWindow::changeEvent(QEvent* event)
{
    // 窗口状态变化时切换顶部栏"最大化/还原"图标，并同步边框状态
    if (event->type() == QEvent::WindowStateChange)
    {
        ui->duiChromeBar->setMaximized(isMaximized());
        updateWindowBorder();
    }
    QMainWindow::changeEvent(event);
}

LRESULT CALLBACK MainWindow::MouseHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION && s_instance)
    {
        static bool s_inSizing = false;
        if (!s_inSizing)
        {
            HWND mainHwnd = reinterpret_cast<HWND>(s_instance->winId());
            if (mainHwnd && ::IsWindow(mainHwnd) && !::IsZoomed(mainHwnd) && !::IsIconic(mainHwnd))
            {
                auto* pm = reinterpret_cast<MOUSEHOOKSTRUCT*>(lParam);
                if (pm && (pm->hwnd == mainHwnd || ::IsChild(mainHwnd, pm->hwnd)))
                {
                    int ht = HitTestWindowBorder(mainHwnd, pm->pt);
                    if (ht != HTCLIENT && ht != HTNOWHERE)
                    {
                        if (wParam == WM_MOUSEMOVE)
                        {
                            LPCTSTR cur = GetResizeCursor(ht);
                            if (cur)
                                ::SetCursor(::LoadCursor(nullptr, cur));
                        }
                        else if (wParam == WM_LBUTTONDOWN)
                        {
                            s_inSizing = true;
                            ::ReleaseCapture();
                            ::SendMessage(mainHwnd, WM_NCLBUTTONDOWN, ht, MAKELPARAM(pm->pt.x, pm->pt.y));
                            s_inSizing = false;
                            return 1; // 阻止子窗口接收此点击，进入系统原生尺寸调整循环
                        }
                    }
                }
            }
        }
    }
    return ::CallNextHookEx(nullptr, nCode, wParam, lParam);
}

LRESULT CALLBACK MainWindow::GetMessageHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION && s_instance && lParam)
    {
        MSG* pMsg = reinterpret_cast<MSG*>(lParam);
        if (pMsg->message == WM_KEYDOWN && (pMsg->wParam == 'D' || pMsg->wParam == 'd'))
        {
            if (::GetKeyState(VK_CONTROL) < 0)
            {
                s_instance->bookmarkCurrentPage();
            }
        }
    }
    return ::CallNextHookEx(nullptr, nCode, wParam, lParam);
}

bool MainWindow::nativeEvent(const QByteArray& eventType, void* message, long* result)
{
    MSG* msg = static_cast<MSG*>(message);

    // 最大化时限制在工作区内，避免无边框窗口遮住任务栏，同时设置最小窗口尺寸
    if (msg->message == WM_GETMINMAXINFO)
    {
        HMONITOR hMonitor = ::MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = { sizeof(mi) };
        if (::GetMonitorInfo(hMonitor, &mi))
        {
            MINMAXINFO* mmi = reinterpret_cast<MINMAXINFO*>(msg->lParam);
            mmi->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
            mmi->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
            mmi->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
            mmi->ptMaxSize.y = mi.rcWork.bottom - mi.rcMonitor.top;
            mmi->ptMinTrackSize.x = 600;
            mmi->ptMinTrackSize.y = 400;
            *result = 0;
            return true;
        }
    }
    // 非最大化状态下检测窗口边缘与四角，提供 8 方向边框缩放能力
    else if (msg->message == WM_NCHITTEST)
    {
        if (!::IsZoomed(msg->hwnd))
        {
            POINT pt = { GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam) };
            int ht = HitTestWindowBorder(msg->hwnd, pt);
            if (ht != HTCLIENT && ht != HTNOWHERE)
            {
                *result = ht;
                return true;
            }
        }
    }
    else if (msg->message == WM_SETCURSOR)
    {
        int ht = LOWORD(msg->lParam);
        LPCTSTR cur = GetResizeCursor(ht);
        if (cur)
        {
            ::SetCursor(::LoadCursor(nullptr, cur));
            *result = TRUE;
            return true;
        }
    }

    return QMainWindow::nativeEvent(eventType, message, result);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    // 关闭所有浏览器实例后再退出
    while (ui->stackedWidget->count() > 0)
    {
        QWidget* w = ui->stackedWidget->widget(0);
        ui->stackedWidget->removeWidget(w);
        delete w;
    }

    m_cefTimer.stop();
    CefManager::instance().shutdown();

    QMainWindow::closeEvent(event);
}
