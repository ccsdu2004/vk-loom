#pragma once

#include <loom/Error.h>
#include <loom/Material.h>

#include <loom_ext/Export.h>

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace loom {
class CommandBuffer;
class Renderer;
}

namespace loom::effex::particles {

struct Particle {
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    float     rotation = 0.0f;
    float     rotation_speed = 0.0f;
    float     scale = 1.0f;
    float     start_scale = 1.0f;
    glm::vec4 color{1.0f};
    glm::vec4 start_color{1.0f};
    float     elapsed_lifetime = 0.0f;
    float     total_lifetime = 1.0f;
    bool      active = true;
};

// Initializes a newly spawned particle (position, velocity, color, lifetime).
class LOOM_EFFEX_API ParticleInitializer {
public:
    virtual ~ParticleInitializer() = default;
    virtual void initialize(Particle& particle) = 0;
};

// Updates a live particle each frame (gravity, drag, color/scale changes...).
class LOOM_EFFEX_API ParticleAffector {
public:
    virtual ~ParticleAffector() = default;
    virtual void update(Particle& particle, float delta_seconds) = 0;
};

class LOOM_EFFEX_API ParticleSystem {
public:
    ParticleSystem() = default;

    void setRateOverTime(float particles_per_second);
    void setDuration(float seconds);
    void setBurstCount(uint32_t count);

    void addInitializer(std::shared_ptr<ParticleInitializer> initializer);
    void addAffector(std::shared_ptr<ParticleAffector> affector);

    void emitOnce(uint32_t count);
    void update(float delta_seconds);
    void clear();

    // Transform applied to particles after their initializers run. Useful for
    // placing one ParticleSystem at a scene transform without rewriting its
    // initializers.
    void setSpawnTransform(const glm::mat4& transform);
    const glm::mat4& spawnTransform() const noexcept;

    bool finished() const noexcept;
    const std::vector<Particle>& particles() const noexcept {
        return particles_;
    }

private:
    float rate_over_time_ = 0.0f;
    float emission_accumulator_ = 0.0f;
    float elapsed_ = 0.0f;
    float duration_ = 0.0f;
    uint32_t burst_count_ = 0;
    std::vector<std::shared_ptr<ParticleInitializer>> initializers_;
    std::vector<std::shared_ptr<ParticleAffector>> affectors_;
    std::vector<Particle> particles_;
    glm::mat4 spawn_transform_{1.0f};
};

enum class ParticleSortMode {
    None,
    BackToFront,
    FrontToBack,
};

enum class ParticleBillboardMode {
    ViewPlane,
    Spherical,
    Cylindrical,
};

struct ParticleRendererOptions {
    std::string shader_dir;
    std::string vertex_shader = "particle.vert.spv";
    std::string fragment_shader = "particle.frag.spv";
    uint32_t    max_particles = 4096;
    loom::BlendMode blend_mode = loom::BlendMode::Additive;
    bool depth_write = false;
    bool depth_test = true;
    ParticleSortMode sort_mode = ParticleSortMode::None;
    ParticleBillboardMode billboard_mode = ParticleBillboardMode::ViewPlane;
    // Optional sprite texture (binding 3). Invalid means an internal 1x1 white
    // texture is used.
    loom::TextureHandle texture;
    loom::SamplerDesc sampler = [] {
        loom::SamplerDesc desc;
        desc.min_filter = loom::FilterMode::Linear;
        desc.mag_filter = loom::FilterMode::Linear;
        desc.mipmap_mode = loom::MipmapMode::Nearest;
        desc.address_u = loom::AddressMode::ClampToEdge;
        desc.address_v = loom::AddressMode::ClampToEdge;
        desc.address_w = loom::AddressMode::ClampToEdge;
        return desc;
    }();
    // Soft particles need a scene depth texture (binding 4). When invalid, an
    // internal 1x1 depth placeholder is used and soft fading is disabled.
    loom::TextureHandle depth_texture;
    loom::SamplerDesc depth_sampler = [] {
        loom::SamplerDesc desc;
        desc.min_filter = loom::FilterMode::Nearest;
        desc.mag_filter = loom::FilterMode::Nearest;
        desc.mipmap_mode = loom::MipmapMode::Nearest;
        desc.address_u = loom::AddressMode::ClampToEdge;
        desc.address_v = loom::AddressMode::ClampToEdge;
        desc.address_w = loom::AddressMode::ClampToEdge;
        return desc;
    }();
    bool  soft_particles = false;
    float soft_distance = 0.15f;
};

struct ParticleRenderParams {
    glm::mat4 view_projection{1.0f};
    glm::vec3 camera_right{1.0f, 0.0f, 0.0f};
    glm::vec3 camera_up{0.0f, 1.0f, 0.0f};
    glm::vec3 camera_position{0.0f};
    float     near_plane = 0.1f;
    float     far_plane = 100.0f;
};

struct ParticleRenderStats {
    uint32_t particle_count = 0;
    uint32_t vertex_count = 0;
    uint32_t dropped_particles = 0;
};

// Owns the GPU billboard buffer + material for a particle system. The renderer
// builds camera-facing quads on the CPU and uploads them before draw().
class LOOM_EFFEX_API ParticleRenderer {
public:
    ParticleRenderer();
    ~ParticleRenderer();
    ParticleRenderer(ParticleRenderer&&) noexcept;
    ParticleRenderer& operator=(ParticleRenderer&&) noexcept;
    ParticleRenderer(const ParticleRenderer&) = delete;
    ParticleRenderer& operator=(const ParticleRenderer&) = delete;

