# ============================================================
# 第三方依赖库编译脚本 (PowerShell 版本)
# 使用 VS 2019 官方 DevShell 模块加载编译环境
# 输出: third_party/libs/cef_dll_wrapper.lib 和 DuiLib.lib
# ============================================================
param(
    [ValidateSet("debug", "release")]
    [string]$Config = "release"
)

$ErrorActionPreference = "Stop"

# ---------- 路径配置 ----------
$VS_PATH      = "C:\Program Files (x86)\Microsoft Visual Studio\2019\Community"
$QT_PATH      = "E:\soft\qt\5.15.2\msvc2019_64"
$PROJECT_ROOT = Split-Path -Parent $MyInvocation.MyCommand.Path
$BUILD_DIR    = Join-Path $PROJECT_ROOT "third_party\build_deps"
$LIBS_DIR     = Join-Path $PROJECT_ROOT "third_party\libs"

Write-Host "============================================================"
Write-Host " Third-party dependencies build script"
Write-Host " Config: $Config"
Write-Host " Output: $LIBS_DIR"
Write-Host "============================================================"

# ---------- 加载 VS DevShell 模块 ----------
Write-Host "`n[*] Loading VS DevShell module..."
$devShellDll = Join-Path $VS_PATH "Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
if (-not (Test-Path $devShellDll)) {
    Write-Error "DevShell module not found: $devShellDll"
    exit 1
}
Import-Module $devShellDll
Enter-VsDevShell -VsInstallPath $VS_PATH -DevCmdArguments "-arch=x64 -host_arch=x64" -SkipAutomaticLocation | Out-Null

# ---------- 配置 Qt 环境 ----------
$env:PATH = "$QT_PATH\bin;$env:PATH"

# ---------- 创建目录 ----------
New-Item -ItemType Directory -Path $BUILD_DIR -Force | Out-Null
New-Item -ItemType Directory -Path $LIBS_DIR -Force | Out-Null

# ---------- 通用编译函数 ----------
function Build-Library {
    param(
        [string]$Name,
        [string]$ProFile,
        [string]$LibFile
    )

    Write-Host "`n[*] Building $Name ..."
    $buildSubDir = Join-Path $BUILD_DIR $Name

    # 清理旧构建目录，确保 /FI 强制包含头文件等改动能生效（nmake 增量编译无法感知）
    if (Test-Path $buildSubDir) {
        Remove-Item $buildSubDir -Recurse -Force
    }
    New-Item -ItemType Directory -Path $buildSubDir -Force | Out-Null

    Push-Location $buildSubDir
    try {
        $makefileName = if ($Config -eq "debug") { "Makefile.Debug" } else { "Makefile.Release" }

        # qmake
        & qmake $ProFile -spec win32-msvc "CONFIG+=$Config"
        if ($LASTEXITCODE -ne 0) { throw "qmake failed for $Name" }

        # nmake
        & nmake /f $makefileName
        if ($LASTEXITCODE -ne 0) { throw "nmake failed for $Name" }

        Write-Host "[DONE] $LibFile"
    }
    finally {
        Pop-Location
    }
}

# ---------- 编译 cef_dll_wrapper ----------
Build-Library `
    -Name "cef_wrapper" `
    -ProFile (Join-Path $PROJECT_ROOT "third_party\cef_wrapper\cef_wrapper.pro") `
    -LibFile "cef_dll_wrapper.lib"

# ---------- 编译 DuiLib ----------
Build-Library `
    -Name "duilib_lib" `
    -ProFile (Join-Path $PROJECT_ROOT "third_party\duilib_lib\duilib_lib.pro") `
    -LibFile "DuiLib.lib"

# ---------- 验证产物 ----------
Write-Host "`n============================================================"
Write-Host " Build result verification"
Write-Host "============================================================"
$allOk = $true
foreach ($lib in @("cef_dll_wrapper.lib", "DuiLib.lib")) {
    $libPath = Join-Path $LIBS_DIR $lib
    if (Test-Path $libPath) {
        $size = [math]::Round((Get-Item $libPath).Length / 1KB, 2)
        Write-Host " [OK] $lib ($size KB)"
    } else {
        Write-Host " [MISSING] $lib"
        $allOk = $false
    }
}

if ($allOk) {
    Write-Host "`nAll done! You can now open demo.pro in Qt Creator to build the main app"
    exit 0
} else {
    Write-Host "`nSome libraries failed to build, check the output above"
    exit 1
}
