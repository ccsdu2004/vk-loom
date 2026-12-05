#pragma once

#include <loom/Export.h>

#include <loom/ResourceDesc.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <functional>
#include <memory>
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

// Typed buffer view resource. State is hidden behind pimpl so no STL members
// sit at the ABI boundary (see doc/17-LOOM-ABI-POLICY.md §9).
class LOOM_API BufferView {
public:
    BufferView();

    explicit BufferView(std::string name);

    ~BufferView();

    BufferView(const BufferView&) = delete;
    BufferView& operator=(const BufferView&) = delete;

    const std::string& name() const noexcept;

    TexelBufferType type() const noexcept;
    void setType(TexelBufferType type) noexcept;

    TextureFormat format() const noexcept;
    void setFormat(TextureFormat format) noexcept;

    void* nativeHandle() const noexcept;
    void setNativeHandle(void* native) noexcept;

    void setDestroy(std::function<void()> destroy);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
