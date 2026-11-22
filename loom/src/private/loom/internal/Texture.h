#pragma once

#include <loom/ResourceDesc.h>

#include <functional>
#include <string>
#include <utility>

namespace loom {

class Texture {
public:
    Texture() = default;

    explicit Texture(std::string name) : name_(std::move(name)) {}

    ~Texture() {
        if (destroy_) {
            destroy_();
        }
    }

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    const std::string& name() const noexcept { return name_; }

    void* nativeView() const noexcept { return native_view_; }
    void setNativeView(void* view) noexcept { native_view_ = view; }

    void* nativeImage() const noexcept { return native_image_; }
    void setNativeImage(void* image) noexcept { native_image_ = image; }

    const TextureDesc& desc() const noexcept { return desc_; }
    void setDesc(const TextureDesc& desc) noexcept { desc_ = desc; }

    // Current VkImageLayout, stored as uint32_t so this header does not need
    // Vulkan types. 0 is VK_IMAGE_LAYOUT_UNDEFINED.
    uint32_t imageLayout() const noexcept { return image_layout_; }
    void setImageLayout(uint32_t layout) noexcept { image_layout_ = layout; }

    void setDestroy(std::function<void()> destroy) {
        destroy_ = std::move(destroy);
    }

private:
    std::string           name_;
    void*                 native_view_ = nullptr;
    void*                 native_image_ = nullptr;
    uint32_t              image_layout_ = 0;
    TextureDesc           desc_{};
    std::function<void()> destroy_;
};

}  // namespace loom
