#pragma once

#include <loom/Export.h>

#include <cassert>
#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

namespace loom {

struct LOOM_API Error {
    enum class Code : uint8_t {
        // Resource creation
        ShaderFileNotFound,
        ShaderCompileFailed,
        VulkanCreationFailed,
        PlatformInitFailed,
        // Mesh
        InvalidMeshLayout,
        InvalidMeshStride,
        InvalidMeshIndexRange,
        InvalidMeshEmptyAttributes,
        InvalidMeshBoundsMismatch,
        // Material
        InvalidMaterialMissingShader,
        InvalidMaterialDuplicateBinding,
        InvalidMaterialBinding,
        InvalidMaterialUniformSize,
        // Policy
        InvalidPolicyCombination,
        PolicyChangeMidFrame,
        InvalidLifetimeToken,
        CommandPoolInUse,
        InvalidAllocationRequest,
        // General
        OutOfMemory,
        NotImplemented,
        InvalidState,
        // Import
        MeshFileNotFound,
        MeshImportFailed,
        TextureFileNotFound,
        TextureImportFailed,
    };

    Code        code;
    std::string message;
};

template <typename T, typename E>
class Expected {
public:
    Expected(T value) : value_(std::move(value)) {}
    Expected(E error) : value_(std::move(error)) {}

    // Lets callers return a different (but convertible) error type such as an
    // import-specific error without an explicit conversion at every site.
    template <typename F>
        requires(!std::is_same_v<std::decay_t<F>, T> &&
                 !std::is_same_v<std::decay_t<F>, E> &&
                 std::is_constructible_v<E, F&&>)
    Expected(F&& error) : value_(E(std::forward<F>(error))) {}

    explicit operator bool() const noexcept {
        return std::holds_alternative<T>(value_);
    }

    T& operator*() {
        assert(*this);
        return std::get<T>(value_);
    }

    const T& operator*() const {
        assert(*this);
        return std::get<T>(value_);
    }

    T* operator->() {
        return &**this;
    }

    const T* operator->() const {
        return &**this;
    }

    E& error() {
        assert(!*this);
        return std::get<E>(value_);
    }

    const E& error() const {
        assert(!*this);
        return std::get<E>(value_);
    }

private:
    std::variant<T, E> value_;
};

template <typename E>
class Expected<void, E> {
public:
    Expected() noexcept = default;
    Expected(E error) : error_(std::move(error)), has_error_(true) {}

    explicit operator bool() const noexcept {
        return !has_error_;
    }

    E& error() {
        assert(has_error_);
        return error_;
    }

    const E& error() const {
        assert(has_error_);
        return error_;
    }

private:
    E    error_{};
    bool has_error_ = false;
};

}  // namespace loom
