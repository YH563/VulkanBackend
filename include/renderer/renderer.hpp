#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <vulkan/vulkan.h>

#include "gpu/pipeline.hpp"

namespace vulkan_backend::gpu {
    class Device;
    class Swapchain;
} // namespace vulkan_backend::gpu

namespace vulkan_backend::renderer {

    /**
     * @brief frames-in-flight 帧提交器。
     *
     * 每帧获取 swapchain 图像，录制 dynamic rendering 清屏 pass，
     * 用 synchronization2 提交，然后呈现。
     */
    class Renderer
    {
    public:
        /// CPU 最多提前录制/提交多少帧而不等待 GPU；2 足以重叠 CPU 与 GPU 工作。
        static constexpr std::uint32_t kMaxFramesInFlight = 2;

        Renderer(gpu::Device& device, gpu::Swapchain& swapchain);
        ~Renderer();

        Renderer(const Renderer&) = delete;
        Renderer& operator=(const Renderer&) = delete;

        /**
         * @brief 提交并呈现一帧。
         *
         * @param swapchain 当前使用的 swapchain；重建后需传入新对象。
         * @return 正常提交并呈现返回 true；需要重建 swapchain 时返回 false。
         */
        bool draw_frame(gpu::Swapchain& swapchain);

    private:
        void record_clear_pass(VkCommandBuffer command_buffer, VkImage image, VkImageView view,
                               VkExtent2D extent);

        gpu::Device& device_;
        gpu::Pipeline pipeline_;
        VkCommandPool command_pool_ = VK_NULL_HANDLE;
        std::array<VkCommandBuffer, kMaxFramesInFlight> command_buffers_{};
        std::array<VkSemaphore, kMaxFramesInFlight> image_available_{};
        std::vector<VkSemaphore> render_finished_;
        std::array<VkFence, kMaxFramesInFlight> in_flight_{};
        std::uint32_t current_frame_ = 0;
    };

} // namespace vulkan_backend::renderer
