# 同步模型：CPU 侧与 GPU 侧

理解 Vulkan 同步的关键，是先把 **CPU 时间线**和 **GPU 时间线**分开。本文给出这两条时间线、四类 Vulkan 调用、三种同步原语，以及本项目里每帧的同步状态。

## 1. 两条时间线

```
CPU 时间线（代码顺序执行）                GPU 时间线（异步执行）
────────────────────────────           ─────────────────────────────
vkCreateXxx(...)       造对象
vkBegin/record...      写命令
vkQueueSubmit2(...) ──入队────────────►  稍后读命令、执行
vkQueuePresentKHR ────入队────────────►  稍后上屏
vkWaitForFences(...)  ★CPU 停在这等★ ◄──  GPU 完成，点亮 fence
```

- CPU 只负责"准备"和"下令"；GPU 在 `submit` 之后才执行，且与 CPU 那些代码行不同步。
- 唯一的交汇点是显式同步：`fence`（CPU↔GPU）、`semaphore`（GPU↔GPU）、`barrier`（GPU 内部排序）。

## 2. 四类 Vulkan 调用

| 类别 | 例子 | 谁在干活 | CPU 是否等待 |
| --- | --- | --- | --- |
| A. CPU 造对象 | `vkCreate*`、`vkAllocate*` | CPU + 驱动 | 同步完成 |
| B. CPU 录命令 | `vkCmd*`（barrier/draw/bind/copy） | CPU 写命令缓冲 | 同步完成 |
| C. 入队（异步） | `vkQueueSubmit2`、`vkQueuePresentKHR` | 只登记 | **立即返回** |
| D. CPU 等 GPU | `vkWaitForFences`、`vkDeviceWaitIdle`、`vkQueueWaitIdle` | — | **阻塞** |

补充：`semaphore` 的 wait/signal、`fence` 的 signal、`barrier`，本质是写进提交的**排序声明**，真正生效在 GPU 时间线。

## 3. 三种同步原语

| 原语 | 方向 | 语义 | 谁用 |
| --- | --- | --- | --- |
| `VkFence` | **CPU ↔ GPU** | GPU 完成后点亮；CPU `vkWaitForFences` 等待。**必须手动 reset**。 | 帧槽复用 |
| `VkSemaphore` | **GPU ↔ GPU** | 生产者 signal，消费者 wait；二进制、wait 后自动复位。 | acquire→渲染、渲染→present |
| `VkPipelineBarrier` / `barrier2` | GPU 内部 | 阶段排序 + 内存可见性 + 图像布局转换。 | 布局转换、读写依赖 |

要点：

- **fence 给 CPU 发信号，semaphore 给 GPU 发信号。**
- **二进制信号量不会累积**：signal 一次对应 wait 一次；未 wait 前再 signal 非法。
- **CPU 只在 D 类调用上阻塞**；C 类（submit/present）立即返回。真正让 GPU 消费方停下的是 submit 里的 `wait semaphore`。

## 4. frames in flight

本项目 `kMaxFramesInFlight = 2`：CPU 最多超前 2 帧录制/提交，同时 GPU 处理旧帧。深度由 `in_flight_` fence 限制——下一轮复用帧槽前必须确认该槽的 GPU 工作完成。

每帧槽配套（按帧，数量=2）：

- `command_buffers_[2]`
- `image_available_[2]`
- `in_flight_[2]`（初始 SIGNALED，避免首帧死等）

按交换链图像（数量=运行时，`std::vector`）：

- `render_finished_[image_count]`

## 5. 每帧同步对象的状态流转

符号：S = signaled，U = unsignaled。

初始：`in_flight` = S（创建即 signaled），`image_available` / `render_finished` = U。

一帧内（以槽位 `cf`、图像 `img` 为例）：

```
wait in_flight[cf] (S→通过，wait 不改变状态)
acquire → image_available[cf]: U→S
reset in_flight[cf]: S→U
submit  wait image_available[cf]: S→U ; signal render_finished[img]: U→S
        signal in_flight[cf]: U→S
present wait render_finished[img]: S→U
cf = (cf + 1) % 2
```

规律：

- `image_available` 在**本帧 submit 内**就被消费（够 2 个轮转）。
- `render_finished` 要等 **present** 消费（可能延后），且按**图像**索引——所以每张图一个。
- 只有 acquire 到同一张图时，才能安全复用该图的 `render_finished`（说明上次 present 已完成）。

## 6. 为什么一个按帧、一个按图像

- `image_available` 同步"这次提交要用的图准备好了吗"——随帧槽走，同一次提交内消费，2 个够。
- `render_finished` 同步"这张图画完、能交给呈现引擎了吗"——随图像走。present 是异步且按具体图消费；只有重新 acquire 同一张图才能保证其上次 present 结束。故必须每张图一个，数量由 swapchain 决定。

## 7. 常见误解

| 误解 | 真相 |
| --- | --- |
| `vkCmdDraw` 会立即画 | 只录制；GPU 在 submit 后执行 |
| `vkQueueSubmit` 返回 = 画完了 | 只入队；fence 点亮才算完成 |
| semaphore signal 后 CPU 会停 | 不会；它是 GPU 时间线事件 |
| `render_finished` 会累积/堆积 | 二进制信号量不累积；排队的是呈现引擎里的待显示图像 |
| 多线程录制 = GPU 并行 | 录制是 CPU 侧；GPU 并行靠多队列 + semaphore |

## 8. 记忆口诀

> **CPU 造、CPU 录、CPU 下令；GPU 排队、GPU 执行、GPU 通知。**
> **fence 是 GPU→CPU 通知（CPU 可选等待）；semaphore 是 GPU→GPU 依赖；barrier 是 GPU 内部排序。**
> **submit/present 立即返回；只有等 fence 才让 CPU 停。**

## 9. 多线程录制与多队列

- **录制（CPU）** 与 **提交（队列）** 正交。多线程录制要求**每线程一个命令池**（命令池/命令缓冲对录制非线程安全），且一个命令缓冲同一时刻只能被一个线程录。
- 多线程录制**不自动带来 GPU 并行**：提交到同一队列仍串行执行。
- GPU 并行需要**多条队列**（设备创建时请求）+ `semaphore` 排序。`vkQueueSubmit` 对同一队列是外部同步的，多线程提交同一队列需自行加锁。
- 队列数在创建设备时确定，与线程数无关。
