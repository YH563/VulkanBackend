#pragma once

#include <vulkan/vulkan.h>

namespace vulkan_backend::debug {

    // VK_LAYER_KHRONOS_validation 是否可用
    [[nodiscard]] bool validation_layer_available();

    // 某个实例扩展是否可用，例如 VK_EXT_DEBUG_UTILS_EXTENSION_NAME
    [[nodiscard]] bool instance_extension_available(const char* name);

    // 构造 messenger 创建信息；同一份既能用于 pNext，也能用于创建 messenger
    [[nodiscard]] VkDebugUtilsMessengerCreateInfoEXT debug_messenger_create_info();

    // 创建 / 销毁 debug messenger
    VkDebugUtilsMessengerEXT create_debug_messenger(VkInstance instance);
    void destroy_debug_messenger(VkInstance instance, VkDebugUtilsMessengerEXT messenger);

} // namespace vulkan_backend::debug
