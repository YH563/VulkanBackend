#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "gpu/device.hpp"
#include "gpu/instance.hpp"
#include "platform/glfw_window.hpp"
#include "utils/logger.hpp"

namespace {

    struct Options
    {
        bool list_gpus = false;
        bool validation = true;
        std::string gpu;
    };

    void print_usage()
    {
        std::cout << "vulkanbackend - Vulkan learning sandbox\n"
                  << "\n"
                  << "Usage: vulkanbackend [options]\n"
                  << "\n"
                  << "Options:\n"
                  << "  --list-gpus          Enumerate Vulkan devices and exit (no window)\n"
                  << "  --gpu <index|name>   Select a device by index or name substring\n"
                  << "  --no-validation      Disable the Khronos validation layer\n"
                  << "  -h, --help           Show this help\n";
    }

    Options parse_options(int argc, char** argv)
    {
        Options options;
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--list-gpus") {
                options.list_gpus = true;
            } else if (arg == "--gpu") {
                if (++i >= argc) {
                    throw std::runtime_error("--gpu requires a value");
                }
                options.gpu = argv[i];
            } else if (arg == "--no-validation") {
                options.validation = false;
            } else if (arg == "-h" || arg == "--help") {
                print_usage();
                std::exit(EXIT_SUCCESS);
            } else {
                throw std::runtime_error("unknown option: " + arg);
            }
        }
        return options;
    }

    void print_gpus(const std::vector<vulkan_backend::gpu::DeviceSummary>& summaries)
    {
        for (const vulkan_backend::gpu::DeviceSummary& summary : summaries) {
            std::cout << '[' << summary.index << "] " << summary.properties.deviceName << " ("
                      << vulkan_backend::gpu::device_type_string(summary.type) << ", Vulkan "
                      << vulkan_backend::gpu::api_version_string(summary.api_version) << ")\n";
        }
    }

} // namespace

int main(int argc, char** argv)
{
    try {
        const Options options = parse_options(argc, argv);

        // 设备列表必须能在没有窗口（因而没有 GLFW/X11）的情况下工作，
        // 所以这里创建的实例不带 surface 扩展。
        if (options.list_gpus) {
            vulkan_backend::gpu::InstanceConfig config;
            config.app_name = "VulkanBackend (device list)";
            config.enable_validation = options.validation;

            vulkan_backend::gpu::Instance instance(config);
            const std::vector<vulkan_backend::gpu::DeviceSummary> summaries =
                vulkan_backend::gpu::Device::enumerate(instance.handle());
            if (summaries.empty()) {
                VKB_LOG_ERROR("app") << "no Vulkan physical devices were found";
                return EXIT_FAILURE;
            }

            print_gpus(summaries);
            return EXIT_SUCCESS;
        }

        // 必须先初始化 GLFW 才能查询 surface 扩展；
        // 实例的寿命要长于 surface 和 device。
        vulkan_backend::platform::GlfwContext glfw;

        vulkan_backend::gpu::InstanceConfig config;
        config.app_name = "VulkanBackend (M0)";
        config.enable_validation = options.validation;
        config.extensions = vulkan_backend::platform::GlfwWindow::required_instance_extensions();

        vulkan_backend::gpu::Instance instance(config);
        vulkan_backend::platform::GlfwWindow window(1280, 720, "VulkanBackend");

        VkSurfaceKHR surface = window.create_surface(instance.handle());

        // device 依赖 surface，必须比它先销毁；surface 又必须比 instance 先销毁。
        {
            vulkan_backend::gpu::Device device(instance.handle(), surface, options.gpu);
            VKB_LOG_INFO("app") << "M0 complete: logical device and queues are ready";
            vulkan_backend::utils::Logger::instance().flush();
        }

        vkDestroySurfaceKHR(instance.handle(), surface, nullptr);
        return EXIT_SUCCESS;
    } catch (const std::exception& exception) {
        VKB_LOG_ERROR("app") << exception.what();
        return EXIT_FAILURE;
    }
}
