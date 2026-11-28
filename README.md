# VulkanBackend

一个独立的 C++20 Vulkan 学习沙盒，与 C# 机器人仿真项目分离。目标是直接学习图形管线和 Vulkan，之后再考虑以原生渲染器形式回嵌到 `RobotSimulation`。

所有渲染使用 Vulkan 1.3 core 的 **dynamic rendering**（不使用 `VkRenderPass` / `VkFramebuffer`），同步使用 **synchronization2**。

## 当前进度

- **M0 完成**：GLFW 窗口、Vulkan 实例、可选 Khronos 验证层、物理设备枚举/选择、逻辑设备与图形/呈现队列。
- **M1 完成**：swapchain、每张图的 ImageView、frames in flight、dynamic rendering 清屏、`acquire → record → submit2 → present` 全链路。
- **M2 完成**：graphics pipeline、SPIR-V 构建步骤、第一个三角形（顶点写死在 vertex shader，暂不需要顶点缓冲）。

详细的架构和同步模型见：

- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) —— 模块分层、对象生命周期、每帧流程、关键概念。
- [`docs/SYNCHRONIZATION.md`](docs/SYNCHRONIZATION.md) —— CPU/GPU 双时间线、fence/semaphore/barrier、frames in flight。

## 依赖

Ubuntu 22.04 上需要：

```bash
sudo apt install libvulkan-dev vulkan-tools libglfw3-dev
```

构建期需要把 GLSL 编成 SPIR-V，并需要 Python 3（用于生成嵌入头文件）：

```bash
sudo apt install glslang-tools
```

强烈建议安装验证层：

```bash
sudo apt install vulkan-validationlayers
```

没有验证层时程序会打印警告并继续运行。

## 目录结构

```
include/   公开头文件，按模块镜像 src/
src/       实现文件
shaders/   GLSL 着色器源文件（构建期编译为 SPIR-V 并嵌入二进制）
cmake/     构建辅助脚本（如 SPIR-V → C++ 头文件）
docs/      项目文档
build/     各预设的构建目录（已被 git 忽略）
```

头文件以 `#include "gpu/device.hpp"` 这样的路径引用，`include/` 是目标额外的包含目录。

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

构建时会自动用 `glslangValidator` 编译 `shaders/*.vert|frag`，再由 `cmake/spv2header.py` 转成 `uint32_t` 数组头文件嵌入二进制，运行时不依赖外部 `.spv` 文件。

## 编辑器 / clangd

CMake 会导出 `compile_commands.json`，并在项目根创建指向它的符号链接，因此 clangd 无需额外配置就能拿到真实的编译参数、include 路径和宏定义。仓库内的 `.clangd` 只补充诊断和索引偏好。建议使用 `linux-debug` 预设，数据库位于 `build/debug`。

## 运行

```bash
./build/debug/vulkanbackend
```

常用参数：

| 参数 | 含义 |
| --- | --- |
| `--list-gpus` | 枚举 Vulkan 设备后退出（不需要窗口） |
| `--gpu <index\|name>` | 按索引或设备名子串选择 GPU |
| `--frames <N>` | 渲染 N 帧后退出，用于冒烟测试（0 = 运行到关闭窗口） |
| `--no-validation` | 禁用 Khronos 验证层 |
| `--log-level <level>` | 日志级别：`trace`/`debug`/`info`/`warn`/`error`/`critical`/`off` |
| `-h`、`--help` | 显示帮助 |

示例：

```bash
./build/debug/vulkanbackend --list-gpus
./build/debug/vulkanbackend --gpu 0 --frames 120
./build/debug/vulkanbackend --gpu "Quadro" --frames 3
```

当前运行会弹出一个窗口，显示一个红/绿/蓝渐变的三角形，并用深蓝灰色清屏。

## 代码风格

遵循 `Weftline/native` 的 C++ 规范：

- 4 空格缩进、行宽尽量不超过 100 列。
- 类型和函数使用 Allman 大括号，控制语句保持 K&R。
- 函数、变量使用 `snake_case`；私有成员尾随 `_`；编译期常量使用 `kPascalCase`。
- 宏使用 `VKB_` 前缀（`VKB_` 代表 VulkanBackend）。
- 公开类型和函数使用中文 Doxygen 注释，实现内只解释“为什么”和边界条件。
- 格式化由根目录的 `.clang-format` 驱动。

## 路线图

- **M0（完成）**：实例、验证层、物理设备枚举与选择、逻辑设备与队列。
- **M1（完成）**：GLFW 窗口、surface、swapchain、frames in flight、dynamic rendering 清屏、窗口尺寸变化重建。
- **M2（完成）**：第一个三角形、图形管线、SPIR-V 构建步骤。
- **M3**：顶点/索引缓冲、深度、相机、描述符、纹理、Blinn-Phong 光照。
- **M4**：线/点扩展、Debug pass、叠加轴系、朝向 gizmo、skybox。
- **M5**：GPU 计时、离屏回读、RenderDoc 工作流。
- **M6**：抽成带 C ABI 和离屏模式的 `libsimrender`。
- **M7**：C# 包装与裸窗口宿主接入。
- **M8**：Avalonia 集成（最后再做）。

## 说明

- 本机是混合显卡环境（Intel UHD + NVIDIA Quadro）。默认按评分选择；可用 `--gpu` 强制指定。`llvmpipe` 是 CPU 回退，适合无头检查。
- Vulkan 的 NDC 与 OpenGL 不同（Y 向下、z 在 [0, 1]）。沙盒从一开始就按这个约定实现；回嵌 C# 时需要在 ABI 边界显式做矩阵/裁剪空间转换。
- 在回嵌阶段之前，本项目**不依赖 C#**。
