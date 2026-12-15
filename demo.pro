# ============================================================
# QCefDuilibBrowser 主程序工程
# 仅包含业务代码，链接预编译的 CEF wrapper 和 DuiLib 静态库
#
# 前置条件：
#   先运行一次 build_deps.bat 编译第三方库到 third_party/libs/
# ============================================================

TEMPLATE = app
TARGET = QCefDuilibBrowser
CONFIG += c++17

QT += core gui widgets

# ============================================================
# 路径配置
# ============================================================
CEF_ROOT      = $$PWD/third_party/cef_binary
DUILIB_ROOT   = $$PWD/third_party/duilib
THIRDPARTY_LIB_DIR = $$PWD/third_party/libs

# 输出目录
DESTDIR = $$PWD/bin

# ============================================================
# 源文件（仅业务代码）
# ============================================================
SOURCES += \
    src/main.cpp \
    src/core/CefManager.cpp \
    src/browser/BrowserApp.cpp \
    src/browser/BrowserClient.cpp \
    src/ui/MainWindow.cpp \
    src/ui/BrowserView.cpp \
    src/duilib/DuiChromeBar.cpp

HEADERS += \
    src/core/CefManager.h \
    src/browser/BrowserApp.h \
    src/browser/BrowserClient.h \
    src/ui/MainWindow.h \
    src/ui/BrowserView.h \
    src/duilib/DuiChromeBar.h \
    src/ui/WindowHitTest.h

FORMS += \
    src/ui/MainWindow.ui

# 应用图标（嵌入 exe 资源）
RC_FILE += resources/app.rc

# ============================================================
# 头文件包含路径
# ============================================================
INCLUDEPATH += \
    src \
    $$CEF_ROOT \
    $$CEF_ROOT/include \
    $$DUILIB_ROOT \
    $$DUILIB_ROOT/DuiLib

# ============================================================
# 预处理器定义
# ============================================================
DEFINES += \
    WIN32 \
    _WINDOWS \
    UNICODE \
    _UNICODE \
    NOMINMAX \
    WIN32_LEAN_AND_MEAN \
    _CRT_SECURE_NO_WARNINGS \
    UILIB_STATIC \
    _HAS_STD_BYTE=0

# ============================================================
# 链接库（仅链接预编译产物，不参与其编译）
# ============================================================

# 运行时库（与第三方库匹配，强制 /MT 避免 Qt mkspecs 覆盖为 /MD）
# qmake 使用 -MD（短横线），需要同时移除 /MD 和 -MD
CONFIG(debug, debug|release) {
    QMAKE_CXXFLAGS_DEBUG -= /MDd
    QMAKE_CXXFLAGS_DEBUG -= -MDd
    QMAKE_CXXFLAGS_DEBUG += /MTd /utf-8
    CEF_LIB_DIR = $$CEF_ROOT/Debug
} else {
    QMAKE_CXXFLAGS_RELEASE -= /MD
    QMAKE_CXXFLAGS_RELEASE -= -MD
    QMAKE_CXXFLAGS_RELEASE += /MT /utf-8
    CEF_LIB_DIR = $$CEF_ROOT/Release
}

# 预编译的第三方静态库（由 build_deps.bat 生成）
LIBS += \
    -L$$THIRDPARTY_LIB_DIR -lcef_dll_wrapper -lDuiLib \
    -L$$CEF_LIB_DIR -llibcef

# Windows 系统库
LIBS += \
    -lcomctl32 -lole32 -loleaut32 -luuid \
    -lwinmm -lgdi32 -luser32 -ladvapi32 -lshell32 \
    -ldwmapi -lcomdlg32 -limm32 -lopengl32 -lshlwapi -lgdiplus

# ============================================================
# 依赖检查（友好提示）
# ============================================================
!exists($$THIRDPARTY_LIB_DIR/cef_dll_wrapper.lib) {
    warning("未找到 cef_dll_wrapper.lib，请先运行 build_deps.bat 编译第三方库")
}
!exists($$THIRDPARTY_LIB_DIR/DuiLib.lib) {
    warning("未找到 DuiLib.lib，请先运行 build_deps.bat 编译第三方库")
}

# ============================================================
# 构建后自动拷贝运行时文件
# ============================================================
CEF_RESOURCE_DIR = $$CEF_ROOT/Resources

DESTDIR_WIN         = $$replace(DESTDIR, "/", "\\")
CEF_LIB_DIR_WIN     = $$replace(CEF_LIB_DIR, "/", "\\")
CEF_RESOURCE_DIR_WIN = $$replace(CEF_RESOURCE_DIR, "/", "\\")
SKIN_SRC            = $$PWD/resources/skin
SKIN_SRC_WIN        = $$replace(SKIN_SRC, "/", "\\")

QMAKE_POST_LINK += \
    xcopy /Y /D \"$$CEF_LIB_DIR_WIN\\*.dll\" \"$$DESTDIR_WIN\\\" & \
    xcopy /Y /D \"$$CEF_LIB_DIR_WIN\\*.bin\" \"$$DESTDIR_WIN\\\" & \
    xcopy /Y /D /E /I \"$$CEF_RESOURCE_DIR_WIN\\*\" \"$$DESTDIR_WIN\\\" & \
    xcopy /Y /D /E /I \"$$SKIN_SRC_WIN\" \"$$DESTDIR_WIN\\skin\"
