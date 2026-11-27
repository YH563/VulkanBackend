#include "gpu/instance.hpp"

#include <cstdint>
#include <cstring>

#include "debug/validation.hpp"
#include "utils/logger.hpp"
#include "utils/vk_check.hpp"

namespace vulkan_backend::gpu {

    namespace {

        void add_extension(std::vector<const char*>& extensions, const char* name)
        {
            for (const char* existing : extensions) {
                if (std::strcmp(existing, name) == 0) {
                    return; // 去重
                }
            }
            extensions.push_back(name);
        }

    } // namespace

    Instance::Instance(const InstanceConfig& config)
    {
        const bool validation_available = debug::validation_layer_available();
        const bool debug_utils_available =
            debug::instance_extension_available(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

        validation_enabled_ = config.enable_validation && validation_available;
        if (config.enable_validation && !validation_available) {
            VKB_LOG_WARN("gpu") << "VK_LAYER_KHRONOS_validation is not installed; continuing "
                                   "without it";
        }

        // 想在创建阶段接收验证消息，就要有 debug utils 扩展
        std::vector<const char*> extensions = config.extensions;
        if (debug_utils_available) {
            add_extension(extensions, VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }

        std::vector<const char*> layers;
        if (validation_enabled_) {
            layers.push_back("VK_LAYER_KHRONOS_validation");
        }

        VkApplicationInfo app_info{};
        app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app_info.pApplicationName = config.app_name.c_str();
        app_info.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
        app_info.pEngineName = "VulkanBackend";
        app_info.engineVersion = VK_MAKE_VERSION(0, 1, 0);
        app_info.apiVersion = VK_API_VERSION_1_3; // 目标 Vulkan 1.3

        // 挂到 pNext：让 vkCreateInstance 阶段的验证消息也能被捕获
        VkDebugUtilsMessengerCreateInfoEXT debug_info = debug::debug_messenger_create_info();

        VkInstanceCreateInfo create_info{};
        create_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        create_info.pApplicationInfo = &app_info;
        create_info.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
        create_info.ppEnabledExtensionNames = extensions.empty() ? nullptr : extensions.data();
        create_info.enabledLayerCount = static_cast<std::uint32_t>(layers.size());
        create_info.ppEnabledLayerNames = layers.empty() ? nullptr : layers.data();
        create_info.pNext = debug_utils_available ? &debug_info : nullptr;

        VKB_CHECK(vkCreateInstance(&create_info, nullptr, &instance_));

        if (debug_utils_available) {
            debug_messenger_ = debug::create_debug_messenger(instance_);
        }

        VKB_LOG_INFO("gpu") << "instance created ("
                            << (validation_enabled_ ? "validation on" : "validation off") << ", "
                            << (debug_utils_available ? "debug utils on" : "debug utils off")
                            << ')';
    }

    Instance::~Instance()
    {
        // 销毁顺序：先 messenger，再 instance
        debug::destroy_debug_messenger(instance_, debug_messenger_);
        if (instance_ != VK_NULL_HANDLE) {
            vkDestroyInstance(instance_, nullptr);
        }
    }

} // namespace vulkan_backend::gpu
