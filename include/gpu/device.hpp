#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

namespace vulkan_backend::gpu {

    /**
     * @brief 图形和呈现队列族的索引。
     */
    struct QueueFamilyIndices
    {
        std::optional<std::uint32_t> graphics;
        std::optional<std::uint32_t> present;

        [[nodiscard]] bool complete() const { return graphics.has_value() && present.has_value(); }
    };

    /**
     * @brief Device::enumerate() 返回的一块物理设备信息。
     */
    struct DeviceSummary
    {
        /// 枚举顺序中的下标，可直接传给 --gpu。
        std::uint32_t index = 0;

        /// 物理设备句柄。
        VkPhysicalDevice handle = VK_NULL_HANDLE;

        /// 驱动报告的完整属性。
        VkPhysicalDeviceProperties properties{};

        /// 设备类型（独显、核显、虚拟、CPU）。
        VkPhysicalDeviceType type = VK_PHYSICAL_DEVICE_TYPE_OTHER;

        /// 设备支持的 Vulkan 版本。
        std::uint32_t api_version = 0;
    };

    /**
     * @brief 返回设备类型的可读名称，用于日志和 --list-gpus。
     */
    [[nodiscard]] std::string device_type_string(VkPhysicalDeviceType type);

    /**
     * @brief 把打包的 Vulkan 版本号格式化为 "major.minor.patch"。
     */
    [[nodiscard]] std::string api_version_string(std::uint32_t version);

    // 通过 vkGetDeviceProcAddr 解析出来的扩展函数指针
    struct DeviceFunctions
    {
        PFN_vkCreateSwapchainKHR create_swapchain = nullptr;
        PFN_vkDestroySwapchainKHR destroy_swapchain = nullptr;
        PFN_vkGetSwapchainImagesKHR get_swapchain_images = nullptr;
        PFN_vkAcquireNextImageKHR acquire_next_image = nullptr;
        PFN_vkQueuePresentKHR queue_present = nullptr;
    };

    /**
     * @brief 选择物理设备、创建逻辑设备并获取队列。
     *
     * 目标版本是 Vulkan 1.3，dynamic rendering 作为核心特性在逻辑设备上启用。
     * 设备必须能向 surface 呈现，并同时提供图形与呈现队列族。
     */
    class Device
    {
    public:
        /**
         * @brief 枚举物理设备并创建逻辑设备。
         *
         * @param instance 已创建的 Vulkan 实例。
         * @param surface 窗口 surface；用于检查呈现支持。
         * @param selector 为空时按评分选择；纯数字按索引选择；其他值按设备名子串匹配。
         */
        Device(VkInstance instance, VkSurfaceKHR surface, const std::string& selector);

        ~Device();

        Device(const Device&) = delete;
        Device& operator=(const Device&) = delete;

        [[nodiscard]] VkPhysicalDevice physical() const { return physical_; }
        [[nodiscard]] VkDevice handle() const { return device_; }
        [[nodiscard]] std::uint32_t graphics_family() const { return graphics_family_; }
        [[nodiscard]] std::uint32_t present_family() const { return present_family_; }
        [[nodiscard]] VkQueue graphics_queue() const { return graphics_queue_; }
        [[nodiscard]] VkQueue present_queue() const { return present_queue_; }
        [[nodiscard]] const VkPhysicalDeviceProperties& properties() const { return properties_; }
        [[nodiscard]] const DeviceFunctions& functions() const { return functions_; }

        /**
         * @brief 枚举全部物理设备，但不创建逻辑设备。
         */
        [[nodiscard]] static std::vector<DeviceSummary> enumerate(VkInstance instance);

    private:
        VkPhysicalDevice physical_ = VK_NULL_HANDLE;
        VkDevice device_ = VK_NULL_HANDLE;
        std::uint32_t graphics_family_ = 0;
        std::uint32_t present_family_ = 0;
        VkQueue graphics_queue_ = VK_NULL_HANDLE;
        VkQueue present_queue_ = VK_NULL_HANDLE;
        VkPhysicalDeviceProperties properties_{};
        DeviceFunctions functions_{};
    };

} // namespace vulkan_backend::gpu
