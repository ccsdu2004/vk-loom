#include "TextureService.h"

#include "VulkanContext.h"
#include "VulkanConversions.h"

#include <loom/internal/ResourceManager.h>
#include <loom/internal/Texture.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

namespace loom::detail {
namespace {

VkAccessFlags accessForLayout(VkImageLayout layout) noexcept {
    switch (layout) {
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            return VK_ACCESS_SHADER_READ_BIT;
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            return VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
            return VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                   VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
            return VK_ACCESS_TRANSFER_READ_BIT;
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            return VK_ACCESS_TRANSFER_WRITE_BIT;
        case VK_IMAGE_LAYOUT_GENERAL:
            return VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        default:
            return 0;
    }
}

VkPipelineStageFlags stageForLayout(VkImageLayout layout) noexcept {
    switch (layout) {
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            return VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
            return VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                   VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            return VK_PIPELINE_STAGE_TRANSFER_BIT;
        case VK_IMAGE_LAYOUT_GENERAL:
            return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        default:
            return VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    }
}

VkImageLayout trackedLayout(const Texture& texture) noexcept {
    return static_cast<VkImageLayout>(texture.imageLayout());
}

TextureOwner adoptTexture(const std::shared_ptr<VulkanContext>& context,
                          const std::shared_ptr<ResourceManager>& manager,
                          std::unique_ptr<Texture> texture,
                          ImageAllocation allocation,
                          VkImageView view, uint64_t async_token = 0) {
    texture->setNativeView(reinterpret_cast<void*>(view));
    texture->setNativeImage(reinterpret_cast<void*>(allocation.image));
    texture->setImageLayout(
        static_cast<uint32_t>(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));

    std::weak_ptr<VulkanContext> weak_context = context;
    texture->setDestroy(
        [weak_context, allocation, view, async_token]() mutable {
            if (auto locked = weak_context.lock()) {
                if (async_token != 0) {
                    (void)locked->waitAsync(async_token);
                }
                vkDestroyImageView(locked->device(), view, nullptr);
                locked->destroyImage(allocation);
            }
        });
    return manager->adopt(texture.release());
}

}  // namespace

TextureService::TextureService(
    std::shared_ptr<VulkanContext> context,
    std::shared_ptr<ResourceManager> resource_manager)
    : context_(std::move(context)),
      resource_manager_(std::move(resource_manager)) {}

Expected<TextureOwner, Error> TextureService::createTexture(
    const TextureDesc& desc, std::span<const std::byte> pixels) {
    if (desc.width == 0 || desc.height == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::createTexture: invalid texture extent"};
    }

    TextureDesc resolved = desc;
    resolved.mip_levels = std::max(1u, desc.mip_levels);
    resolved.array_layers = std::max(1u, desc.array_layers);

    const uint64_t expected_bytes =
        static_cast<uint64_t>(resolved.width) * resolved.height *
        detail::textureFormatBytes(resolved.format) * resolved.array_layers;
    if (pixels.size() != expected_bytes) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::createTexture: pixel data size does not match "
                     "the texture descriptor"};
    }

    const VkFormat format = detail::toVulkanFormat(resolved.format);
    // Transfer source is needed for mip generation, blits, copies and
    // readbacks; transfer destination covers uploads and clears.
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT |
                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                              VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (resolved.storage_image) {
        usage |= VK_IMAGE_USAGE_STORAGE_BIT;
    }
    auto image = context_->createImage(
        resolved.width, resolved.height, 1, resolved.mip_levels,
        resolved.array_layers, format, usage);
    if (!image) {
        return image.error();
    }

    auto uploaded = context_->uploadImage(
        *image, resolved.width, resolved.height, pixels,
        resolved.array_layers, resolved.mip_levels);
    if (!uploaded) {
        context_->destroyImage(*image);
        return uploaded.error();
    }

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = image->image;
    view_info.viewType = resolved.array_layers > 1
                             ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                             : VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = format;
    view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view_info.subresourceRange.levelCount = resolved.mip_levels;
    view_info.subresourceRange.layerCount = resolved.array_layers;

    VkImageView view = VK_NULL_HANDLE;
    if (vkCreateImageView(context_->device(), &view_info, nullptr, &view) !=
        VK_SUCCESS) {
        context_->destroyImage(*image);
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createTexture: vkCreateImageView failed"};
    }

    auto texture = std::make_unique<Texture>("uploaded_texture");
    texture->setDesc(resolved);
    return adoptTexture(context_, resource_manager_, std::move(texture),
                        *image, view);
}

