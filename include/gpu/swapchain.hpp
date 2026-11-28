#pragma once

#include <cstdint>
#include <vector>

#include <vulkan/vulkan.h>

namespace vulkan_backend::gpu {

    class Device;

    /**
     * @brief 持有 swapchain 及其每个图像的视图。
     *
     * 窗口尺寸变化或 swapchain 过期时，宿主先等待设备空闲，再调用 recreate()。
     */
    class Swapchain
    {
    public:
        Swapchain(Device& device, VkSurfaceKHR surface, int width, int height);
        ~Swapchain();

        Swapchain(const Swapchain&) = delete;
        Swapchain& operator=(const Swapchain&) = delete;

        void recreate(int width, int height);

        [[nodiscard]] VkSwapchainKHR handle() const { return swapchain_; }
        [[nodiscard]] VkFormat format() const { return format_; }
        [[nodiscard]] VkExtent2D extent() const { return extent_; }
        [[nodiscard]] const std::vector<VkImage>& images() const { return images_; }
        [[nodiscard]] const std::vector<VkImageView>& views() const { return views_; }

    private:
        void create(int width, int height);
        void destroy_views();
        void destroy_swapchain();

        Device& device_;
        VkSurfaceKHR surface_ = VK_NULL_HANDLE;
        VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
        VkFormat format_ = VK_FORMAT_UNDEFINED;
        VkExtent2D extent_{0, 0};
        std::vector<VkImage> images_;
        std::vector<VkImageView> views_;
    };

} // namespace vulkan_backend::gpu
