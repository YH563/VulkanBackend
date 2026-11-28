#pragma once

#include <vulkan/vulkan.h>

namespace vulkan_backend::gpu {

    class Device;

    /**
     * @brief 第一个图形的 graphics pipeline（dynamic rendering 版本）。
     *
     * 顶点写死在 vertex shader 里（用 gl_VertexIndex），因此不需要顶点缓冲；
     * viewport/scissor 是动态状态，所以尺寸变化不需要重建管线。
     */
    class Pipeline
    {
    public:
        /**
         * @brief 编译内置三角形 shader 并创建管线。
         *
         * @param device 已创建的逻辑设备。
         * @param color_format dynamic rendering 的颜色附件格式（通常取 swapchain 格式）。
         */
        Pipeline(Device& device, VkFormat color_format);

        ~Pipeline();

        Pipeline(const Pipeline&) = delete;
        Pipeline& operator=(const Pipeline&) = delete;

        [[nodiscard]] VkPipeline handle() const { return pipeline_; }
        [[nodiscard]] VkPipelineLayout layout() const { return layout_; }

    private:
        Device& device_;
        VkPipelineLayout layout_ = VK_NULL_HANDLE;
        VkPipeline pipeline_ = VK_NULL_HANDLE;
    };

} // namespace vulkan_backend::gpu
