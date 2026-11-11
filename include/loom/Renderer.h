#pragma once

#include <loom/Error.h>
#include <loom/FrameContext.h>
#include <loom/Material.h>
#include <loom/MeshData.h>
#include <loom/Predef.h>
#include <loom/Profile.h>
#include <loom/RenderGraph.h>
#include <loom/RenderItem.h>
#include <loom/ResourceHandle.h>

#include <glm/glm.hpp>

#include <memory>
#include <span>

namespace loom {

class Window;
class Renderer;

namespace detail {
class GpuDrivenBackend;
std::shared_ptr<GpuDrivenBackend> rendererGpuDrivenBackend(Renderer& renderer);
void rendererWaitIdle(Renderer& renderer);
std::size_t rendererPolicyAllocationCount(Renderer& renderer);
bool rendererGpuAllocatorActive(Renderer& renderer);
}  // namespace detail

class Renderer {
public:
    static Expected<Renderer, Error> create(Window& window, Profile profile);

    ~Renderer();

    Renderer(Renderer&&) noexcept;
    Renderer& operator=(Renderer&&) noexcept;

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    Expected<MeshOwner, Error>     createMesh(MeshData mesh_data);
    Expected<MaterialOwner, Error> createMaterial(MaterialDesc desc);

    // Uploads an RGBA texture from CPU pixels. Only mip_levels == 1 and
    // array_layers == 1 are supported for now.
    Expected<TextureOwner, Error> createTexture(
        const TextureDesc& desc, std::span<const std::byte> pixels);

    void setCamera(Camera* camera) noexcept;

    void draw(MeshHandle mesh, MaterialHandle material);
    void draw(MeshHandle mesh, MaterialHandle material,
              const glm::mat4& world_transform);

    void submit(std::span<const RenderItem> items);

    RenderGraph& graph() noexcept;

    Expected<void, Error> setSyncPolicy(std::unique_ptr<SyncPolicy> policy);
    Expected<void, Error> setSubmitPolicy(std::unique_ptr<SubmitPolicy> policy);
    Expected<void, Error> setBackendPolicy(std::unique_ptr<BackendPolicy> policy);
    Expected<void, Error> setAllocatorPolicy(
        std::unique_ptr<AllocatorPolicy> policy);
    Expected<void, Error> setCullPolicy(std::unique_ptr<CullPolicy> policy);
    Expected<void, Error> setCommandPoolPolicy(
        std::unique_ptr<CommandPoolPolicy> policy);
    Expected<void, Error> setPresentPolicy(
        std::unique_ptr<PresentPolicy> policy);

    FrameContext beginFrame();
    void         endFrame();

    // Last successfully measured GPU frame time (seconds), or 0 when the
    // device does not support timestamps or no frame has completed.
    float gpuFrameTimeSeconds() const noexcept;

private:
    struct Impl;

    explicit Renderer(std::unique_ptr<Impl> impl) noexcept;

    friend std::shared_ptr<detail::GpuDrivenBackend>
    detail::rendererGpuDrivenBackend(Renderer& renderer);
    friend void detail::rendererWaitIdle(Renderer& renderer);
    friend std::size_t detail::rendererPolicyAllocationCount(Renderer& renderer);
    friend bool detail::rendererGpuAllocatorActive(Renderer& renderer);

    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
