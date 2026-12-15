# 第三方依赖说明

本目录用于存放以下第三方库，**需要用户自行下载并解压到对应目录**：

## 1. CEF (Chromium Embedded Framework)

- **目录**: `cef_binary/`
- **下载**: https://cef-builds.spotifycdn.com/index.html
- **推荐版本**: Windows 64-bit Standard Distribution
- **解压后结构**:
  ```
  cef_binary/
  ├── include/
  │   ├── cef_app.h
  │   └── ...
  ├── Release/
  │   ├── libcef.dll
  │   └── libcef.lib
  ├── Debug/
  │   ├── libcef.dll
  │   └── libcef.lib
  ├── Resources/
  │   ├── cef.pak
  │   ├── cef_100_percent.pak
  │   └── ...
  └── CMakeLists.txt
  ```

## 2. DuiLib

- **目录**: `duilib/`
- **下载**: https://github.com/duilib/duilib
- **编译**: 用 Visual Studio 打开 `DuiLib.sln` 编译生成 `DuiLib.lib`
- **结构**:
  ```
  duilib/
  ├── DuiLib/
  │   ├── UIDefine.h
  │   ├── UIlib.h
  │   └── ...
  └── lib/
      └── DuiLib.lib
  ```

## 注意

- Qt 5.15.2 (MSVC 2019 64-bit) 请通过 `CMAKE_PREFIX_PATH` 指定
- CEF 需要将 `libcef_dll_wrapper` 作为子项目编译，CEF 发行版自带 CMake 工程
