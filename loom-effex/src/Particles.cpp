#include <loom_ext/effex/Particles.h>

#include <loom/CommandBuffer.h>
#include <loom/Renderer.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <cmath>
#include <functional>
#include <memory>
#include <random>
#include <utility>

namespace loom::effex::particles {
namespace {

using Rng = std::mt19937;

float uniform(Rng& rng, float min, float max) {
    if (max < min) {
        std::swap(min, max);
    }
    return std::uniform_real_distribution<float>(min, max)(rng);
}

class CallbackInitializer final : public ParticleInitializer {
public:
    explicit CallbackInitializer(std::function<void(Particle&)> callback)
        : callback_(std::move(callback)) {}

    void initialize(Particle& particle) override { callback_(particle); }

private:
    std::function<void(Particle&)> callback_;
};

class CallbackAffector final : public ParticleAffector {
public:
    explicit CallbackAffector(
        std::function<void(Particle&, float)> callback)
        : callback_(std::move(callback)) {}

    void update(Particle& particle, float delta_seconds) override {
        callback_(particle, delta_seconds);
    }

private:
    std::function<void(Particle&, float)> callback_;
};

}  // namespace

struct ParticleBuilder::Impl {
    float rate_over_time = 0.0f;
    float duration = 0.0f;
    uint32_t burst_count = 0;
    std::shared_ptr<Rng> rng = std::make_shared<Rng>(std::random_device{}());
    std::vector<std::shared_ptr<ParticleInitializer>> initializers;
    std::vector<std::shared_ptr<ParticleAffector>> affectors;
};

ParticleBuilder::ParticleBuilder() : impl_(std::make_unique<Impl>()) {}
ParticleBuilder::~ParticleBuilder() = default;

void ParticleSystem::setRateOverTime(float particles_per_second) {
    rate_over_time_ = std::max(0.0f, particles_per_second);
}

void ParticleSystem::setDuration(float seconds) {
    duration_ = std::max(0.0f, seconds);
}

void ParticleSystem::setBurstCount(uint32_t count) {
    burst_count_ = count;
}

void ParticleSystem::addInitializer(
    std::shared_ptr<ParticleInitializer> initializer) {
    if (initializer) {
        initializers_.push_back(std::move(initializer));
    }
}

void ParticleSystem::addAffector(std::shared_ptr<ParticleAffector> affector) {
    if (affector) {
        affectors_.push_back(std::move(affector));
    }
}

void ParticleSystem::emitOnce(uint32_t count) {
    particles_.reserve(particles_.size() + count);
    for (uint32_t index = 0; index < count; ++index) {
        Particle particle;
        for (const auto& initializer : initializers_) {
            initializer->initialize(particle);
        }
        particle.start_color = particle.color;
        particle.start_scale = particle.scale;
        particle.active = true;
        particles_.push_back(particle);
    }
}

void ParticleSystem::update(float delta_seconds) {
    if (delta_seconds <= 0.0f) {
        return;
    }
    elapsed_ += delta_seconds;

    emission_accumulator_ += rate_over_time_ * delta_seconds;
    const uint32_t emitted =
        static_cast<uint32_t>(std::max(0.0f, emission_accumulator_));
    emission_accumulator_ -= static_cast<float>(emitted);
    if (emitted > 0) {
        emitOnce(emitted);
    }

    for (Particle& particle : particles_) {
        particle.position += particle.velocity * delta_seconds;
        particle.rotation += particle.rotation_speed * delta_seconds;
        for (const auto& affector : affectors_) {
            affector->update(particle, delta_seconds);
        }
        particle.elapsed_lifetime += delta_seconds;
        particle.active = particle.elapsed_lifetime <= particle.total_lifetime;
    }

    particles_.erase(
        std::remove_if(particles_.begin(), particles_.end(),
                       [](const Particle& particle) {
                           return !particle.active;
                       }),
        particles_.end());
}

void ParticleSystem::clear() {
    particles_.clear();
    emission_accumulator_ = 0.0f;
    elapsed_ = 0.0f;
}

bool ParticleSystem::finished() const noexcept {
    if (duration_ > 0.0f) {
        return elapsed_ >= duration_;
    }
    return rate_over_time_ == 0.0f && particles_.empty();
}

ParticleSystem ParticleBuilder::build() {
    ParticleSystem system;
    system.setRateOverTime(impl_->rate_over_time);
    system.setDuration(impl_->duration);
    system.setBurstCount(impl_->burst_count);
    for (const auto& initializer : impl_->initializers) {
        system.addInitializer(initializer);
    }
    for (const auto& affector : impl_->affectors) {
        system.addAffector(affector);
    }
    return system;
}

ParticleBuilder& ParticleBuilder::setRateOverTime(float particles_per_second) {
    impl_->rate_over_time = std::max(0.0f, particles_per_second);
    return *this;
}

ParticleBuilder& ParticleBuilder::setDuration(float seconds) {
    impl_->duration = std::max(0.0f, seconds);
    return *this;
}

ParticleBuilder& ParticleBuilder::setBurstCount(uint32_t count) {
    impl_->burst_count = count;
    return *this;
}

ParticleBuilder& ParticleBuilder::addPointPositionInitializer(
    const glm::vec3& position) {
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [position](Particle& particle) { particle.position = position; }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addBoxPositionInitializer(
    const glm::vec3& min, const glm::vec3& max) {
    auto rng = impl_->rng;
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [rng, min, max](Particle& particle) {
            particle.position = glm::vec3(uniform(*rng, min.x, max.x),
                                          uniform(*rng, min.y, max.y),
                                          uniform(*rng, min.z, max.z));
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addCirclePositionInitializer(
    const glm::vec3& center, float radius) {
    auto rng = impl_->rng;
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [rng, center, radius](Particle& particle) {
            const float angle = uniform(*rng, 0.0f, 6.28318530718f);
            const float distance = std::sqrt(uniform(*rng, 0.0f, 1.0f)) *
                                   std::max(0.0f, radius);
            particle.position = center + glm::vec3(
                                           std::cos(angle) * distance, 0.0f,
                                           std::sin(angle) * distance);
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addFixedLifetimeInitializer(float seconds) {
    const float lifetime = std::max(0.001f, seconds);
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [lifetime](Particle& particle) {
            particle.total_lifetime = lifetime;
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addRandomRangeLifetimeInitializer(
    float min_seconds, float max_seconds) {
    auto rng = impl_->rng;
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [rng, min_seconds, max_seconds](Particle& particle) {
            particle.total_lifetime = std::max(
                0.001f, uniform(*rng, min_seconds, max_seconds));
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addFixedSpeedInitializer(
    const glm::vec3& velocity) {
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [velocity](Particle& particle) { particle.velocity = velocity; }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addConeSpeedInitializer(
    float speed, float start_angle_degrees, float end_angle_degrees) {
    auto rng = impl_->rng;
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [rng, speed, start_angle_degrees, end_angle_degrees](
            Particle& particle) {
            const float theta = glm::radians(
                uniform(*rng, start_angle_degrees, end_angle_degrees));
            const float phi = uniform(*rng, 0.0f, 6.28318530718f);
            particle.velocity =
                glm::vec3(std::sin(theta) * std::cos(phi),
                          std::cos(theta),
                          std::sin(theta) * std::sin(phi)) *
                speed;
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addRandomColorInitializer() {
    auto rng = impl_->rng;
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [rng](Particle& particle) {
            particle.color = glm::vec4(uniform(*rng, 0.0f, 1.0f),
                                       uniform(*rng, 0.0f, 1.0f),
                                       uniform(*rng, 0.0f, 1.0f), 1.0f);
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addFixedColorInitializer(
    const glm::vec4& color) {
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [color](Particle& particle) { particle.color = color; }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addGradientColorInitializer(
    const glm::vec4& start, const glm::vec4& end) {
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [start, end](Particle& particle) {
            particle.start_color = start;
            particle.color = end;
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addGravityAffector(
    const glm::vec3& acceleration) {
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [acceleration](Particle& particle, float delta_seconds) {
            particle.velocity += acceleration * delta_seconds;
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addForceAffector(
    const glm::vec3& acceleration) {
    return addGravityAffector(acceleration);
}

ParticleBuilder& ParticleBuilder::addAttractorAffector(
    const glm::vec3& target, float force, float radius) {
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [target, force, radius](Particle& particle, float delta_seconds) {
            const glm::vec3 offset = target - particle.position;
            const float distance = glm::length(offset);
            if (distance > 0.0001f && distance <= radius) {
                particle.velocity +=
                    (offset / distance) * force * delta_seconds;
            }
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addRepellerAffector(
    const glm::vec3& position, float force, float radius) {
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [position, force, radius](Particle& particle, float delta_seconds) {
            const glm::vec3 offset = particle.position - position;
            const float distance = glm::length(offset);
            if (distance > 0.0001f && distance <= radius) {
                particle.velocity +=
                    (offset / distance) * force * delta_seconds;
            }
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addVortexAffector(
    const glm::vec3& center, float strength, float radius, bool clockwise) {
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [center, strength, radius, clockwise](Particle& particle,
                                              float delta_seconds) {
            const glm::vec3 offset = particle.position - center;
            const float distance = glm::length(glm::vec2(offset.x, offset.z));
            if (distance <= 0.0001f || distance > radius) {
                return;
            }
            const glm::vec3 tangent =
                clockwise ? glm::vec3(offset.z, 0.0f, -offset.x)
                          : glm::vec3(-offset.z, 0.0f, offset.x);
            particle.velocity +=
                glm::normalize(tangent) * strength * delta_seconds;
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addTurbulenceAffector(float strength,
                                                        float frequency) {
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [strength, frequency](Particle& particle, float delta_seconds) {
            const float t = particle.elapsed_lifetime * frequency;
            particle.velocity +=
                glm::vec3(std::sin(t * 1.7f + particle.position.y),
                          std::cos(t * 1.3f + particle.position.z),
                          std::sin(t * 1.1f + particle.position.x)) *
                strength * delta_seconds;
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addWrapAffector(const glm::vec3& min,
                                                  const glm::vec3& max) {
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [min, max](Particle& particle, float) {
            for (int axis = 0; axis < 3; ++axis) {
                const float span = max[axis] - min[axis];
                if (span <= 0.0f) {
                    continue;
                }
                while (particle.position[axis] < min[axis]) {
                    particle.position[axis] += span;
                }
                while (particle.position[axis] > max[axis]) {
                    particle.position[axis] -= span;
                }
            }
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addAlphaAffector(float fade_per_second) {
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [fade_per_second](Particle& particle, float delta_seconds) {
            particle.color.a = std::max(
                0.0f, particle.color.a - fade_per_second * delta_seconds);
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addScaleAffector(float scale_per_second) {
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [scale_per_second](Particle& particle, float delta_seconds) {
            particle.scale = std::max(
                0.0f, particle.scale + scale_per_second * delta_seconds);
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addTorqueAffector(
    float angular_acceleration) {
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [angular_acceleration](Particle& particle, float delta_seconds) {
            particle.rotation_speed += angular_acceleration * delta_seconds;
        }));
    return *this;
}

namespace {

struct ParticleVertex {
    glm::vec3 position;
    glm::vec2 uv;
    glm::vec4 color;
};

std::string shaderPath(const ParticleRendererOptions& options,
                       const std::string& shader) {
    if (options.shader_dir.empty()) {
        return shader;
    }
    const char last = options.shader_dir.back();
    if (last == '/' || last == '\\') {
        return options.shader_dir + shader;
    }
    return options.shader_dir + "/" + shader;
}

glm::vec3 safeNormalize(const glm::vec3& value,
                        const glm::vec3& fallback) {
    const float length = glm::length(value);
    return length > 0.0001f ? value / length : fallback;
}

void appendBillboard(std::vector<ParticleVertex>& vertices,
                     const Particle& particle, const glm::vec3& camera_right,
                     const glm::vec3& camera_up) {
    const float cosine = std::cos(particle.rotation);
    const float sine = std::sin(particle.rotation);
    const glm::vec3 right = camera_right * cosine + camera_up * sine;
    const glm::vec3 up = camera_up * cosine - camera_right * sine;
    const float half_size = std::max(0.0f, particle.scale) * 0.5f;
    const glm::vec3 center = particle.position;
    const glm::vec3 p0 = center - right * half_size - up * half_size;
    const glm::vec3 p1 = center + right * half_size - up * half_size;
    const glm::vec3 p2 = center + right * half_size + up * half_size;
    const glm::vec3 p3 = center - right * half_size + up * half_size;

    vertices.push_back({p0, {0.0f, 0.0f}, particle.color});
    vertices.push_back({p1, {1.0f, 0.0f}, particle.color});
    vertices.push_back({p2, {1.0f, 1.0f}, particle.color});
    vertices.push_back({p0, {0.0f, 0.0f}, particle.color});
    vertices.push_back({p2, {1.0f, 1.0f}, particle.color});
    vertices.push_back({p3, {0.0f, 1.0f}, particle.color});
}

}  // namespace

struct ParticleRenderer::Impl {
    loom::BufferOwner buffer;
    loom::MaterialOwner material;
    loom::VertexLayout layout;
    ParticleRendererOptions options;
    std::vector<ParticleVertex> vertices;
    uint32_t vertex_count = 0;
};

ParticleRenderer::ParticleRenderer() = default;
ParticleRenderer::~ParticleRenderer() = default;
ParticleRenderer::ParticleRenderer(ParticleRenderer&&) noexcept = default;
ParticleRenderer& ParticleRenderer::operator=(ParticleRenderer&&) noexcept =
    default;

Expected<ParticleRenderer, Error> ParticleRenderer::create(
    loom::Renderer& renderer, const ParticleRendererOptions& options) {
    if (options.max_particles == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "ParticleRenderer max_particles must be greater than 0"};
    }

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shaderPath(options, options.vertex_shader),
        .fragment_shader = shaderPath(options, options.fragment_shader),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
        .depth_write = options.depth_write,
        .blend_mode = options.blend_mode,
        .cull_mode = loom::CullMode::None,
    });
    if (!material) {
        return material.error();
    }

    auto buffer = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = options.max_particles * 6 * sizeof(ParticleVertex)});
    if (!buffer) {
        return buffer.error();
    }

    ParticleRenderer result;
    result.impl_ = std::make_unique<Impl>();
    result.impl_->buffer = std::move(*buffer);
    result.impl_->material = std::move(*material);
    result.impl_->options = options;
    result.impl_->layout = loom::VertexLayout{
        .stride = static_cast<uint32_t>(sizeof(ParticleVertex)),
        .attributes =
            {
                {0, loom::VertexFormat::FLOAT3,
                 static_cast<uint32_t>(offsetof(ParticleVertex, position))},
                {1, loom::VertexFormat::FLOAT2,
                 static_cast<uint32_t>(offsetof(ParticleVertex, uv))},
                {2, loom::VertexFormat::FLOAT4,
                 static_cast<uint32_t>(offsetof(ParticleVertex, color))},
            },
    };
    result.impl_->vertices.reserve(options.max_particles * 6);
    return result;
}

Expected<ParticleRenderStats, Error> ParticleRenderer::update(
    loom::Renderer& renderer, const ParticleSystem& particles,
    const ParticleRenderParams& params) {
    if (!impl_) {
        return Error{Error::Code::InvalidState,
                     "ParticleRenderer is not initialized"};
    }

    const glm::vec3 camera_right =
        safeNormalize(params.camera_right, {1.0f, 0.0f, 0.0f});
    const glm::vec3 camera_up =
        safeNormalize(params.camera_up, {0.0f, 1.0f, 0.0f});
    const std::vector<Particle>& source = particles.particles();

    std::vector<const Particle*> ordered;
    ordered.reserve(source.size());
    for (const Particle& particle : source) {
        if (particle.active) {
            ordered.push_back(&particle);
        }
    }

    if (impl_->options.sort_mode != ParticleSortMode::None) {
        const bool back_to_front =
            impl_->options.sort_mode == ParticleSortMode::BackToFront;
        std::sort(ordered.begin(), ordered.end(),
                  [&](const Particle* lhs, const Particle* rhs) {
                      const glm::vec3 lhs_offset =
                          lhs->position - params.camera_position;
                      const glm::vec3 rhs_offset =
                          rhs->position - params.camera_position;
                      const float lhs_distance =
                          glm::dot(lhs_offset, lhs_offset);
                      const float rhs_distance =
                          glm::dot(rhs_offset, rhs_offset);
                      return back_to_front ? lhs_distance > rhs_distance
                                           : lhs_distance < rhs_distance;
                  });
    }

    ParticleRenderStats stats;
    stats.particle_count =
        std::min(static_cast<uint32_t>(ordered.size()),
                 impl_->options.max_particles);
    stats.dropped_particles =
        static_cast<uint32_t>(ordered.size()) - stats.particle_count;

    impl_->vertices.clear();
    for (uint32_t index = 0; index < stats.particle_count; ++index) {
        appendBillboard(impl_->vertices, *ordered[index], camera_right,
                        camera_up);
    }
    stats.vertex_count = static_cast<uint32_t>(impl_->vertices.size());
    impl_->vertex_count = stats.vertex_count;

    if (stats.vertex_count > 0) {
        const std::span<const ParticleVertex> data(impl_->vertices);
        if (auto updated =
                renderer.updateBuffer(impl_->buffer.view(), std::as_bytes(data));
            !updated) {
            return updated.error();
        }
    }

    const std::span<const glm::mat4> view_projection(&params.view_projection,
                                                     1);
    if (auto written = impl_->material->setUniform(
            1, std::as_bytes(view_projection));
        !written) {
        return written.error();
    }
    return stats;
}

void ParticleRenderer::draw(loom::CommandBuffer& command_buffer) const {
    if (!impl_ || impl_->vertex_count == 0) {
        return;
    }
    command_buffer.bindVertexBuffer(0, impl_->buffer.view());
    command_buffer.bindMaterial(impl_->material.view(), impl_->layout);
    command_buffer.draw(impl_->vertex_count);
}

}  // namespace loom::effex::particles
