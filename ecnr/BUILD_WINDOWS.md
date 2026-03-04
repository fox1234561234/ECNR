# ECNR Windows 编译指南

## 环境要求

### 选项1: Visual Studio (推荐)
- Visual Studio 2019 或 2022
- CMake 3.10+

### 选项2: MinGW-w64
- MinGW-w64 GCC 8.0+
- 可选: CMake 3.10+

## 编译方法

### 方法1: 使用 Visual Studio + CMake

```bash
# 进入项目目录
cd ecnr

# 创建构建目录
mkdir build
cd build

# 生成 Visual Studio 项目
cmake .. -G "Visual Studio 17 2022" -A Win32

# 编译
cmake --build . --config Release
```

输出文件:
- `build/Release/ecnr.lib` - 静态库
- `build/Release/ecnr.dll` - 动态库
- `build/Release/wav_process.exe` - 测试工具

### 方法2: 使用 MinGW-w64 + CMake

```bash
# 进入项目目录
cd ecnr

# 创建构建目录
mkdir build
cd build

# 生成 Makefile
cmake .. -G "MinGW Makefiles"

# 编译
mingw32-make -j4
```

### 方法3: 手动编译 (无需CMake)

```bash
# 运行手动编译脚本
cd ecnr
build_manual.bat
```

此脚本会自动:
1. 检测 GCC 编译器
2. 编译所有源文件
3. 创建静态库 (libecnr.a)
4. 创建动态库 (ecnr.dll)
5. 编译测试工具 (wav_process.exe)

## 安装依赖

### 安装 MinGW-w64

1. 下载 MSYS2: https://www.msys2.org/
2. 安装后打开 MSYS2 终端:
```bash
# 更新包数据库
pacman -Syu

# 安装 MinGW-w64
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-make

# 安装 CMake (可选)
pacman -S mingw-w64-x86_64-cmake
```

3. 将 `C:\msys64\mingw64\bin` 添加到系统 PATH

### 安装 CMake

下载地址: https://cmake.org/download/

安装时选择 "Add CMake to system PATH"

## 测试编译结果

```bash
# 测试 wav_process 工具
wav_process.exe -i near.wav -r ref.wav -o output.wav -v
```

## 常见问题

### 1. "gcc 不是内部或外部命令"
- 确保 MinGW-w64 的 bin 目录已添加到 PATH
- 重新打开命令提示符窗口

### 2. "cmake 不是内部或外部命令"
- 安装 CMake 并添加到 PATH
- 或使用手动编译脚本 (build_manual.bat)

### 3. 链接错误
- 确保所有源文件都已编译
- 检查是否有重复定义的符号

### 4. 运行时缺少 DLL
- 将 ecnr.dll 复制到可执行文件目录
- 或将 ecnr.dll 所在目录添加到 PATH

## 编译选项

### CMake 选项

| 选项 | 默认值 | 说明 |
|------|--------|------|
| ECNR_BUILD_SHARED | ON | 构建动态库 |
| ECNR_BUILD_STATIC | ON | 构建静态库 |
| ECNR_BUILD_TOOLS | ON | 构建测试工具 |
| ECNR_ENABLE_DEBUG | OFF | 启用调试输出 |
| ECNR_ENABLE_NEON | OFF | 启用 ARM NEON 优化 |

示例:
```bash
cmake .. -DECNR_BUILD_SHARED=OFF -DECNR_ENABLE_DEBUG=ON
```

### 手动编译选项

编辑 `build_manual.bat` 修改:
- `CFLAGS` - 编译器选项
- `SOURCES` - 源文件列表
