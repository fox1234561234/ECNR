@echo off
chcp 65001 >nul
echo ==========================================
echo ECNR Windows 编译脚本
echo ==========================================
echo.

REM 检查CMake
where cmake >nul 2>&1
if %errorlevel% neq 0 (
    echo [错误] 未找到 CMake
    echo 请安装 CMake: https://cmake.org/download/
    goto :error
)
echo [OK] CMake 已找到

REM 检查编译器 (优先MSVC, 其次MinGW)
set COMPILER=none

where cl >nul 2>&1
if %errorlevel% equ 0 (
    echo [OK] MSVC 编译器已找到
    set COMPILER=msvc
    goto :compile
)

where gcc >nul 2>&1
if %errorlevel% equ 0 (
    echo [OK] MinGW 编译器已找到
    set COMPILER=mingw
    goto :compile
)

where mingw32-make >nul 2>&1
if %errorlevel% equ 0 (
    echo [OK] MinGW 编译器已找到
    set COMPILER=mingw
    goto :compile
)

echo [错误] 未找到编译器
echo 请安装以下之一:
echo   - Visual Studio 2019/2022 (推荐)
echo   - MinGW-w64: https://www.mingw-w64.org/
goto :error

:compile
echo.
echo ==========================================
echo 开始编译 (使用 %COMPILER%)
echo ==========================================

if not exist build mkdir build
cd build

if "%COMPILER%"=="msvc" (
    echo 使用 Visual Studio 生成器...
    cmake .. -G "Visual Studio 17 2022" -A Win32 ^
        -DECNR_BUILD_SHARED=ON ^
        -DECNR_BUILD_STATIC=ON ^
        -DECNR_BUILD_TOOLS=ON
    
    if %errorlevel% neq 0 (
        echo 尝试 Visual Studio 2019...
        cmake .. -G "Visual Studio 16 2019" -A Win32 ^
            -DECNR_BUILD_SHARED=ON ^
            -DECNR_BUILD_STATIC=ON ^
            -DECNR_BUILD_TOOLS=ON
    )
    
    if %errorlevel% neq 0 (
        echo 尝试 NMake...
        cmake .. -G "NMake Makefiles" ^
            -DECNR_BUILD_SHARED=ON ^
            -DECNR_BUILD_STATIC=ON ^
            -DECNR_BUILD_TOOLS=ON
    )
    
    echo.
    echo 编译项目...
    cmake --build . --config Release
) else (
    echo 使用 MinGW 生成器...
    cmake .. -G "MinGW Makefiles" ^
        -DCMAKE_C_COMPILER=gcc ^
        -DECNR_BUILD_SHARED=ON ^
        -DECNR_BUILD_STATIC=ON ^
        -DECNR_BUILD_TOOLS=ON
    
    if %errorlevel% neq 0 (
        echo [错误] CMake 配置失败
        goto :error
    )
    
    echo.
    echo 编译项目...
    mingw32-make -j4
)

if %errorlevel% neq 0 (
    echo [错误] 编译失败
    goto :error
)

echo.
echo ==========================================
echo 编译成功!
echo ==========================================
echo.
echo 输出文件:
echo   静态库: build\Release\ecnr.lib (或 .a)
echo   动态库: build\Release\ecnr.dll
echo   可执行文件: build\Release\wav_process.exe
echo.

if exist Release (
    echo 文件列表:
    dir /b Release\*.exe Release\*.dll Release\*.lib 2>nul
)

cd ..
goto :end

:error
echo.
echo ==========================================
echo 编译失败，请检查环境配置
echo ==========================================
exit /b 1

:end
echo.
echo 按任意键退出...
pause >nul
