# VulkanBackend

一个独立的 C++20 Vulkan 学习沙盒，与 C# 机器人仿真项目分离。目标是直接学习图形管线和 Vulkan，之后再考虑以原生渲染器形式回嵌到 `RobotSimulation`。

## 当前进度

- 目前**只保留日志层**（`utils/logger`），作为逐步学习 Vulkan 的起点。
- 之前实现的实例、设备、swapchain、dynamic rendering 清屏等代码已经移除，接下来会按阶段从零重建。

所有渲染计划使用 Vulkan 1.3 core 的 **dynamic rendering**，不使用 `VkRenderPass` / `VkFramebuffer`。

## 依赖

当前代码只需要 C++20 编译器和 CMake（无第三方运行时依赖）。

重新引入 Vulkan 时，Ubuntu 22.04 上需要：

```bash
sudo apt install libvulkan-dev vulkan-tools libglfw3-dev
```

并建议安装：

```bash
sudo apt install vulkan-validationlayers glslang-tools spirv-tools
```

## 目录结构

```
include/   公开头文件，按模块镜像 src/
src/       实现文件
build/     各预设的构建目录（已被 git 忽略）
```

头文件以 `#include "utils/logger.hpp"` 这样的路径引用，`include/` 是目标唯一额外的 include 目录。

## 构建

```bash
cmake --preset linux-debug
cmake --build --preset linux-debug
```

Release 构建：

```bash
cmake --preset linux-release
cmake --build --preset linux-release
```

## 编辑器 / clangd

CMake 会导出 `compile_commands.json`，并在项目根创建指向它的符号链接，因此 clangd 无需额外配置就能拿到真实的编译参数、include 路径和宏定义。仓库内的 `.clangd` 只补充诊断和索引偏好。建议使用 `linux-debug` 预设，数据库位于 `build/debug`。

## 运行

```bash
./build/debug/vulkanbackend
```

当前只演示日志层，常用参数：

| 参数 | 含义 |
| --- | --- |
| `--log-level <level>` | 日志级别：`trace`/`debug`/`info`/`warn`/`error`/`critical`/`off` |
| `-h`、`--help` | 显示帮助 |

示例：

```bash
./build/debug/vulkanbackend --log-level debug
```

## 代码风格

遵循 `Weftline/native` 的 C++ 规范：

- 4 空格缩进、行宽尽量不超过 100 列。
- 类型和函数使用 Allman 大括号，控制语句保持 K&R。
- 函数、变量使用 `snake_case`；私有成员尾随 `_`；编译期常量使用 `kPascalCase`。
- 宏使用 `VKB_` 前缀（`VKB_` 代表 VulkanBackend）。
- 公开类型和函数使用中文 Doxygen 注释，实现内只解释“为什么”和边界条件。
- 格式化由根目录的 `.clang-format` 驱动。

## 路线图

从零逐步重建 Vulkan：

- M0：实例、验证层、物理设备枚举与选择。
- M1：GLFW 窗口、surface、swapchain、frames in flight、dynamic rendering 清屏。
- M2：第一个三角形、图形管线、SPIR-V 构建步骤。
- M3：顶点/索引缓冲、深度、相机、描述符、纹理、Blinn-Phong 光照。
- M4：线/点扩展、Debug pass、叠加轴系、朝向 gizmo、skybox。
- M5：GPU 计时、离屏回读、RenderDoc 工作流。
- M6：抽成带 C ABI 和离屏模式的 `libsimrender`。
- M7：C# 包装与裸窗口宿主接入。
- M8：Avalonia 集成（最后再做）。

## 说明

- 本机是混合显卡环境（Intel UHD + NVIDIA Quadro）。默认按评分选择；重建设备选择时可用 `--gpu` 强制指定。`llvmpipe` 是 CPU 回退，适合无头检查。
- Vulkan 的 NDC 与 OpenGL 不同（Y 向下、z 在 [0, 1]）。沙盒从一开始就按这个约定实现；回嵌 C# 时需要在 ABI 边界显式做矩阵/裁剪空间转换。
- 在回嵌阶段之前，本项目**不依赖 C#**。
