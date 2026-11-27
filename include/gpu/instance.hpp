#pragma once

#include <string>
#include <vector>

#include <vulkan/vulkan.h>

namespace vulkan_backend::gpu {

    struct InstanceConfig
    {
        std::string app_name = "VulkanBackend";
        bool enable_validation = true;
        std::vector<const char*> extensions; // 宿主需要的实例扩展
    };

    class Instance
    {
    public:
        explicit Instance(const InstanceConfig& config);
        ~Instance();

        Instance(const Instance&) = delete;
        Instance& operator=(const Instance&) = delete;

        [[nodiscard]] VkInstance handle() const { return instance_; }
        [[nodiscard]] bool validation_enabled() const { return validation_enabled_; }

    private:
        VkInstance instance_ = VK_NULL_HANDLE;
        VkDebugUtilsMessengerEXT debug_messenger_ = VK_NULL_HANDLE;
        bool validation_enabled_ = false;
    };

} // namespace vulkan_backend::gpu
