# 架构说明

本文描述 VulkanBackend 当前的模块划分、对象生命周期、每帧流程和几个容易混淆的核心概念。

## 1. 模块分层

源码按职责分层，头文件位于 `include/`，实现位于 `src/`，路径一一对应。

| 模块 | 文件 | 职责 |
| --- | --- | --- |
| 日志 | `utils/logger` | 分级、线程安全的日志；`VKB_LOG_*` 宏 |
| 结果检查 | `utils/vk_check` | `VKB_CHECK`：`VkResult` 非成功则抛异常 |
| 验证层 | `debug/validation` | 查询层/扩展，创建/销毁调试 messenger，消息转日志 |
| 实例 | `gpu/instance` | `VkInstance` + 可选验证层 + 调试 messenger |
| 设备 | `gpu/device` | 枚举/选择物理设备、创建逻辑设备、取队列、解析扩展函数指针 |
| 交换链 | `gpu/swapchain` | 创建 `VkSwapchainKHR`、取图像、为每张图建 `VkImageView`、recreate |
| 管线 | `gpu/pipeline` | 固化 shader + 固定状态，创建 graphics pipeline 与 layout |
| 窗口 | `platform/glfw_window` | GLFW 生命周期、窗口、surface、事件轮询 |
| 渲染器 | `renderer/renderer` | 命令池/同步对象；每帧 `acquire → record → submit2 → present` |
| 入口 | `main.cpp` | 参数解析、装配对象、主循环 |

依赖方向是单向的：`main` 依赖各模块；`Swapchain`/`Pipeline`/`Renderer` 依赖 `Device`；`Device` 依赖 `Instance`。父对象必须比子对象活得久。

## 2. 启动顺序与生命周期

```
GlfwContext → Instance → GlfwWindow → Surface
  → Device（选卡 + 图形/呈现队列 + 扩展函数表）
  → Swapchain（N 张图像 + 每张一个 ImageView）
  → Renderer（命令池、命令缓冲、同步对象、Pipeline）
  → 主循环 draw_frame
```

析构顺序与创建相反：`Renderer → Swapchain → Device → Surface → Instance`（GLFW 窗口先于 `GlfwContext` 销毁）。`main.cpp` 用内层作用域保证 `Device` 先于 `Surface` 销毁。

## 3. 一帧的流程

`Renderer::draw_frame` 的六个动作：

```
① vkWaitForFences          等待本帧槽上一轮的 GPU 工作完成
② vkAcquireNextImageKHR    从 swapchain 借一张图；signal image_available
③ vkResetFences + 重置命令缓冲
④ 录制命令：布局转换 → 清屏 + 绑定管线 + vkCmdDraw → 转换为可呈现布局
⑤ vkQueueSubmit2(graphics) 等 image_available；signal render_finished + fence
⑥ vkQueuePresentKHR        等 render_finished 才上屏
```

`draw_frame` 返回 `false` 表示 swapchain 需要重建（`OUT_OF_DATE` / `SUBOPTIMAL`）。

## 4. 关键概念

### 4.1 管线 vs 资源

- **`VkPipeline`** 是"不可变状态对象"，固化"怎么处理一次绘制"：shader 阶段、顶点输入格式、图元装配、视口/光栅/混合、dynamic rendering 的颜色格式。它**不拥有任何顶点/纹理数据**。
- **资源**（`VkBuffer` / `VkImage` / `VkDescriptorSet`）是独立对象，绘制时通过 `vkCmdBind*` 绑定。
- `VkPipelineLayout` 是管线与资源之间的"接口契约"（descriptor set layout + push constant 范围），当前为空。

### 4.2 图像 vs 图像视图

- **`VkImage`** 是数据本体（设备内存 + 元数据）。
- **`VkImageView`** 是"如何访问这块数据"：类型、格式、swizzle、子资源范围（mip/array/aspect）。渲染附件的 `VkRenderingAttachmentInfo::imageView` 要的是视图而非图像。

### 4.3 帧槽 vs 交换链图像

两套独立的计数，不可混用：

| 概念 | 数量 | 来源 | 同步对象 |
| --- | --- | --- | --- |
| 帧槽（frames in flight） | `kMaxFramesInFlight = 2` | 代码常量 | `image_available_`、`in_flight_`、命令缓冲 |
| 交换链图像 | 运行时（驱动决定，常为 2~3） | `swapchain.images()` | `render_finished_` |

### 4.4 dynamic rendering

不使用 `VkRenderPass` / `VkFramebuffer`：用 `vkCmdBeginRendering` / `vkCmdEndRendering` 圈出渲染范围，管线通过 `VkPipelineRenderingCreateInfo`（挂在 `VkGraphicsPipelineCreateInfo::pNext`）声明颜色附件格式。布局转换由 `vkCmdPipelineBarrier2` 手动完成。

## 5. 构建系统：着色器

1. 构建期用 `glslangValidator -V --target-env vulkan1.3` 把 `shaders/*.vert|frag` 编成 SPIR-V。
2. `cmake/spv2header.py` 把 SPIR-V 二进制转成 `std::array<uint32_t, N>` 头文件（生成在 `build/<preset>/shader_gen/`）。
3. C++ 通过 `#include "kTriangleVertSpv.hpp"` 嵌入 `vkCreateShaderModule`，运行时无需外部文件。
4. shader 模块在管线创建后立即销毁，SPIR-V 已烘进管线。

## 6. 当前状态与已知限制

- 三角形顶点写死在 vertex shader，**尚无顶点/索引缓冲**（M3）。
- 管线绑定创建时的颜色格式；若 `swapchain.recreate` 后格式变化需重建管线。
- resize 尚未接入 GLFW 回调；`OUT_OF_DATE` 时以固定 1280×720 重建。`render_finished_` 数量在构造时固定，重建若改变图像数需一并处理。
- 单线程录制、单队列提交（graphics == present）。

## 7. 后续方向

- M3：顶点/索引缓冲、上传（staging）、深度、相机、描述符、纹理、Blinn-Phong。
- 之后：模型/材质加载（`ModelLoader`/`Model`/`Mesh`/`Material`/`Scene`）、多线程录制、多队列（transfer/compute）、流式资源。
