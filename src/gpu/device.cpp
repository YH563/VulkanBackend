#include "gpu/device.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "utils/logger.hpp"
#include "utils/vk_check.hpp"

namespace vulkan_backend::gpu {

    namespace {

        std::string to_lower(std::string value)
        {
            std::transform(value.begin(), value.end(), value.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return value;
        }

        bool has_device_extension(VkPhysicalDevice device, const char* name)
        {
            std::uint32_t count = 0;
            if (vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr) !=
                VK_SUCCESS) {
                return false;
            }

            std::vector<VkExtensionProperties> extensions(count);
            if (count > 0 && vkEnumerateDeviceExtensionProperties(
                                 device, nullptr, &count, extensions.data()) != VK_SUCCESS) {
                return false;
            }

            for (const VkExtensionProperties& extension : extensions) {
                if (std::strcmp(extension.extensionName, name) == 0) {
                    return true;
                }
            }
            return false;
        }

        // 找到第一个图形队列族，以及第一个能向 surface 呈现的队列族。
        // 桌面 GPU 上它们常常是同一个队列族，但这里不假设这一点。
        QueueFamilyIndices find_queue_families(VkPhysicalDevice device, VkSurfaceKHR surface)
        {
            QueueFamilyIndices indices;

            std::uint32_t count = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
            std::vector<VkQueueFamilyProperties> families(count);
            if (count > 0) {
                vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());
            }

            for (std::uint32_t i = 0; i < count; ++i) {
                if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0 && !indices.graphics) {
                    indices.graphics = i;
                }

