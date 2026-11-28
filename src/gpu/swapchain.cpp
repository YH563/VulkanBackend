#include "gpu/swapchain.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "gpu/device.hpp"
#include "utils/logger.hpp"
#include "utils/vk_check.hpp"

namespace vulkan_backend::gpu {

    namespace {

        VkSurfaceFormatKHR choose_format(const std::vector<VkSurfaceFormatKHR>& formats)
        {
            // 老驱动可能只报一个 VK_FORMAT_UNDEFINED，表示"随便选"
            if (formats.size() == 1 && formats.front().format == VK_FORMAT_UNDEFINED) {
                return {VK_FORMAT_B8G8R8A8_SRGB, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
            }
            for (const VkSurfaceFormatKHR& candidate : formats) {
                if (candidate.format == VK_FORMAT_B8G8R8A8_SRGB &&
                    candidate.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                    return candidate;
                }
            }
            return formats.front();
        }

        VkPresentModeKHR choose_present_mode(const std::vector<VkPresentModeKHR>& modes)
        {
            for (const VkPresentModeKHR mode : modes) {
                if (mode == VK_PRESENT_MODE_MAILBOX_KHR) {
                    return mode; // 低延迟、不撕裂
                }
            }
            return VK_PRESENT_MODE_FIFO_KHR; // 保证存在，垂直同步
        }

        VkExtent2D choose_extent(const VkSurfaceCapabilitiesKHR& caps, int width, int height)
        {
            if (caps.currentExtent.width != 0xFFFFFFFFu) {
                return caps.currentExtent; // 平台指定了确切尺寸
            }
            VkExtent2D extent{static_cast<std::uint32_t>(width),
                              static_cast<std::uint32_t>(height)};
            extent.width =
                std::clamp(extent.width, caps.minImageExtent.width, caps.maxImageExtent.width);
            extent.height =
                std::clamp(extent.height, caps.minImageExtent.height, caps.maxImageExtent.height);
            return extent;
        }

    } // namespace

    Swapchain::Swapchain(Device& device, VkSurfaceKHR surface, int width, int height)
        : device_(device), surface_(surface)
    {
        create(width, height);
    }

    Swapchain::~Swapchain()
    {
        destroy_views();
        destroy_swapchain();
    }

    void Swapchain::recreate(int width, int height)
    {
        destroy_views();
        destroy_swapchain();
        create(width, height);
    }

    void Swapchain::create(int width, int height)
    {
        const VkPhysicalDevice physical = device_.physical();

        VkSurfaceCapabilitiesKHR caps{};
        VKB_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface_, &caps));

        std::uint32_t format_count = 0;
        VKB_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface_, &format_count, nullptr));
        std::vector<VkSurfaceFormatKHR> formats(format_count);
        if (format_count > 0) {
            VKB_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface_, &format_count,
                                                           formats.data()));
        }

        std::uint32_t mode_count = 0;
        VKB_CHECK(
            vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface_, &mode_count, nullptr));
        std::vector<VkPresentModeKHR> modes(mode_count);
        if (mode_count > 0) {
            VKB_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface_, &mode_count,
                                                                modes.data()));
        }

        const VkSurfaceFormatKHR chosen_format = choose_format(formats);
        format_ = chosen_format.format;
        extent_ = choose_extent(caps, width, height);
        const VkPresentModeKHR present_mode = choose_present_mode(modes);

        std::uint32_t image_count = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && image_count > caps.maxImageCount) {
            image_count = caps.maxImageCount;
        }

        const std::uint32_t family_indices[] = {device_.graphics_family(),
                                                device_.present_family()};
        const bool same_family = device_.graphics_family() == device_.present_family();

        VkSwapchainCreateInfoKHR info{};
        info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        info.surface = surface_;
        info.minImageCount = image_count;
        info.imageFormat = format_;
        info.imageColorSpace = chosen_format.colorSpace;
        info.imageExtent = extent_;
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if (same_family) {
            info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        } else {
            info.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            info.queueFamilyIndexCount = 2;
            info.pQueueFamilyIndices = family_indices;
        }
        info.preTransform = caps.currentTransform;
        info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        info.presentMode = present_mode;
        info.clipped = VK_TRUE;
        info.oldSwapchain = VK_NULL_HANDLE;

        VKB_CHECK(
            device_.functions().create_swapchain(device_.handle(), &info, nullptr, &swapchain_));

        std::uint32_t actual_count = 0;
        VKB_CHECK(device_.functions().get_swapchain_images(device_.handle(), swapchain_,
                                                           &actual_count, nullptr));
        images_.resize(actual_count);
        VKB_CHECK(device_.functions().get_swapchain_images(device_.handle(), swapchain_,
                                                           &actual_count, images_.data()));

        views_.resize(images_.size());
        for (std::size_t i = 0; i < images_.size(); ++i) {
            VkImageViewCreateInfo view_info{};
            view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            view_info.image = images_[i];
            view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
            view_info.format = format_;
            view_info.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
            view_info.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
            view_info.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
            view_info.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
            view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            view_info.subresourceRange.baseMipLevel = 0;
            view_info.subresourceRange.levelCount = 1;
            view_info.subresourceRange.baseArrayLayer = 0;
            view_info.subresourceRange.layerCount = 1;
            VKB_CHECK(vkCreateImageView(device_.handle(), &view_info, nullptr, &views_[i]));
        }

        VKB_LOG_INFO("swapchain") << "created: format=" << static_cast<int>(format_)
                                  << ", present_mode=" << static_cast<int>(present_mode)
                                  << ", extent=" << extent_.width << 'x' << extent_.height
                                  << ", images=" << images_.size();
    }

    void Swapchain::destroy_views()
    {
        for (const VkImageView view : views_) {
            vkDestroyImageView(device_.handle(), view, nullptr);
        }
        views_.clear();
    }

    void Swapchain::destroy_swapchain()
    {
        if (swapchain_ != VK_NULL_HANDLE) {
            device_.functions().destroy_swapchain(device_.handle(), swapchain_, nullptr);
            swapchain_ = VK_NULL_HANDLE;
        }
        images_.clear();
    }

} // namespace vulkan_backend::gpu
