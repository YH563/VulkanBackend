#include "debug/validation.hpp"

#include <cstdint>
#include <cstring>
#include <vector>

#include "utils/logger.hpp"

namespace vulkan_backend::debug {

    namespace {

        VKAPI_ATTR VkBool32 VKAPI_CALL debug_callback(
            VkDebugUtilsMessageSeverityFlagBitsEXT severity,
            VkDebugUtilsMessageTypeFlagsEXT /*types*/,
            const VkDebugUtilsMessengerCallbackDataEXT* callback_data, void* /*user_data*/)
        {
            const char* message = (callback_data != nullptr && callback_data->pMessage != nullptr)
                                      ? callback_data->pMessage
                                      : "<no message>";

            if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0) {
                VKB_LOG_ERROR("validation") << message;
            } else if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) != 0) {
                VKB_LOG_WARN("validation") << message;
            } else {
                VKB_LOG_INFO("validation") << message;
            }

            // 返回 VK_FALSE 表示“不要中止触发该消息的调用”
            return VK_FALSE;
        }

    } // namespace

    bool validation_layer_available()
    {
        std::uint32_t count = 0;
        if (vkEnumerateInstanceLayerProperties(&count, nullptr) != VK_SUCCESS) {
            return false;
        }

        std::vector<VkLayerProperties> layers(count);
        if (count > 0 && vkEnumerateInstanceLayerProperties(&count, layers.data()) != VK_SUCCESS) {
            return false;
        }

        for (const VkLayerProperties& layer : layers) {
            if (std::strcmp(layer.layerName, "VK_LAYER_KHRONOS_validation") == 0) {
                return true;
            }
        }
        return false;
    }

    bool instance_extension_available(const char* name)
    {
        std::uint32_t count = 0;
        if (vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr) != VK_SUCCESS) {
            return false;
        }

        std::vector<VkExtensionProperties> extensions(count);
        if (count > 0 && vkEnumerateInstanceExtensionProperties(nullptr, &count,
                                                                extensions.data()) != VK_SUCCESS) {
            return false;
        }

        for (const VkExtensionProperties& extension : extensions) {
            if (std::strcmp(extension.extensionName, name) == 0) {
                return true;
            }
        }
        return false;
    }

    VkDebugUtilsMessengerCreateInfoEXT debug_messenger_create_info()
    {
        VkDebugUtilsMessengerCreateInfoEXT info{};
        info.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        // 订阅哪些严重级别：一般只关心警告和错误
        info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                               VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        // 订阅哪些消息类型：通用 / 校验 / 性能
        info.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                           VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                           VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        info.pfnUserCallback = debug_callback;
        return info;
    }

    VkDebugUtilsMessengerEXT create_debug_messenger(VkInstance instance)
    {
        // vkCreateDebugUtilsMessengerEXT 是扩展函数，加载器不保证全局导出，
        // 必须用 vkGetInstanceProcAddr 自己取函数指针。
        auto create_fn = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"));
        if (create_fn == nullptr) {
            return VK_NULL_HANDLE;
        }

        VkDebugUtilsMessengerCreateInfoEXT info = debug_messenger_create_info();
        VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
        if (create_fn(instance, &info, nullptr, &messenger) != VK_SUCCESS) {
            VKB_LOG_WARN("validation") << "failed to create the debug utils messenger";
            return VK_NULL_HANDLE;
        }
        return messenger;
    }

    void destroy_debug_messenger(VkInstance instance, VkDebugUtilsMessengerEXT messenger)
    {
        if (messenger == VK_NULL_HANDLE) {
            return;
        }

        auto destroy_fn = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT"));
        if (destroy_fn != nullptr) {
            destroy_fn(instance, messenger, nullptr);
        }
    }

} // namespace vulkan_backend::debug