Expected<TextureOwner, Error> TextureService::createTextureAsync(
    const TextureDesc& desc, std::span<const std::byte> pixels,
    uint64_t& token, void* signal_semaphore) {
    token = 0;
    if (desc.width == 0 || desc.height == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::uploadTextureAsync: invalid texture extent"};
    }

    TextureDesc resolved = desc;
    resolved.mip_levels = std::max(1u, desc.mip_levels);
    resolved.array_layers = std::max(1u, desc.array_layers);

    const uint64_t expected_bytes =
        static_cast<uint64_t>(resolved.width) * resolved.height *
        detail::textureFormatBytes(resolved.format) * resolved.array_layers;
    if (pixels.size() != expected_bytes) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::uploadTextureAsync: pixel data size does not "
                     "match the texture descriptor"};
    }

    const VkFormat format = detail::toVulkanFormat(resolved.format);
    VkImageUsageFlags usage =
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
        VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (resolved.storage_image) {
        usage |= VK_IMAGE_USAGE_STORAGE_BIT;
    }
    std::array<uint32_t, 2> families{
        context_->graphicsQueueFamily(), context_->transferQueueFamily()};
    std::span<const uint32_t> sharing(families);
    if (families[0] == families[1]) {
        sharing = std::span<const uint32_t>(families.data(), 1);
    }
    auto image = context_->createImage(
        resolved.width, resolved.height, 1, resolved.mip_levels,
        resolved.array_layers, format, usage, sharing);
    if (!image) {
        return image.error();
    }

    auto token_result = context_->uploadImageAsync(
        *image, resolved.width, resolved.height, pixels,
        resolved.array_layers, resolved.mip_levels,
        reinterpret_cast<VkSemaphore>(signal_semaphore));
    if (!token_result) {
        context_->destroyImage(*image);
        return token_result.error();
    }

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = image->image;
    view_info.viewType = resolved.array_layers > 1
                             ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                             : VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = format;
    view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view_info.subresourceRange.levelCount = resolved.mip_levels;
    view_info.subresourceRange.layerCount = resolved.array_layers;

    VkImageView view = VK_NULL_HANDLE;
    if (vkCreateImageView(context_->device(), &view_info, nullptr, &view) !=
        VK_SUCCESS) {
        (void)context_->waitAsync(*token_result);
        context_->destroyImage(*image);
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::uploadTextureAsync: vkCreateImageView failed"};
    }

    auto texture = std::make_unique<Texture>("uploaded_texture_async");
    texture->setDesc(resolved);
    token = *token_result;
    return adoptTexture(context_, resource_manager_, std::move(texture),
                        *image, view, *token_result);
}

