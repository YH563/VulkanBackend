#include "renderer/renderer.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "gpu/device.hpp"
#include "gpu/swapchain.hpp"
#include "utils/logger.hpp"
#include "utils/vk_check.hpp"

namespace vulkan_backend::renderer {

    namespace {

        void image_barrier(VkCommandBuffer command_buffer, VkImage image, VkImageLayout old_layout,
                           VkImageLayout new_layout, VkPipelineStageFlags2 src_stage,
                           VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
                           VkAccessFlags2 dst_access)
        {
            VkImageMemoryBarrier2 barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            barrier.srcStageMask = src_stage;
            barrier.srcAccessMask = src_access;
            barrier.dstStageMask = dst_stage;
            barrier.dstAccessMask = dst_access;
            barrier.oldLayout = old_layout;
            barrier.newLayout = new_layout;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image;
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            barrier.subresourceRange.baseMipLevel = 0;
            barrier.subresourceRange.levelCount = 1;
            barrier.subresourceRange.baseArrayLayer = 0;
            barrier.subresourceRange.layerCount = 1;

            VkDependencyInfo dependency{};
            dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            dependency.imageMemoryBarrierCount = 1;
            dependency.pImageMemoryBarriers = &barrier;
            vkCmdPipelineBarrier2(command_buffer, &dependency);
        }

    } // namespace

    Renderer::Renderer(gpu::Device& device, gpu::Swapchain& swapchain)
        : device_(device), pipeline_(device, swapchain.format())
    {
        VkCommandPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool_info.queueFamilyIndex = device_.graphics_family();
        VKB_CHECK(vkCreateCommandPool(device_.handle(), &pool_info, nullptr, &command_pool_));

        VkCommandBufferAllocateInfo alloc_info{};
        alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        alloc_info.commandPool = command_pool_;
        alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc_info.commandBufferCount = kMaxFramesInFlight;
        VKB_CHECK(vkAllocateCommandBuffers(device_.handle(), &alloc_info, command_buffers_.data()));

        VkSemaphoreCreateInfo semaphore_info{};
        semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        for (std::uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
            VKB_CHECK(vkCreateSemaphore(device_.handle(), &semaphore_info, nullptr,
                                        &image_available_[i]));
        }

        // render_finished 按 swapchain 图像数分配（按图像而非按帧）
        render_finished_.resize(swapchain.images().size());
        for (VkSemaphore& semaphore : render_finished_) {
            VKB_CHECK(vkCreateSemaphore(device_.handle(), &semaphore_info, nullptr, &semaphore));
        }

        VkFenceCreateInfo fence_info{};
        fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT; // 初始已 signaled，首帧不卡
        for (std::uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
            VKB_CHECK(vkCreateFence(device_.handle(), &fence_info, nullptr, &in_flight_[i]));
        }

        VKB_LOG_INFO("renderer") << "created: frames_in_flight=" << kMaxFramesInFlight
                                 << ", swapchain_images=" << render_finished_.size();
    }

