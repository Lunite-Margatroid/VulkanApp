# VulkanApp
Repo to Learn vulkan

# 依赖

## Vulkan

## Slang

slang着色器语言编译器

## VulkanMemoryAllocator

vulkan内存管理库

## OpenImageIO

图像读写

## SDL3

 窗口库

## glm

图形数学库

## Freetype

字形库

## HarfBuzz

字体排版库

## Lua

lua脚本

## sol2

lua绑定

## cxxopts

header-only 的 C++ 命令行参数解析库。

# 编译对象

## vkRenderer

静态库

基于Vulkan的渲染器，本项目的核心(core).

## sandbox

可执行程序

用于启动渲染器的可执行程序。

## logger

静态库

日志。被每一个编译对象依赖。

## LunarImageIO

静态库

包装了`OpenImageIO`. 

## LunarTextIO

静态库

包装了`Freetype`和`HarfBuzz`. 

## SlangCompiler

静态库

slang编译器。包装了`slang` lib. 

## SlangTest

可执行程序

测试着色器编译，长时间未维护，无法编译。

## TextTest

可执行程序

测试`LunarTextIO`. 

## TestSol2

可执行程序

测试`lua`和`sol2`. 

## CopyAsset

没有编译任务。把资源文件拷贝到输出目录。

## CopyDlls

没有编译任务。把.dll拷贝到输出目录。

## CopySlang

没有编译任务。把.slang拷贝到输出目录。

# 构建

> 推荐使用CMake构建

## 依赖库

设置变量，指定依赖库安装位置。

`XXXX_INSTALLED_DIR` 表示特定库安装的位置

请将第三方库的安装位置输入给CMake

| 第三方库              | 指示安装位置的变量       |
| --------------------- | ------------------------ |
| vulkan                | -                        |
| OpenImageIO           | `OIIO_INSTALLED_DIR`     |
| glm                   | `GLM_INSTALLED_DIR`      |
| SDL3                  | `SDL3_INSTALLED_DIR`     |
| VulkanMemoryAllocator | `VMA_INSTALLED_DIR`      |
| slang                 | `SLANG_INSTALLED_DIR`    |
| Freetype              | `FREETYPE_INSTALLED_DIR` |
| HarfBuzz              | `HARFBUZZ_INSTALLED_DIR` |
| Lua                   | `LUA_INSTALLED_DIR`      |
| sol2                  | `SOL2_INSTALLED_DIR`     |
| cxxopts               | `CXXOPTX_INSTALLED_DIR`  |



Vulkan库会使用`find_package`寻找。自行配置好环境。推荐使用LunarG提供的安装包。

## Windows

在Windows上构建。

自行安装或者使用仓库提供的第三方库的安装脚本。

### 安装Freetype

在仓库根目录下运行脚本

```bat
cmake -P cmake/install_freetype.cmake
```

### 安装HarfBuzz

请先按照上文安装Freetype.

然后在仓库根目录下运行脚本

```bat
cmake -P cmake/install_harfbuzz.cmake
```

### 安装OpenImageIO

如果要运行install_oiio.cmake请先按照上文安装Freetype.或者你自己安装OpenImageIO

**手动安装**或者运行脚本：

```bat
cmake -P cmake/install_oiio.cmake
```

如果使用了安装脚本，参数`-D OIIO_INSTALLED_DIR=%CD%/vendor/dist`

### 安装Lua

在仓库根目录下运行脚本

```bat
cmake -P cmake/install_lua.cmake
```

脚本用 `curl` 从 lua.org 官方下载 `lua-5.4.9.tar.gz`（不经过 GitHub），解压到 `vendor/lua/`，分别在 `vendor/lua/build_debug`、`vendor/lua/build_release` 构建，并合并安装到 `vendor/dist/`（Debug 产物带 `d` 后缀，与 Release 共存）。源码已存在且版本一致时跳过下载，版本不一致会自动重新下载。

安装产物：

- `lib/lua54.lib`（Debug 为 `lua54d.lib`，库名版本号从 `lua.h` 自动解析）
- `bin/lua.exe`、`bin/luac.exe`（Debug 为 `luad.exe`、`luacd.exe`）
- `include/lua.h`、`lauxlib.h`、`lualib.h`、`luaconf.h`、`lua.hpp`

网络受限时可通过代理下载（默认使用 curl 的环境变量代理）：

```bat
cmake -P cmake/install_lua.cmake -DLUA_PROXY=http://127.0.0.1:7890
```

其他参数：`LUA_VERSION`（默认 `5.4.9`）、`LUA_INSTALL_DIR`（默认 `vendor/dist`）、`LUA_CONFIGS`（默认 `Debug;Release`）、`LUA_BUILD_JOBS`（并行编译数）。