Expected<TextureOwner, Error> TextureService::copyTexture(
    TextureHandle source) {
    if (!source || source.get()->nativeImage() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::copyTexture: source texture is empty"};
    }

    const TextureDesc desc = source.get()->desc();
    const VkFormat format = detail::toVulkanFormat(desc.format);
    auto image = context_->createImage(
        desc.width, desc.height, 1, desc.mip_levels, desc.array_layers, format,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    if (!image) {
        return image.error();
    }

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = image->image;
    view_info.viewType = desc.array_layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                                               : VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = format;
    view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view_info.subresourceRange.levelCount = desc.mip_levels;
    view_info.subresourceRange.layerCount = desc.array_layers;

    VkImageView view = VK_NULL_HANDLE;
    if (vkCreateImageView(context_->device(), &view_info, nullptr, &view) !=
        VK_SUCCESS) {
        context_->destroyImage(*image);
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::copyTexture: vkCreateImageView failed"};
    }

    auto texture = std::make_unique<Texture>("copied_texture");
    texture->setDesc(desc);
    TextureOwner owner = adoptTexture(context_, resource_manager_,
                                      std::move(texture), *image, view);
    // The image has never been written; let the blit transition it from
    // UNDEFINED and leave it in SHADER_READ_ONLY_OPTIMAL afterwards.
    owner.get()->setImageLayout(
        static_cast<uint32_t>(VK_IMAGE_LAYOUT_UNDEFINED));
    auto copied = blitTexture(source, owner);
    if (!copied) {
        return copied.error();
    }
    return owner;
}

Expected<void, Error> TextureService::blitTexture(TextureHandle source,
                                                  TextureHandle destination) {
    if (!source || !destination ||
        source.get()->nativeImage() == nullptr ||
        destination.get()->nativeImage() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::blitTexture: texture is empty"};
    }

    const TextureDesc& src_desc = source.get()->desc();
    const TextureDesc& dst_desc = destination.get()->desc();
    if (src_desc.format != dst_desc.format ||
        src_desc.width != dst_desc.width ||
        src_desc.height != dst_desc.height ||
        src_desc.array_layers != dst_desc.array_layers ||
        src_desc.mip_levels != dst_desc.mip_levels) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::blitTexture: source and destination texture "
                     "descriptors do not match"};
    }

    const VkImage src_image =
        reinterpret_cast<VkImage>(source.get()->nativeImage());
    const VkImage dst_image =
        reinterpret_cast<VkImage>(destination.get()->nativeImage());
    const VkImageLayout src_layout = trackedLayout(*source.get());
    const VkImageLayout dst_layout = trackedLayout(*destination.get());
    const VkImageLayout src_restore =
        src_layout == VK_IMAGE_LAYOUT_UNDEFINED
            ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            : src_layout;
    const VkImageLayout dst_restore =
        dst_layout == VK_IMAGE_LAYOUT_UNDEFINED
            ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            : dst_layout;
    auto result = context_->immediateSubmit([&](VkCommandBuffer command_buffer) {
        VkImageMemoryBarrier barriers[2]{};
        for (VkImageMemoryBarrier& barrier : barriers) {
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            barrier.subresourceRange.baseMipLevel = 0;
            barrier.subresourceRange.levelCount = src_desc.mip_levels;
            barrier.subresourceRange.baseArrayLayer = 0;
            barrier.subresourceRange.layerCount = src_desc.array_layers;
        }
        barriers[0].image = src_image;
        barriers[0].oldLayout = src_layout;
        barriers[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barriers[0].srcAccessMask = accessForLayout(src_layout);
        barriers[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barriers[1].image = dst_image;
        barriers[1].oldLayout = dst_layout;
        barriers[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barriers[1].srcAccessMask = accessForLayout(dst_layout);
        barriers[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(
            command_buffer,
            stageForLayout(src_layout) | stageForLayout(dst_layout),
            VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2,
            barriers);

        VkImageBlit blit{};
        blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.srcSubresource.mipLevel = 0;
        blit.srcSubresource.baseArrayLayer = 0;
        blit.srcSubresource.layerCount = src_desc.array_layers;
        blit.srcOffsets[1] = {static_cast<int32_t>(src_desc.width),
                              static_cast<int32_t>(src_desc.height), 1};
        blit.dstSubresource = blit.srcSubresource;
        blit.dstOffsets[1] = blit.srcOffsets[1];
        vkCmdBlitImage(command_buffer, src_image,
                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst_image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                       VK_FILTER_NEAREST);

        barriers[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barriers[0].newLayout = src_restore;
        barriers[0].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barriers[0].dstAccessMask = accessForLayout(src_restore);
        barriers[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barriers[1].newLayout = dst_restore;
        barriers[1].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barriers[1].dstAccessMask = accessForLayout(dst_restore);
        vkCmdPipelineBarrier(
            command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
            stageForLayout(src_restore) | stageForLayout(dst_restore), 0, 0,
            nullptr, 0, nullptr, 2, barriers);
    });
    if (result) {
        source.get()->setImageLayout(static_cast<uint32_t>(src_restore));
        destination.get()->setImageLayout(
            static_cast<uint32_t>(dst_restore));
    }
    return result;
}

Expected<void, Error> TextureService::clearTexture(TextureHandle texture,
                                                   glm::vec4 color) {
    if (!texture || texture.get()->nativeImage() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::clearTexture: texture is empty"};
    }

    const TextureDesc& desc = texture.get()->desc();
    const VkImage image =
        reinterpret_cast<VkImage>(texture.get()->nativeImage());
    const VkImageLayout old_layout = trackedLayout(*texture.get());
    const VkImageLayout restore_layout =
        old_layout == VK_IMAGE_LAYOUT_UNDEFINED
            ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            : old_layout;
    auto result =
        context_->immediateSubmit([&](VkCommandBuffer command_buffer) {
            VkImageMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image;
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            barrier.subresourceRange.baseMipLevel = 0;
            barrier.subresourceRange.levelCount = desc.mip_levels;
            barrier.subresourceRange.baseArrayLayer = 0;
            barrier.subresourceRange.layerCount = desc.array_layers;
            barrier.oldLayout = old_layout;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.srcAccessMask = accessForLayout(old_layout);
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(
                command_buffer, stageForLayout(old_layout),
                VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                &barrier);

            VkClearColorValue clear{};
            clear.float32[0] = color.r;
            clear.float32[1] = color.g;
            clear.float32[2] = color.b;
            clear.float32[3] = color.a;
            const VkImageSubresourceRange range = barrier.subresourceRange;
            vkCmdClearColorImage(command_buffer, image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear,
                                 1, &range);

            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout = restore_layout;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = accessForLayout(restore_layout);
            vkCmdPipelineBarrier(
                command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                stageForLayout(restore_layout), 0, 0, nullptr, 0, nullptr, 1,
                &barrier);
        });
    if (result) {
        texture.get()->setImageLayout(
            static_cast<uint32_t>(restore_layout));
    }
    return result;
}

Expected<std::vector<std::byte>, Error> TextureService::readTexture(
    TextureHandle texture) {
    if (!texture || texture.get()->nativeImage() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::readTexture: texture is empty"};
    }

    const TextureDesc& desc = texture.get()->desc();
    const uint64_t layer_bytes =
        static_cast<uint64_t>(desc.width) * desc.height *
        detail::textureFormatBytes(desc.format);
    const uint64_t total_bytes = layer_bytes * desc.array_layers;
    auto staging = context_->createMappedBuffer(
        total_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    if (!staging) {
        return staging.error();
    }

    const VkImage image =
        reinterpret_cast<VkImage>(texture.get()->nativeImage());
    const VkImageLayout old_layout = trackedLayout(*texture.get());
    const VkImageLayout restore_layout =
        old_layout == VK_IMAGE_LAYOUT_UNDEFINED
            ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            : old_layout;
    auto submitted =
        context_->immediateSubmit([&](VkCommandBuffer command_buffer) {
            VkImageMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image;
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            barrier.subresourceRange.baseMipLevel = 0;
            barrier.subresourceRange.levelCount = 1;
            barrier.subresourceRange.baseArrayLayer = 0;
            barrier.subresourceRange.layerCount = desc.array_layers;
            barrier.oldLayout = old_layout;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.srcAccessMask = accessForLayout(old_layout);
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(
                command_buffer, stageForLayout(old_layout),
                VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                &barrier);

            std::vector<VkBufferImageCopy> regions;
            regions.reserve(desc.array_layers);
            for (uint32_t layer = 0; layer < desc.array_layers; ++layer) {
                VkBufferImageCopy region{};
                region.bufferOffset = layer * layer_bytes;
                region.imageSubresource.aspectMask =
                    VK_IMAGE_ASPECT_COLOR_BIT;
                region.imageSubresource.mipLevel = 0;
                region.imageSubresource.baseArrayLayer = layer;
                region.imageSubresource.layerCount = 1;
                region.imageExtent = {desc.width, desc.height, 1};
                regions.push_back(region);
            }
            vkCmdCopyImageToBuffer(
                command_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                staging->buffer, static_cast<uint32_t>(regions.size()),
                regions.data());

            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.newLayout = restore_layout;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            barrier.dstAccessMask = accessForLayout(restore_layout);
            vkCmdPipelineBarrier(
                command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                stageForLayout(restore_layout), 0, 0, nullptr, 0, nullptr, 1,
                &barrier);
        });

    std::vector<std::byte> pixels;
    if (submitted) {
        pixels.resize(static_cast<size_t>(total_bytes));
        std::memcpy(pixels.data(), staging->mapped,
                    static_cast<size_t>(total_bytes));
        texture.get()->setImageLayout(
            static_cast<uint32_t>(restore_layout));
    }
    context_->destroyBuffer(*staging);
    if (!submitted) {
        return submitted.error();
    }
    return pixels;
}

Expected<void, Error> TextureService::saveTexture(TextureHandle texture,
                                                  const std::string& path) {
    if (!texture) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::saveTexture: texture is empty"};
    }
    const TextureDesc& desc = texture.get()->desc();
    if (desc.format != TextureFormat::RGBA8_UNORM &&
        desc.format != TextureFormat::RGBA8_SRGB) {
        return Error{Error::Code::NotImplemented,
                     "Renderer::saveTexture: only RGBA8 textures can be saved"};
    }

    auto pixels = readTexture(texture);
    if (!pixels) {
        return pixels.error();
    }

    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::saveTexture: cannot open '" + path + "'"};
    }

    std::fprintf(file, "P6\n%u %u\n255\n", desc.width, desc.height);
    for (uint32_t layer = 0; layer < desc.array_layers; ++layer) {
        const uint64_t offset =
            static_cast<uint64_t>(layer) * desc.width * desc.height * 4;
        for (uint64_t pixel = 0;
             pixel < static_cast<uint64_t>(desc.width) * desc.height;
             ++pixel) {
            const std::byte* texel = pixels->data() + offset + pixel * 4;
            const std::byte rgb[3] = {texel[0], texel[1], texel[2]};
            std::fwrite(rgb, 1, 3, file);
        }
    }
    std::fclose(file);
    return {};
}

}  // namespace loom::detail