    Renderer::~Renderer()
    {
        vkDeviceWaitIdle(device_.handle());

        for (const VkSemaphore semaphore : image_available_) {
            if (semaphore != VK_NULL_HANDLE) {
                vkDestroySemaphore(device_.handle(), semaphore, nullptr);
            }
        }
        for (const VkSemaphore semaphore : render_finished_) {
            if (semaphore != VK_NULL_HANDLE) {
                vkDestroySemaphore(device_.handle(), semaphore, nullptr);
            }
        }
        for (const VkFence fence : in_flight_) {
            if (fence != VK_NULL_HANDLE) {
                vkDestroyFence(device_.handle(), fence, nullptr);
            }
        }
        if (command_pool_ != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device_.handle(), command_pool_, nullptr);
        }
    }

    void Renderer::record_clear_pass(VkCommandBuffer command_buffer, VkImage image,
                                     VkImageView view, VkExtent2D extent)
    {
        VkCommandBufferBeginInfo begin_info{};
        begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VKB_CHECK(vkBeginCommandBuffer(command_buffer, &begin_info));

        // 丢弃旧内容（UNDEFINED）→ 颜色附件布局
        image_barrier(command_buffer, image, VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_NONE,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

        VkRenderingAttachmentInfo color_attachment{};
        color_attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        color_attachment.imageView = view;
        color_attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color_attachment.clearValue.color.float32[0] = 0.05f;
        color_attachment.clearValue.color.float32[1] = 0.06f;
        color_attachment.clearValue.color.float32[2] = 0.09f;
        color_attachment.clearValue.color.float32[3] = 1.0f;

        VkRenderingInfo rendering{};
        rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        rendering.renderArea.offset = {0, 0};
        rendering.renderArea.extent = extent;
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &color_attachment;

        vkCmdBeginRendering(command_buffer, &rendering);

        // M2：画一个三角形。顶点写死在 vertex shader 里（gl_VertexIndex）。
        vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.handle());

        VkViewport viewport{};
        viewport.x = 0.0f;
        viewport.y = 0.0f;
        viewport.width = static_cast<float>(extent.width);
        viewport.height = static_cast<float>(extent.height);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(command_buffer, 0, 1, &viewport);

        VkRect2D scissor{};
        scissor.offset = {0, 0};
        scissor.extent = extent;
        vkCmdSetScissor(command_buffer, 0, 1, &scissor);

        vkCmdDraw(command_buffer, 3, 1, 0, 0);

        vkCmdEndRendering(command_buffer);

        // 颜色附件 → 可呈现布局
        image_barrier(
            command_buffer, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE);

        VKB_CHECK(vkEndCommandBuffer(command_buffer));
    }

    bool Renderer::draw_frame(gpu::Swapchain& swapchain)
    {
        VkDevice device = device_.handle();
        VkFence frame_fence = in_flight_[current_frame_];
        VKB_CHECK(vkWaitForFences(device, 1, &frame_fence, VK_TRUE, UINT64_MAX));

        std::uint32_t image_index = 0;
        const VkResult acquire = device_.functions().acquire_next_image(
            device, swapchain.handle(), UINT64_MAX, image_available_[current_frame_],
            VK_NULL_HANDLE, &image_index);
        if (acquire == VK_ERROR_OUT_OF_DATE_KHR) {
            return false;
        }
        if (acquire != VK_SUCCESS && acquire != VK_SUBOPTIMAL_KHR) {
            throw std::runtime_error(std::string("vkAcquireNextImageKHR failed: ") +
                                     utils::vk_result_string(acquire));
        }

        VKB_CHECK(vkResetFences(device, 1, &frame_fence));

        VkCommandBuffer command_buffer = command_buffers_[current_frame_];
        VKB_CHECK(vkResetCommandBuffer(command_buffer, 0));

        record_clear_pass(command_buffer, swapchain.images()[image_index],
                          swapchain.views()[image_index], swapchain.extent());

        VkSemaphoreSubmitInfo wait_info{};
        wait_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
        wait_info.semaphore = image_available_[current_frame_];
        wait_info.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

        VkSemaphoreSubmitInfo signal_info{};
        signal_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
        signal_info.semaphore = render_finished_[image_index];
        signal_info.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;

        VkCommandBufferSubmitInfo command_info{};
        command_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
        command_info.commandBuffer = command_buffer;

        VkSubmitInfo2 submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
        submit.waitSemaphoreInfoCount = 1;
        submit.pWaitSemaphoreInfos = &wait_info;
        submit.commandBufferInfoCount = 1;
        submit.pCommandBufferInfos = &command_info;
        submit.signalSemaphoreInfoCount = 1;
        submit.pSignalSemaphoreInfos = &signal_info;

        VKB_CHECK(vkQueueSubmit2(device_.graphics_queue(), 1, &submit, frame_fence));

        VkSwapchainKHR swapchain_handle = swapchain.handle();
        VkPresentInfoKHR present_info{};
        present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        present_info.waitSemaphoreCount = 1;
        present_info.pWaitSemaphores = &render_finished_[image_index];
        present_info.swapchainCount = 1;
        present_info.pSwapchains = &swapchain_handle;
        present_info.pImageIndices = &image_index;

        const VkResult present_result =
            device_.functions().queue_present(device_.present_queue(), &present_info);

        current_frame_ = (current_frame_ + 1) % kMaxFramesInFlight;

        if (present_result == VK_ERROR_OUT_OF_DATE_KHR || present_result == VK_SUBOPTIMAL_KHR) {
            return false;
        }
        if (present_result != VK_SUCCESS) {
            throw std::runtime_error(std::string("vkQueuePresentKHR failed: ") +
                                     utils::vk_result_string(present_result));
        }
        return true;
    }

} // namespace vulkan_backend::renderer
