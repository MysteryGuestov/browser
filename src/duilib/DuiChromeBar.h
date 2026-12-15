#pragma once

#include <QWidget>
#include <QVector>
#include <QStringList>
#include <memory>

// 前置声明 DuiLib 类，避免头文件污染 Qt 代码
namespace DuiLib {
    class CControlUI;
    class CButtonUI;
    class CEditUI;
    class CHorizontalLayoutUI;
}

class DuiChromeWindow;

struct BookmarkItem {
    QString title;
    QString url;
};

// DuiLib 整窗顶部栏：标签栏 + 窗口按钮 + 导航栏 + 地址栏 + 书签栏
// 皮肤：resources/skin/chrome.xml
// Qt 侧只持有本 QWidget，内部嵌入 DuiLib 子窗口；
// 交互事件通过 signals 转发给 MainWindow，状态更新通过公开 API 写入
class DuiChromeBar : public QWidget
{
    Q_OBJECT

public:
    explicit DuiChromeBar(QWidget* parent = nullptr);
    ~DuiChromeBar() override;

    // ---------- 标签管理（索引与 QStackedWidget 页序一致） ----------
    int  addTab(const QString& title);          // 返回新标签索引
    void removeTab(int index);
    void setCurrentTab(int index);
    void setTabTitle(int index, const QString& title);
    int  tabCount() const { return m_tabIds.size(); }

    // ---------- 导航区状态 ----------
    void setAddressText(const QString& text);
    void setNavEnabled(bool back, bool forward);
    void setMaximized(bool maximized);          // 切换最大化/还原图标
    void setFavStarState(bool isBookmarked);    // 切换收藏星号状态 (☆ / ★)

    // ---------- 书签管理 ----------
    void addBookmark(const QString& title, const QString& url);
    void removeBookmark(int index);
    void removeBookmarkByUrl(const QString& url);
    bool hasBookmark(const QString& url) const;
    void updateBookmarkTitle(const QString& url, const QString& title);
    void loadBookmarks();
    void saveBookmarks();
    const QVector<BookmarkItem>& bookmarks() const { return m_bookmarks; }

signals:
    void newTabRequested();
    void tabActivated(int index);
    void tabCloseRequested(int index);

    void navBack();
    void navForward();
    void navReload();
    void navHome();
    void urlEntered(const QString& url);
    void bookmarkClicked(const QString& url);
    void openUrlInNewTab(const QString& url);
    void favStarClicked();
    void bookmarksChanged();

    void minRequested();
    void maxRequested();
    void closeRequested();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool nativeEvent(const QByteArray& eventType, void* message, long* result) override;

private:
    void createDuiWindow();
    void destroyDuiWindow();
    void updateDuiSize();
    void applyTabStyles();                      // 按 m_currentIndex 刷新标签配色

    std::unique_ptr<DuiChromeWindow> m_duiWindow;
    bool m_duiCreated = false;

    // 动态标签：id 列表（顺序 = 显示顺序 = 索引），id 递增不复用
    QVector<int> m_tabIds;
    QStringList  m_tabTitles;
    int m_nextTabId = 0;
    int m_currentIndex = -1;

    // 动态书签列表
    QVector<BookmarkItem> m_bookmarks;

    // DuiLib 窗口创建前的暂存状态（创建时一次性同步）
    QString m_pendingAddress;
    bool m_pendingNavBack = false;
    bool m_pendingNavForward = false;
    bool m_pendingFavStar = false;
    bool m_maximized = false;

    friend class DuiChromeWindow;               // 事件分发需要读写上述状态
};
