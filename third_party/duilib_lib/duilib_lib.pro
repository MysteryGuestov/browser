# ============================================================
# DuiLib 静态库工程
# 编译 DuiLib 源码，生成 DuiLib.lib
# ============================================================

TEMPLATE = lib
TARGET = DuiLib
CONFIG += staticlib c++17
CONFIG -= qt

# DuiLib 源码根目录
DUILIB_ROOT = $$PWD/../duilib

# 输出目录（统一的第三方库目录）
DESTDIR = $$PWD/../libs

INCLUDEPATH += \
    $$DUILIB_ROOT \
    $$DUILIB_ROOT/DuiLib

DEFINES += \
    WIN32 \
    _WINDOWS \
    UNICODE \
    _UNICODE \
    UILIB_STATIC \
    _CRT_SECURE_NO_WARNINGS \
    _HAS_STD_BYTE=0

# 取消 _DLL 定义，强制使用静态运行时（避免 __imp_ 前缀符号）
QMAKE_CXXFLAGS += /U_DLL /D_CRTIMP=

# 注意：不要定义 NOMINMAX，DuiLib 需要 windows.h 提供的 min/max 宏

# 静态运行时库（强制 /MT，避免 qmake mkspecs 覆盖为 /MD）
# qmake 使用 -MD（短横线），需要同时移除 /MD 和 -MD
CONFIG(debug, debug|release) {
    QMAKE_CXXFLAGS_DEBUG -= /MDd
    QMAKE_CXXFLAGS_DEBUG -= -MDd
    QMAKE_CXXFLAGS_DEBUG += /MTd
} else {
    QMAKE_CXXFLAGS_RELEASE -= /MD
    QMAKE_CXXFLAGS_RELEASE -= -MD
    QMAKE_CXXFLAGS_RELEASE += /MT
}

# 强制包含兼容头文件（解决 min/max/lengthof 宏找不到的问题）
QMAKE_CXXFLAGS += /FI\"$$PWD/duilib_force_include.h\"

# DuiLib 头文件
HEADERS += \
    $$files($$DUILIB_ROOT/DuiLib/*.h) \
    $$files($$DUILIB_ROOT/DuiLib/Control/*.h) \
    $$files($$DUILIB_ROOT/DuiLib/Core/*.h) \
    $$files($$DUILIB_ROOT/DuiLib/Layout/*.h) \
    $$files($$DUILIB_ROOT/DuiLib/Utils/*.h)

# DuiLib 源文件（用 files() 展开通配符，避免 nmake 解析错误）
SOURCES += \
    $$DUILIB_ROOT/DuiLib/UIlib.cpp \
    $$DUILIB_ROOT/DuiLib/StdAfx.cpp \
    $$DUILIB_ROOT/DuiLib/Utils/stb_image.c \
    $$files($$DUILIB_ROOT/DuiLib/Control/*.cpp) \
    $$files($$DUILIB_ROOT/DuiLib/Core/*.cpp) \
    $$files($$DUILIB_ROOT/DuiLib/Layout/*.cpp) \
    $$files($$DUILIB_ROOT/DuiLib/Utils/*.cpp)

# 系统库
LIBS += -lcomctl32 -lole32 -loleaut32 -luuid -lwinmm -lgdi32 -luser32 -ladvapi32 -lshell32 -lgdiplus
