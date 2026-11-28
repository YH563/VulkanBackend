#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <vector>

#include <vulkan/vulkan.h>

namespace vulkan_backend::platform {

    /**
     * @brief 管理 GLFW 的全局生命周期。
     *
     * 必须先构造 GlfwContext，再创建 GlfwWindow 或查询 surface 扩展。
     */
    class GlfwContext
    {
    public:
        GlfwContext();
        ~GlfwContext();

        GlfwContext(const GlfwContext&) = delete;
        GlfwContext& operator=(const GlfwContext&) = delete;
    };

    /**
     * @brief 持有一个 GLFW_NO_API 窗口，并把它转换为 VkSurfaceKHR。
     */
    class GlfwWindow
    {
    public:
        GlfwWindow(int width, int height, const char* title);
        ~GlfwWindow();

        GlfwWindow(const GlfwWindow&) = delete;
        GlfwWindow& operator=(const GlfwWindow&) = delete;

        /**
         * @brief 返回当前平台创建 surface 所需的实例扩展。
         *
         * @note GLFW 必须已初始化；否则抛出 std::runtime_error。
         */
        [[nodiscard]] static std::vector<const char*> required_instance_extensions();

        /**
         * @brief 查询窗口是否收到关闭请求。
         */
        [[nodiscard]] bool should_close() const;

        /**
         * @brief 轮询窗口和输入事件。
         */
        void poll_events();

        /**
         * @brief 从窗口创建 Vulkan surface。
         */
        [[nodiscard]] VkSurfaceKHR create_surface(VkInstance instance) const;

        [[nodiscard]] GLFWwindow* handle() const { return window_; }

    private:
        GLFWwindow* window_ = nullptr;
    };

} // namespace vulkan_backend::platform
