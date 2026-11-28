#pragma once

#include <loom/Export.h>

#include <loom/ResourceDesc.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace loom {

enum class TexelBufferType : uint8_t {
    Uniform,
    Storage,
};

struct LOOM_API BufferViewDesc {
    BufferHandle    buffer;
    TextureFormat   format = TextureFormat::RGBA8_UNORM;
    TexelBufferType type = TexelBufferType::Uniform;
};

class LOOM_API BufferView {
public:
    BufferView() = default;

    explicit BufferView(std::string name) : name_(std::move(name)) {}

    ~BufferView() {
        if (destroy_) {
            destroy_();
        }
    }

    BufferView(const BufferView&) = delete;
    BufferView& operator=(const BufferView&) = delete;

    const std::string& name() const noexcept { return name_; }

    TexelBufferType type() const noexcept { return type_; }
    void setType(TexelBufferType type) noexcept { type_ = type; }

    TextureFormat format() const noexcept { return format_; }
    void setFormat(TextureFormat format) noexcept { format_ = format; }

    void* nativeHandle() const noexcept { return native_; }
    void setNativeHandle(void* native) noexcept { native_ = native; }

    void setDestroy(std::function<void()> destroy) {
        destroy_ = std::move(destroy);
    }

private:
    std::string           name_;
    TexelBufferType       type_ = TexelBufferType::Uniform;
    TextureFormat         format_ = TextureFormat::RGBA8_UNORM;
    void*                 native_ = nullptr;
    std::function<void()> destroy_;
};

}  // namespace loom