    static loom::Expected<ParticleRenderer, loom::Error> create(
        loom::Renderer& renderer,
        const ParticleRendererOptions& options = {});

    loom::Expected<void, loom::Error> setTexture(
        loom::TextureHandle texture);
    loom::Expected<void, loom::Error> setDepthTexture(
        loom::TextureHandle depth_texture);

    loom::Expected<ParticleRenderStats, loom::Error> update(
        loom::Renderer& renderer,
        const ParticleSystem& particles,
        const ParticleRenderParams& params);

    void draw(loom::CommandBuffer& command_buffer) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// High-level pairing of a ParticleSystem and ParticleRenderer. Most callers
// can build a system once and drive it with update()/render()/draw().
class LOOM_EFFEX_API ParticleEffect {
public:
    ParticleEffect();
    ~ParticleEffect();
    ParticleEffect(ParticleEffect&&) noexcept;
    ParticleEffect& operator=(ParticleEffect&&) noexcept;
    ParticleEffect(const ParticleEffect&) = delete;
    ParticleEffect& operator=(const ParticleEffect&) = delete;

    static loom::Expected<ParticleEffect, loom::Error> create(
        loom::Renderer& renderer, ParticleSystem system,
        const ParticleRendererOptions& options = {});

    void update(float delta_seconds);

    loom::Expected<void, loom::Error> setTexture(
        loom::TextureHandle texture);
    loom::Expected<void, loom::Error> setDepthTexture(
        loom::TextureHandle depth_texture);

    loom::Expected<ParticleRenderStats, loom::Error> render(
        loom::Renderer& renderer, const ParticleRenderParams& params);

    void draw(loom::CommandBuffer& command_buffer) const;

    ParticleSystem& system() noexcept;
    const ParticleSystem& system() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Scene-level emitter facade: owns a ParticleSystem and applies a spawn
// transform before simulation/emission.
class LOOM_EFFEX_API ParticleEmitter {
public:
    ParticleEmitter();
    explicit ParticleEmitter(ParticleSystem system);

    void setSystem(ParticleSystem system);
    void setTransform(const glm::mat4& transform);
    void setPosition(const glm::vec3& position);
    void setEnabled(bool enabled) noexcept;
    bool enabled() const noexcept;

    void emit(uint32_t count);
    void update(float delta_seconds);

    bool finished() const noexcept;
    ParticleSystem& system() noexcept;
    const ParticleSystem& system() const noexcept;
    const std::vector<Particle>& particles() const noexcept;

private:
    ParticleSystem system_;
    glm::mat4 transform_{1.0f};
    bool enabled_ = true;
};

// Named collection of ParticleEffects for update/render/draw orchestration.
class LOOM_EFFEX_API ParticleEffectRegistry {
public:
    ParticleEffectRegistry();
    ~ParticleEffectRegistry();
    ParticleEffectRegistry(ParticleEffectRegistry&&) noexcept;
    ParticleEffectRegistry& operator=(ParticleEffectRegistry&&) noexcept;
    ParticleEffectRegistry(const ParticleEffectRegistry&) = delete;
    ParticleEffectRegistry& operator=(const ParticleEffectRegistry&) = delete;

    ParticleEffect& add(std::string name, ParticleEffect effect);
    ParticleEffect* find(std::string_view name) noexcept;
    const ParticleEffect* find(std::string_view name) const noexcept;
    bool remove(std::string_view name);
    void clear();
    std::size_t size() const noexcept;
    bool empty() const noexcept;

    void update(float delta_seconds);
    loom::Expected<ParticleRenderStats, loom::Error> render(
        loom::Renderer& renderer, const ParticleRenderParams& params);
    void draw(loom::CommandBuffer& command_buffer) const;

    template <typename Fn>
    void forEach(Fn&& fn) {
        for (auto& [name, effect] : effects_) {
            fn(name, effect);
        }
    }

    template <typename Fn>
    void forEach(Fn&& fn) const {
        for (const auto& [name, effect] : effects_) {
            fn(name, effect);
        }
    }

private:
    std::unordered_map<std::string, ParticleEffect> effects_;
};

struct GpuParticleRendererOptions {
    std::string shader_dir;
    std::string compute_shader = "update.comp.spv";
    std::string vertex_shader = "particle.vert.spv";
    std::string fragment_shader = "particle.frag.spv";
    uint32_t    max_particles = 4096;
    loom::BlendMode blend_mode = loom::BlendMode::Additive;
    bool depth_write = false;
};

// GPU-driven particle renderer: compute shader writes particle data + an
// indirect draw command, the graphics pass consumes them. The caller owns the
// graph buffers and supplies them through setParticleBuffers().
class LOOM_EFFEX_API GpuParticleRenderer {
public:
    GpuParticleRenderer();
    ~GpuParticleRenderer();
    GpuParticleRenderer(GpuParticleRenderer&&) noexcept;
    GpuParticleRenderer& operator=(GpuParticleRenderer&&) noexcept;
    GpuParticleRenderer(const GpuParticleRenderer&) = delete;
    GpuParticleRenderer& operator=(const GpuParticleRenderer&) = delete;

