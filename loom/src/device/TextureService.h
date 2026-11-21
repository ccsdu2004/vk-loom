#pragma once

#include <loom/Error.h>
#include <loom/ResourceDesc.h>
#include <loom/ResourceHandle.h>

#include <glm/glm.hpp>

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace loom {

class ResourceManager;

namespace detail {

class VulkanContext;

// Owns texture upload, copy, transfer and readback operations. Renderer keeps
// the public facade; this service owns the Vulkan-facing implementation.
class TextureService {
public:
    TextureService(std::shared_ptr<VulkanContext> context,
                   std::shared_ptr<ResourceManager> resource_manager);

    Expected<TextureOwner, Error> createTexture(
        const TextureDesc& desc, std::span<const std::byte> pixels);
    Expected<TextureOwner, Error> createTextureAsync(
        const TextureDesc& desc, std::span<const std::byte> pixels,
        uint64_t& token, void* signal_semaphore = nullptr);
    Expected<TextureOwner, Error> copyTexture(TextureHandle source);
    Expected<void, Error> blitTexture(TextureHandle source,
                                      TextureHandle destination);
    Expected<void, Error> clearTexture(TextureHandle texture, glm::vec4 color);
    Expected<std::vector<std::byte>, Error> readTexture(
        TextureHandle texture);
    Expected<void, Error> saveTexture(TextureHandle texture,
                                      const std::string& path);

private:
    std::shared_ptr<VulkanContext>   context_;
    std::shared_ptr<ResourceManager> resource_manager_;
};

}  // namespace detail
}  // namespace loom
