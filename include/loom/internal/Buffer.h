#pragma once

#include <cstdint>
#include <string>
#include <utility>

namespace loom {

class Buffer {
public:
    Buffer() = default;

    explicit Buffer(std::string name, void* native = nullptr)
        : name_(std::move(name)), native_(native) {}

    const std::string& name() const noexcept { return name_; }
    void* nativeHandle() const noexcept { return native_; }
    void* nativeMemory() const noexcept { return memory_; }
    void* mappedData() const noexcept { return mapped_; }
    uint64_t sizeBytes() const noexcept { return size_; }

    void setNativeHandle(void* native) noexcept { native_ = native; }
    void setNativeMemory(void* memory) noexcept { memory_ = memory; }
    void setMappedData(void* mapped) noexcept { mapped_ = mapped; }
    void setSizeBytes(uint64_t size) noexcept { size_ = size; }

private:
    std::string name_;
    void*       native_ = nullptr;
    void*       memory_ = nullptr;
    void*       mapped_ = nullptr;
    uint64_t    size_ = 0;
};

}  // namespace loom
