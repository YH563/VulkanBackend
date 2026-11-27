#pragma once

#include <vulkan/vulkan.h>

namespace vulkan_backend::utils {

    inline const char* vk_result_string(VkResult result) noexcept
    {
        switch (result) {
            case VK_SUCCESS:
                return "VK_SUCCESS";
            case VK_NOT_READY:
                return "VK_NOT_READY";
            case VK_TIMEOUT:
                return "VK_TIMEOUT";
            case VK_ERROR_OUT_OF_HOST_MEMORY:
                return "VK_ERROR_OUT_OF_HOST_MEMORY";
            case VK_ERROR_OUT_OF_DEVICE_MEMORY:
                return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
            case VK_ERROR_INITIALIZATION_FAILED:
                return "VK_ERROR_INITIALIZATION_FAILED";
            case VK_ERROR_DEVICE_LOST:
                return "VK_ERROR_DEVICE_LOST";
            case VK_ERROR_LAYER_NOT_PRESENT:
                return "VK_ERROR_LAYER_NOT_PRESENT";
            case VK_ERROR_EXTENSION_NOT_PRESENT:
                return "VK_ERROR_EXTENSION_NOT_PRESENT";
            case VK_ERROR_FEATURE_NOT_PRESENT:
                return "VK_ERROR_FEATURE_NOT_PRESENT";
            case VK_ERROR_INCOMPATIBLE_DRIVER:
                return "VK_ERROR_INCOMPATIBLE_DRIVER";
            case VK_ERROR_UNKNOWN:
                return "VK_ERROR_UNKNOWN";
            default:
                return "VK_ERROR_<unknown>";
        }
    }

} // namespace vulkan_backend::utils

#define VKB_CHECK(expr)                                                                            \
    do {                                                                                           \
        const VkResult vkb_check_result_ = static_cast<VkResult>(expr);                            \
        if (vkb_check_result_ != VK_SUCCESS) {                                                     \
            throw std::runtime_error(std::string(#expr) + " failed: " +                            \
                                     vulkan_backend::utils::vk_result_string(vkb_check_result_));  \
        }                                                                                          \
    } while (false)
