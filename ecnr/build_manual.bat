@echo off
chcp 65001 >nul
echo ==========================================
echo ECNR 手动编译脚本 (Windows)
echo ==========================================
echo.

REM 设置编译器路径 (根据实际安装修改)
set GCC=gcc
set AR=ar

REM 检查编译器
where %GCC% >nul 2>&1
if %errorlevel% neq 0 (
    echo [错误] 未找到 GCC 编译器
    echo 请安装 MinGW-w64 并添加到 PATH 环境变量
    echo 下载地址: https://www.mingw-w64.org/downloads/
    pause
    exit /b 1
)

echo [OK] 编译器: %GCC%
%GCC% --version
echo.

REM 创建输出目录
if not exist build_manual mkdir build_manual
cd build_manual

REM 设置编译选项
set CFLAGS=-c -O2 -Wall -Wextra -I../include -I../src -D_CRT_SECURE_NO_WARNINGS
set CFLAGS=%CFLAGS% -DECNR_PLATFORM_WINDOWS

REM 定义源文件列表
set SOURCES=^
../src/platform/platform_windows.c ^
../src/config/config_parser.c ^
../src/core/common/fft_wrapper.c ^
../src/core/common/ring_buffer.c ^
../src/core/common/filter.c ^
../src/core/aec/delay_estimator.c ^
../src/core/aec/pbfdaf.c ^
../src/core/aec/dtd.c ^
../src/core/aec/residual_suppressor.c ^
../src/core/aec/aec_core.c ^
../src/core/ns/noise_estimator.c ^
../src/core/ns/mmse_gain.c ^
../src/core/ns/ns_core.c ^
../src/core/ns/ns_dnn.c ^
../src/core/agc/agc_core.c ^
../src/core/vad/vad_core.c ^
../src/core/preprocess/preprocess.c ^
../src/core/cng/cng.c ^
../src/core/resampler/resampler.c ^
../src/core/bf/beamformer.c ^
../src/api/ecnr_api.c

echo ==========================================
echo 开始编译源文件...
echo ==========================================

REM 编译每个源文件
set OBJ_FILES=
for %%f in (%SOURCES%) do (
    echo 编译: %%f
    %GCC% %CFLAGS% "%%f" -o "%%~nf.o"
    if %errorlevel% neq 0 (
        echo [错误] 编译失败: %%f
        pause
        exit /b 1
    )
    set OBJ_FILES=!OBJ_FILES! "%%~nf.o"
)

echo.
echo ==========================================
echo 创建静态库...
echo ==========================================

REM 创建静态库
%AR% rcs libecnr.a *.o
if %errorlevel% neq 0 (
    echo [错误] 创建静态库失败
    pause
    exit /b 1
)

echo.
echo ==========================================
echo 创建动态库...
echo ==========================================

REM 创建动态库
%GCC% -shared -o ecnr.dll *.o -lm
if %errorlevel% neq 0 (
    echo [错误] 创建动态库失败
    pause
    exit /b 1
)

echo.
echo ==========================================
echo 编译测试工具...
echo ==========================================

REM 编译 wav_process 工具
%GCC% -O2 -I../include -I../src ../tools/wav_process.c -o wav_process.exe libecnr.a -lm
if %errorlevel% neq 0 (
    echo [警告] 编译 wav_process 失败
) else (
    echo [OK] wav_process.exe 编译成功
)

echo.
echo ==========================================
echo 编译完成!
echo ==========================================
echo.
echo 输出文件:
dir /b *.a *.dll *.exe 2>nul
echo.
echo 使用说明:
echo   静态库: libecnr.a
echo   动态库: ecnr.dll
echo   测试工具: wav_process.exe
echo.

cd ..
pause
