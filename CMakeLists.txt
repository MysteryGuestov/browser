cmake_minimum_required(VERSION 3.16)
project(QCefDuilibBrowser LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============================================================
# 第三方库路径配置（请根据本机实际路径修改）
# ============================================================
# Qt 路径（也可通过 -DCMAKE_PREFIX_PATH 传入）
if(NOT DEFINED CMAKE_PREFIX_PATH)
    set(CMAKE_PREFIX_PATH "E:/soft/qt/5.15.2/msvc2019_64")
endif()

# CEF 二进制发行版路径（需自行下载并解压）
# 下载地址: https://cef-builds.spotifycdn.com/index.html
if(NOT DEFINED CEF_ROOT)
    set(CEF_ROOT "${CMAKE_SOURCE_DIR}/third_party/cef_binary")
endif()

# DuiLib 源码路径（需自行编译或使用预编译库）
# 推荐: https://github.com/duilib/duilib
if(NOT DEFINED DUILIB_ROOT)
    set(DUILIB_ROOT "${CMAKE_SOURCE_DIR}/third_party/duilib")
endif()

# ============================================================
# Qt
# ============================================================
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt5 REQUIRED COMPONENTS Core Gui Widgets)

# ============================================================
# CEF
# ============================================================
if(NOT EXISTS "${CEF_ROOT}/include/cef_app.h")
    message(WARNING "CEF 未找到，请将 CEF 二进制包解压至 ${CEF_ROOT}")
endif()

include_directories(
    ${CEF_ROOT}
    ${CEF_ROOT}/include
)

# libcef_dll_wrapper 源码（需要作为子模块编译）
add_subdirectory(${CEF_ROOT} cef_binary_build EXCLUDE_FROM_ALL)

# ============================================================
# DuiLib
# ============================================================
if(NOT EXISTS "${DUILIB_ROOT}/DuiLib/UIDefine.h")
    message(WARNING "DuiLib 未找到，请将 DuiLib 源码放至 ${DUILIB_ROOT}")
endif()

include_directories(${DUILIB_ROOT})
link_directories(${DUILIB_ROOT}/lib)

# ============================================================
# 源文件
# ============================================================
set(SRC_FILES
    src/main.cpp
    src/core/CefManager.h
    src/core/CefManager.cpp
    src/browser/BrowserApp.h
    src/browser/BrowserApp.cpp
    src/browser/BrowserClient.h
    src/browser/BrowserClient.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/ui/BrowserView.h
    src/ui/BrowserView.cpp
    src/duilib/DuiToolBar.h
    src/duilib/DuiToolBar.cpp
)

add_executable(${PROJECT_NAME} WIN32 ${SRC_FILES})

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt5::Core
    Qt5::Gui
    Qt5::Widgets
    libcef_dll_wrapper
    ${CEF_ROOT}/$<$<CONFIG:Debug>:Debug>$<$<CONFIG:Release>:Release>/libcef.lib
    DuiLib
)

# CEF Windows 编译选项
if(WIN32)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        WIN32 _WINDOWS
        UNICODE _UNICODE
        NOMINMAX
    )
endif()

# 拷贝 CEF 运行时文件到输出目录（低优化版本：仅提示，实际部署脚本后续补充）
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E echo "请手动拷贝 CEF 运行库 (libcef.dll 等) 到输出目录"
)