注意事项：

- 依赖 `curl`（Windows 10 1803+ 自带）。
- Debug/Release 合并安装到 `vendor/dist`（OpenImageIO 的安装脚本也合并到此目录），两组产物通过 `d` 后缀区分，互不冲突。
- Lua 为静态库，Debug 配置使用 `/MDd` 运行时，与项目的 Debug 构建一致。

### 安装sol2

sol2 是 header-only 库，用于后续的脚本/控制台功能（见 `doc/CmdDesign.md`）。

在仓库根目录下运行脚本

```bat
script\install_sol2.bat
```

脚本会从 GitHub 下载 sol2 源码（默认 `v3.5.0`）并解压到 `vendor/sol2/`，同时把公共头文件拷贝到 `vendor/dist/include/sol/`。使用时将 `vendor/dist/include` 加入 include 路径，包含方式为 `#include <sol/sol.hpp>`。

指定版本、覆盖重装：

```bat
script\install_sol2.bat v3.3.0
script\install_sol2.bat v3.5.0 -f
```

网络受限时可通过本地代理下载（也可用环境变量 `SOL2_PROXY` 设置）：

```bat
script\install_sol2.bat -proxy http://127.0.0.1:7890
```

注意事项：

- 依赖 `curl` 和 7-Zip。Windows 10 1803+ 自带 `curl`；7-Zip 需自行安装，脚本会在 PATH 和 `C:\Program Files\7-Zip` 中查找 `7z.exe`。
- `vendor/sol2` 已存在时脚本默认拒绝覆盖，需加 `-f` 参数。
- `vendor/` 已被 `.gitignore` 忽略，下载的源码不会提交到仓库。
- sol2 依赖 Lua，请先按上文安装 Lua（该脚本只下载 sol2）。

### 安装cxxopts

cxxopts 是 header-only 的 C++ 命令行参数解析库。

在仓库根目录下运行脚本

```bat
script\install_cxxopts.bat
```

脚本会从 GitHub 下载 cxxopts 源码（默认 `v3.3.1`）并解压到 `vendor/cxxopts/`，同时把 `cxxopts.hpp` 拷贝到 `vendor/dist/include/`。使用时将 `vendor/dist/include` 加入 include 路径，包含方式为 `#include <cxxopts.hpp>`。

指定版本、覆盖重装：

```bat
script\install_cxxopts.bat 3.3.1
script\install_cxxopts.bat 3.3.1 -f
```

网络受限时可通过本地代理下载（也可用环境变量 `CXXOPTS_PROXY` 设置）：

```bat
script\install_cxxopts.bat -proxy http://127.0.0.1:7890
```

注意事项：

- 依赖 `curl` 和 7-Zip。Windows 10 1803+ 自带 `curl`；7-Zip 需自行安装，脚本会在 PATH 和 `C:\Program Files\7-Zip` 中查找 `7z.exe`。
- `vendor/cxxopts` 已存在时脚本默认拒绝覆盖，需加 `-f` 参数。
- `vendor/` 已被 `.gitignore` 忽略，下载的源码不会提交到仓库。

### 安装VulkanSDK

使用LunarG提供的安装包安装VulkanSDK.

下载地址：https://vulkan.lunarg.com/sdk/home#windows

其中包含了Vulkan, Slang, VulkanMemoryAllocator, SDL3, glm. 

Slang, VulkanMemoryAllocator, SDL3, glm是可选项，请勾选。

vulkan可以被`find_package`找到。

### 构建命令

```bat
cmake 	-D OIIO_INSTALLED_DIR=%CD%/vendor/dist ^
		-D VMA_INSTALLED_DIR=%VULKAN_SDK% ^
		-D GLM_INSTALLED_DIR=%VULKAN_SDK% ^
		-D SDL3_INSTALLED_DIR=%VULKAN_SDK% ^
		-D SLANG_INSTALLED_DIR=%VULKAN_SDK% ^
		-D FREETYPE_INSTALLED_DIR=%CD%/vendor/freetype ^
		-D HARFBUZZ_INSTALLED_DIR=%CD%/vendor/harfbuzz ^
		-D LUA_INSTALLED_DIR=%CD%/vendor/dist^
		-D SOL2_INSTALLED_DIR=%CD%/vendor/dist^
		-D CXXOPTS_INSTALLED_DIR=%CD%/vendor/cxxopts^
		-S ./ -B ./build -G "Visual Studio 17 2022" -A x64 
```



## Linux

长时间未维护，不保证可以编译。

