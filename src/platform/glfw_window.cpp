#include "platform/glfw_window.hpp"

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "utils/logger.hpp"
#include "utils/vk_check.hpp"

namespace vulkan_backend::platform {

    namespace {

        void glfw_error_callback(int code, const char* description)
        {
            VKB_LOG_ERROR("platform")
                << "GLFW error " << code << ": "
                << (description != nullptr ? description : "<no description>");
        }

    } // namespace

    GlfwContext::GlfwContext()
    {
        glfwSetErrorCallback(glfw_error_callback);
        if (glfwInit() != GLFW_TRUE) {
            throw std::runtime_error("glfwInit failed");
        }
    }

    GlfwContext::~GlfwContext() { glfwTerminate(); }

    GlfwWindow::GlfwWindow(int width, int height, const char* title)
    {
        // GLFW_NO_API：GLFW 只管原生窗口，presentation 交给 Vulkan
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

        window_ = glfwCreateWindow(width, height, title, nullptr, nullptr);
        if (window_ == nullptr) {
            throw std::runtime_error("glfwCreateWindow failed");
        }
    }

    GlfwWindow::~GlfwWindow()
    {
        if (window_ != nullptr) {
            glfwDestroyWindow(window_);
        }
    }

    std::vector<const char*> GlfwWindow::required_instance_extensions()
    {
        std::uint32_t count = 0;
        const char** extensions = glfwGetRequiredInstanceExtensions(&count);
        if (extensions == nullptr) {
            throw std::runtime_error("glfwGetRequiredInstanceExtensions failed");
        }
        return std::vector<const char*>(extensions, extensions + count);
    }

    bool GlfwWindow::should_close() const { return glfwWindowShouldClose(window_) != 0; }

    void GlfwWindow::poll_events() { glfwPollEvents(); }

    VkSurfaceKHR GlfwWindow::create_surface(VkInstance instance) const
    {
        // GLFW 根据当前平台（X11/Wayland/Win32）选对应的 surface 扩展
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        VKB_CHECK(glfwCreateWindowSurface(instance, window_, nullptr, &surface));
        return surface;
    }

} // namespace vulkan_backend::platform