    static loom::Expected<GpuParticleRenderer, loom::Error> create(
        loom::Renderer& renderer,
        const GpuParticleRendererOptions& options = {});

    loom::Expected<void, loom::Error> setParticleBuffers(
        loom::BufferHandle particles, loom::BufferHandle indirect);

    loom::Expected<void, loom::Error> setSimulationParams(
        float time_seconds, uint32_t particle_count);

    loom::Expected<void, loom::Error> setCameraBasis(
        const glm::mat4& view_projection, const glm::vec3& camera_right,
        const glm::vec3& camera_up);

    void dispatch(loom::CommandBuffer& command_buffer) const;
    void draw(loom::CommandBuffer& command_buffer) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Fluent construction for the common emitter/affector combinations. Custom
// behavior can still be added through ParticleSystem::addInitializer() /
// addAffector().
class LOOM_EFFEX_API ParticleBuilder {
public:
    ParticleBuilder();
    ~ParticleBuilder();

    ParticleBuilder& setRateOverTime(float particles_per_second);
    ParticleBuilder& setDuration(float seconds);
    ParticleBuilder& setBurstCount(uint32_t count);

    ParticleBuilder& addPointPositionInitializer(const glm::vec3& position);
    ParticleBuilder& addBoxPositionInitializer(const glm::vec3& min,
                                               const glm::vec3& max);
    ParticleBuilder& addCirclePositionInitializer(const glm::vec3& center,
                                                  float radius);
    ParticleBuilder& addDiscPositionInitializer(const glm::vec3& center,
                                                const glm::vec3& normal,
                                                float radius);
    ParticleBuilder& addSpherePositionInitializer(const glm::vec3& center,
                                                  float radius);
    ParticleBuilder& addSphereSurfacePositionInitializer(
        const glm::vec3& center, float radius);
    ParticleBuilder& addConePositionInitializer(
        const glm::vec3& base_center, const glm::vec3& axis, float height,
        float base_radius);
    ParticleBuilder& addCylinderPositionInitializer(
        const glm::vec3& base_center, const glm::vec3& axis, float radius,
        float height);
    ParticleBuilder& addFixedLifetimeInitializer(float seconds);
    ParticleBuilder& addRandomRangeLifetimeInitializer(float min_seconds,
                                                       float max_seconds);
    ParticleBuilder& addFixedSpeedInitializer(const glm::vec3& velocity);
    ParticleBuilder& addConeSpeedInitializer(float speed,
                                             float start_angle_degrees,
                                             float end_angle_degrees);
    ParticleBuilder& addConeSpeedInitializer(
        const glm::vec3& direction, float speed, float start_angle_degrees,
        float end_angle_degrees);
    ParticleBuilder& addRandomColorInitializer();
    ParticleBuilder& addFixedColorInitializer(const glm::vec4& color);
    ParticleBuilder& addGradientColorInitializer(const glm::vec4& start,
                                                 const glm::vec4& end);

    ParticleBuilder& addGravityAffector(const glm::vec3& acceleration);
    ParticleBuilder& addForceAffector(const glm::vec3& acceleration);
    ParticleBuilder& addDragAffector(float linear_drag);
    ParticleBuilder& addAttractorAffector(const glm::vec3& target,
                                          float force, float radius);
    ParticleBuilder& addRepellerAffector(const glm::vec3& position,
                                         float force, float radius);
    ParticleBuilder& addVortexAffector(const glm::vec3& center, float strength,
                                       float radius, bool clockwise = true);
    ParticleBuilder& addVortexAffector(const glm::vec3& center,
                                       const glm::vec3& axis, float strength,
                                       float radius, bool clockwise = true);
    ParticleBuilder& addTurbulenceAffector(float strength, float frequency);
    ParticleBuilder& addPlaneCollisionAffector(const glm::vec3& point,
                                               const glm::vec3& normal,
                                               float restitution = 0.3f,
                                               float friction = 0.85f);
    ParticleBuilder& addGroundCollisionAffector(float height,
                                                float restitution = 0.3f,
                                                float friction = 0.85f);
    ParticleBuilder& addWrapAffector(const glm::vec3& min,
                                     const glm::vec3& max);
    ParticleBuilder& addAlphaAffector(float fade_per_second);
    ParticleBuilder& addScaleAffector(float scale_per_second);
    ParticleBuilder& addTorqueAffector(float angular_acceleration);

    ParticleSystem build();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::effex::particles