                if (surface != VK_NULL_HANDLE) {
                    VkBool32 present_supported = VK_FALSE;
                    if (vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface,
                                                             &present_supported) == VK_SUCCESS &&
                        present_supported == VK_TRUE && !indices.present) {
                        indices.present = i;
                    }
                }
            }

            return indices;
        }

        bool has_dynamic_rendering(VkPhysicalDevice device)
        {
            VkPhysicalDeviceVulkan13Features features13{};
            features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;

            VkPhysicalDeviceFeatures2 features2{};
            features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
            features2.pNext = &features13;
            vkGetPhysicalDeviceFeatures2(device, &features2);
            return features13.dynamicRendering == VK_TRUE;
        }

        // 只有满足以下条件的设备才可用：支持沙盒依赖的 1.3 特性、
        // 能向窗口 surface 呈现，并且同时提供图形和呈现队列族。
        bool is_compatible(VkPhysicalDevice device, VkSurfaceKHR surface, std::string& reason)
        {
            VkPhysicalDeviceProperties properties{};
            vkGetPhysicalDeviceProperties(device, &properties);

            if (properties.apiVersion < VK_API_VERSION_1_3) {
                reason = "requires Vulkan 1.3";
                return false;
            }
            if (!has_dynamic_rendering(device)) {
                reason = "dynamic rendering is not supported";
                return false;
            }
            if (surface != VK_NULL_HANDLE &&
                !has_device_extension(device, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
                reason = "VK_KHR_swapchain is missing";
                return false;
            }

            const QueueFamilyIndices indices = find_queue_families(device, surface);
            if (!indices.graphics) {
                reason = "no graphics queue family";
                return false;
            }
            if (surface != VK_NULL_HANDLE && !indices.present) {
                reason = "no present queue family";
                return false;
            }
            return true;
        }

        // 优先独显，其次核显，最后才是虚拟 GPU 或 CPU 回退。
        int device_score(const DeviceSummary& summary)
        {
            switch (summary.type) {
                case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
                    return 1000;
                case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
                    return 500;
                case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
                    return 300;
                case VK_PHYSICAL_DEVICE_TYPE_CPU:
                    return 100;
                default:
                    return 0;
            }
        }

        bool selector_matches(const DeviceSummary& summary, const std::string& selector)
        {
            if (selector.empty()) {
                return false;
            }

            const bool numeric = std::all_of(selector.begin(), selector.end(),
                                             [](unsigned char c) { return std::isdigit(c) != 0; });
            if (numeric) {
                return std::stoul(selector) == summary.index;
            }

            return to_lower(summary.properties.deviceName).find(to_lower(selector)) !=
                   std::string::npos;
        }

    } // namespace

    std::string device_type_string(VkPhysicalDeviceType type)
    {
        switch (type) {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
                return "discrete";
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
                return "integrated";
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
                return "virtual";
            case VK_PHYSICAL_DEVICE_TYPE_CPU:
                return "cpu";
            default:
                return "other";
        }
    }

    std::string api_version_string(std::uint32_t version)
    {
        std::ostringstream out;
        out << VK_VERSION_MAJOR(version) << '.' << VK_VERSION_MINOR(version) << '.'
            << VK_VERSION_PATCH(version);
        return out.str();
    }

    std::vector<DeviceSummary> Device::enumerate(VkInstance instance)
    {
        std::uint32_t count = 0;
        VKB_CHECK(vkEnumeratePhysicalDevices(instance, &count, nullptr));

        std::vector<DeviceSummary> summaries;
        if (count == 0) {
            return summaries;
        }

        std::vector<VkPhysicalDevice> devices(count);
        VKB_CHECK(vkEnumeratePhysicalDevices(instance, &count, devices.data()));

        summaries.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            DeviceSummary summary{};
            summary.index = i;
            summary.handle = devices[i];
            vkGetPhysicalDeviceProperties(devices[i], &summary.properties);
            summary.type = summary.properties.deviceType;
            summary.api_version = summary.properties.apiVersion;
            summaries.push_back(summary);
        }
        return summaries;
    }

    Device::Device(VkInstance instance, VkSurfaceKHR surface, const std::string& selector)
    {
        const std::vector<DeviceSummary> summaries = enumerate(instance);
        if (summaries.empty()) {
            throw std::runtime_error("no Vulkan physical devices were found");
        }

        // 先打印全部设备：这样 --gpu 的下标更容易发现，
        // 选择失败时也能看出某块设备为什么被排除。
        for (const DeviceSummary& summary : summaries) {
            VKB_LOG_INFO("gpu") << "gpu[" << summary.index << "] " << summary.properties.deviceName
                                << " (" << device_type_string(summary.type) << ", Vulkan "
                                << api_version_string(summary.api_version) << ')';
        }

        const DeviceSummary* selected = nullptr;
        std::string last_reason;

        // 显式选择器优先于评分。纯数字按下面打印的下标处理；
        // 其他值按设备名做大小写不敏感的子串匹配。
        if (!selector.empty()) {
            for (const DeviceSummary& summary : summaries) {
                if (!selector_matches(summary, selector)) {
                    continue;
                }

                std::string reason;
                if (is_compatible(summary.handle, surface, reason)) {
                    selected = &summary;
                    break;
                }
                last_reason = reason;
            }

            if (selected == nullptr) {
                throw std::runtime_error("no compatible GPU matched --gpu '" + selector + "'" +
                                         (last_reason.empty() ? "" : " (" + last_reason + ")"));
            }
        } else {
            int best_score = -1;
            for (const DeviceSummary& summary : summaries) {
                std::string reason;
                if (!is_compatible(summary.handle, surface, reason)) {
                    last_reason = reason;
                    continue;
                }

                const int score = device_score(summary);
                if (score > best_score) {
                    best_score = score;
                    selected = &summary;
                }
            }

            if (selected == nullptr) {
                throw std::runtime_error("no compatible Vulkan 1.3 GPU found" +
                                         (last_reason.empty() ? "" : " (" + last_reason + ")"));
            }
        }

        physical_ = selected->handle;
        properties_ = selected->properties;

        const QueueFamilyIndices indices = find_queue_families(physical_, surface);
        if (!indices.complete()) {
            throw std::runtime_error(
                "the selected GPU does not provide graphics and present queues");
        }

        graphics_family_ = *indices.graphics;
        present_family_ = *indices.present;

        // 队列族去重：graphics 和 present 在桌面卡上常是同一个，
        // 同一个族不能重复出现在 queueCreateInfos 里。
        std::vector<std::uint32_t> unique_families = {graphics_family_};
        if (present_family_ != graphics_family_) {
            unique_families.push_back(present_family_);
        }

        const float queue_priority = 1.0f;
        std::vector<VkDeviceQueueCreateInfo> queue_infos(unique_families.size());
        for (std::size_t i = 0; i < unique_families.size(); ++i) {
            queue_infos[i].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            queue_infos[i].queueFamilyIndex = unique_families[i];
            queue_infos[i].queueCount = 1;
            queue_infos[i].pQueuePriorities = &queue_priority;
        }

        // 先查设备支持哪些特性，再决定启用什么，避免盲开不支持的选项。
        VkPhysicalDeviceVulkan13Features supported13{};
        supported13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;

        VkPhysicalDeviceFeatures2 supported_features2{};
        supported_features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        supported_features2.pNext = &supported13;
        vkGetPhysicalDeviceFeatures2(physical_, &supported_features2);

        if (supported13.dynamicRendering != VK_TRUE) {
            throw std::runtime_error("the selected GPU does not support dynamic rendering");
        }

        // dynamic rendering 是 Vulkan 1.3 核心特性，但仍需在逻辑设备上显式启用；
        // synchronization2 仅在实际支持时启用。
        VkPhysicalDeviceVulkan13Features enabled13{};
        enabled13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
        enabled13.dynamicRendering = VK_TRUE;
        enabled13.synchronization2 = supported13.synchronization2;

        const char* device_extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};

        VkDeviceCreateInfo create_info{};
        create_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        create_info.pNext = &enabled13;
        create_info.queueCreateInfoCount = static_cast<std::uint32_t>(queue_infos.size());
        create_info.pQueueCreateInfos = queue_infos.data();
        create_info.enabledExtensionCount = 1;
        create_info.ppEnabledExtensionNames = device_extensions;

        VKB_CHECK(vkCreateDevice(physical_, &create_info, nullptr, &device_));

        vkGetDeviceQueue(device_, graphics_family_, 0, &graphics_queue_);
        vkGetDeviceQueue(device_, present_family_, 0, &present_queue_);

        // swapchain 相关是扩展函数，用 vkGetDeviceProcAddr 显式解析
        const auto load = [this](const char* name) -> PFN_vkVoidFunction {
            PFN_vkVoidFunction function = vkGetDeviceProcAddr(device_, name);
            if (function == nullptr) {
                throw std::runtime_error(std::string("missing device function: ") + name);
            }
            return function;
        };

        functions_.create_swapchain =
            reinterpret_cast<PFN_vkCreateSwapchainKHR>(load("vkCreateSwapchainKHR"));
        functions_.destroy_swapchain =
            reinterpret_cast<PFN_vkDestroySwapchainKHR>(load("vkDestroySwapchainKHR"));
        functions_.get_swapchain_images =
            reinterpret_cast<PFN_vkGetSwapchainImagesKHR>(load("vkGetSwapchainImagesKHR"));
        functions_.acquire_next_image =
            reinterpret_cast<PFN_vkAcquireNextImageKHR>(load("vkAcquireNextImageKHR"));
        functions_.queue_present =
            reinterpret_cast<PFN_vkQueuePresentKHR>(load("vkQueuePresentKHR"));

        VKB_LOG_INFO("gpu") << "selected gpu[" << selected->index << "] " << properties_.deviceName
                            << " (" << device_type_string(properties_.deviceType) << ", Vulkan "
                            << api_version_string(properties_.apiVersion) << ')';
        VKB_LOG_INFO("gpu") << "queues: graphics=" << graphics_family_
                            << ", present=" << present_family_ << ", synchronization2="
                            << (enabled13.synchronization2 == VK_TRUE ? "on" : "off");
    }

    Device::~Device()
    {
        if (device_ != VK_NULL_HANDLE) {
            vkDestroyDevice(device_, nullptr);
        }
    }

} // namespace vulkan_backend::gpu
