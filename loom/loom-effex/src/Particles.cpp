#include <loom_ext/effex/Particles.h>

#include <loom/CommandBuffer.h>
#include <loom/Mesh.h>
#include <loom/Renderer.h>

#include <algorithm>
#include <array>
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

glm::vec3 normalizeOr(const glm::vec3& value, const glm::vec3& fallback) {
    const float length = glm::length(value);
    return length > 0.0001f ? value / length : fallback;
}

void orthonormalBasis(const glm::vec3& axis, glm::vec3& tangent,
                      glm::vec3& bitangent) {
    const glm::vec3 normalized =
        normalizeOr(axis, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::vec3 helper =
        std::abs(normalized.y) < 0.99f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                       : glm::vec3(1.0f, 0.0f, 0.0f);
    tangent = glm::normalize(glm::cross(helper, normalized));
    bitangent = glm::cross(normalized, tangent);
}

glm::vec3 randomUnitVector(Rng& rng) {
    const float z = uniform(rng, -1.0f, 1.0f);
    const float angle = uniform(rng, 0.0f, 6.28318530718f);
    const float radius = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return glm::vec3(std::cos(angle) * radius, std::sin(angle) * radius, z);
}

glm::vec3 randomInDisc(Rng& rng, const glm::vec3& tangent,
                       const glm::vec3& bitangent, float radius) {
    const float angle = uniform(rng, 0.0f, 6.28318530718f);
    const float distance =
        std::sqrt(uniform(rng, 0.0f, 1.0f)) * std::max(0.0f, radius);
    return (tangent * std::cos(angle) + bitangent * std::sin(angle)) *
           distance;
}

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
        const glm::mat3 basis(spawn_transform_);
        particle.position =
            basis * particle.position + glm::vec3(spawn_transform_[3]);
        particle.velocity = basis * particle.velocity;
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

void ParticleSystem::setSpawnTransform(const glm::mat4& transform) {
    spawn_transform_ = transform;
}

const glm::mat4& ParticleSystem::spawnTransform() const noexcept {
    return spawn_transform_;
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

ParticleBuilder& ParticleBuilder::addDiscPositionInitializer(
    const glm::vec3& center, const glm::vec3& normal, float radius) {
    auto rng = impl_->rng;
    glm::vec3 tangent;
    glm::vec3 bitangent;
    orthonormalBasis(normal, tangent, bitangent);
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [rng, center, tangent, bitangent, radius](Particle& particle) {
            particle.position =
                center + randomInDisc(*rng, tangent, bitangent, radius);
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addSpherePositionInitializer(
    const glm::vec3& center, float radius) {
    auto rng = impl_->rng;
    const float safe_radius = std::max(0.0f, radius);
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [rng, center, safe_radius](Particle& particle) {
            const float distance =
                safe_radius * std::cbrt(uniform(*rng, 0.0f, 1.0f));
            particle.position = center + randomUnitVector(*rng) * distance;
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addSphereSurfacePositionInitializer(
    const glm::vec3& center, float radius) {
    auto rng = impl_->rng;
    const float safe_radius = std::max(0.0f, radius);
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [rng, center, safe_radius](Particle& particle) {
            particle.position =
                center + randomUnitVector(*rng) * safe_radius;
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addConePositionInitializer(
    const glm::vec3& base_center, const glm::vec3& axis, float height,
    float base_radius) {
    auto rng = impl_->rng;
    const glm::vec3 direction =
        normalizeOr(axis, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 tangent;
    glm::vec3 bitangent;
    orthonormalBasis(direction, tangent, bitangent);
    const float safe_height = std::max(0.0f, height);
    const float safe_radius = std::max(0.0f, base_radius);
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [rng, base_center, direction, tangent, bitangent, safe_height,
         safe_radius](Particle& particle) {
            const float t = std::sqrt(uniform(*rng, 0.0f, 1.0f));
            const float radius = safe_radius * (1.0f - t);
            particle.position =
                base_center + direction * (safe_height * t) +
                randomInDisc(*rng, tangent, bitangent, radius);
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addCylinderPositionInitializer(
    const glm::vec3& base_center, const glm::vec3& axis, float radius,
    float height) {
    auto rng = impl_->rng;
    const glm::vec3 direction =
        normalizeOr(axis, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 tangent;
    glm::vec3 bitangent;
    orthonormalBasis(direction, tangent, bitangent);
    const float safe_height = std::max(0.0f, height);
    const float safe_radius = std::max(0.0f, radius);
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [rng, base_center, direction, tangent, bitangent, safe_height,
         safe_radius](Particle& particle) {
            particle.position =
                base_center + direction * uniform(*rng, 0.0f, safe_height) +
                randomInDisc(*rng, tangent, bitangent, safe_radius);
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
    return addConeSpeedInitializer(glm::vec3(0.0f, 1.0f, 0.0f), speed,
                                   start_angle_degrees, end_angle_degrees);
}

ParticleBuilder& ParticleBuilder::addConeSpeedInitializer(
    const glm::vec3& direction, float speed, float start_angle_degrees,
    float end_angle_degrees) {
    auto rng = impl_->rng;
    const glm::vec3 axis =
        normalizeOr(direction, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 tangent;
    glm::vec3 bitangent;
    orthonormalBasis(axis, tangent, bitangent);
    impl_->initializers.push_back(std::make_shared<CallbackInitializer>(
        [rng, axis, tangent, bitangent, speed, start_angle_degrees,
         end_angle_degrees](Particle& particle) {
            const float theta = glm::radians(
                uniform(*rng, start_angle_degrees, end_angle_degrees));
            const float phi = uniform(*rng, 0.0f, 6.28318530718f);
            const glm::vec3 radial =
                tangent * std::cos(phi) + bitangent * std::sin(phi);
            particle.velocity =
                (axis * std::cos(theta) + radial * std::sin(theta)) * speed;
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

ParticleBuilder& ParticleBuilder::addDragAffector(float linear_drag) {
    const float drag = std::max(0.0f, linear_drag);
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [drag](Particle& particle, float delta_seconds) {
            particle.velocity *= std::exp(-drag * delta_seconds);
        }));
    return *this;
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
    return addVortexAffector(center, glm::vec3(0.0f, 1.0f, 0.0f), strength,
                             radius, clockwise);
}

ParticleBuilder& ParticleBuilder::addVortexAffector(
    const glm::vec3& center, const glm::vec3& axis, float strength,
    float radius, bool clockwise) {
    const glm::vec3 normalized_axis =
        normalizeOr(axis, glm::vec3(0.0f, 1.0f, 0.0f));
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [center, normalized_axis, strength, radius,
         clockwise](Particle& particle, float delta_seconds) {
            const glm::vec3 offset = particle.position - center;
            const glm::vec3 axial =
                normalized_axis * glm::dot(offset, normalized_axis);
            const glm::vec3 radial = offset - axial;
            const float distance = glm::length(radial);
            if (distance <= 0.0001f || distance > radius) {
                return;
            }
            const glm::vec3 tangent =
                clockwise ? glm::cross(normalized_axis, radial)
                          : glm::cross(radial, normalized_axis);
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

ParticleBuilder& ParticleBuilder::addPlaneCollisionAffector(
    const glm::vec3& point, const glm::vec3& normal, float restitution,
    float friction) {
    const glm::vec3 plane_normal =
        normalizeOr(normal, glm::vec3(0.0f, 1.0f, 0.0f));
    const float bounce = std::clamp(restitution, 0.0f, 1.0f);
    const float tangential_scale = std::clamp(friction, 0.0f, 1.0f);
    impl_->affectors.push_back(std::make_shared<CallbackAffector>(
        [point, plane_normal, bounce,
         tangential_scale](Particle& particle, float) {
            const float distance =
                glm::dot(particle.position - point, plane_normal);
            if (distance >= 0.0f) {
                return;
            }
            particle.position -= plane_normal * distance;
            const float normal_speed = glm::dot(particle.velocity,
                                                plane_normal);
            if (normal_speed < 0.0f) {
                particle.velocity -=
                    plane_normal * (1.0f + bounce) * normal_speed;
            }
            const glm::vec3 normal_velocity =
                plane_normal * glm::dot(particle.velocity, plane_normal);
            const glm::vec3 tangential_velocity =
                particle.velocity - normal_velocity;
            particle.velocity =
                normal_velocity + tangential_velocity * tangential_scale;
        }));
    return *this;
}

ParticleBuilder& ParticleBuilder::addGroundCollisionAffector(
    float height, float restitution, float friction) {
    return addPlaneCollisionAffector(glm::vec3(0.0f, height, 0.0f),
                                     glm::vec3(0.0f, 1.0f, 0.0f),
                                     restitution, friction);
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

std::string shaderPath(const std::string& dir,
                       const std::string& shader) {
    if (dir.empty()) {
        return shader;
    }
    const char last = dir.back();
    if (last == '/' || last == '\\') {
        return dir + shader;
    }
    return dir + "/" + shader;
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

void billboardBasis(const Particle& particle, ParticleBillboardMode mode,
                    const ParticleRenderParams& params,
                    const glm::vec3& fallback_right,
                    const glm::vec3& fallback_up, glm::vec3& right,
                    glm::vec3& up) {
    if (mode == ParticleBillboardMode::Spherical) {
        const glm::vec3 view = safeNormalize(
            params.camera_position - particle.position, {0.0f, 0.0f, 1.0f});
        const glm::vec3 camera_up =
            safeNormalize(params.camera_up, {0.0f, 1.0f, 0.0f});
        right = safeNormalize(glm::cross(camera_up, view), fallback_right);
        up = safeNormalize(glm::cross(view, right), fallback_up);
        return;
    }
    if (mode == ParticleBillboardMode::Cylindrical) {
        const glm::vec3 view_horizontal(
            params.camera_position.x - particle.position.x, 0.0f,
            params.camera_position.z - particle.position.z);
        if (glm::length(view_horizontal) > 0.0001f) {
            right = safeNormalize(
                glm::cross(glm::vec3(0.0f, 1.0f, 0.0f),
                           glm::normalize(view_horizontal)),
                fallback_right);
            up = glm::vec3(0.0f, 1.0f, 0.0f);
            return;
        }
    }
    right = fallback_right;
    up = fallback_up;
}

}  // namespace

struct ParticleRenderer::Impl {
    loom::BufferOwner buffer;
    loom::MaterialOwner material;
    loom::TextureOwner fallback_texture;
    loom::TextureOwner fallback_depth_texture;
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

    const std::array<std::byte, 4> white = {
        std::byte{255}, std::byte{255}, std::byte{255}, std::byte{255}};
    const std::span<const std::byte> white_pixel(white);

    loom::TextureOwner fallback_texture;
    loom::TextureHandle texture = options.texture;
    if (!texture) {
        auto created = renderer.createTexture(
            loom::TextureDesc{.width = 1, .height = 1}, white_pixel);
        if (!created) {
            return created.error();
        }
        fallback_texture = std::move(*created);
        texture = fallback_texture.view();
    }

    loom::TextureOwner fallback_depth_texture;
    loom::TextureHandle depth_texture = options.depth_texture;
    if (!depth_texture) {
        auto created = renderer.createTexture(
            loom::TextureDesc{.width = 1, .height = 1}, white_pixel);
        if (!created) {
            return created.error();
        }
        fallback_depth_texture = std::move(*created);
        depth_texture = fallback_depth_texture.view();
    }

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shaderPath(options.shader_dir, options.vertex_shader),
        .fragment_shader = shaderPath(options.shader_dir, options.fragment_shader),
        .uniform_buffers =
            {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::vec4))},
            },
        .image_views =
            {
                {3, 1, options.sampler},
                {4, 1, options.depth_sampler},
            },
        .requires_depth = true,
        .depth_test = options.depth_test,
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
    result.impl_->fallback_texture = std::move(fallback_texture);
    result.impl_->fallback_depth_texture =
        std::move(fallback_depth_texture);
    result.impl_->options = options;
    result.impl_->options.texture = texture;
    result.impl_->options.depth_texture = depth_texture;
    if (auto bound = result.impl_->material->setTexture(3, texture);
        !bound) {
        return bound.error();
    }
    if (auto bound = result.impl_->material->setTexture(4, depth_texture);
        !bound) {
        return bound.error();
    }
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

Expected<void, Error> ParticleRenderer::setTexture(
    loom::TextureHandle texture) {
    if (!impl_ || !impl_->material) {
        return Error{Error::Code::InvalidState,
                     "ParticleRenderer is not initialized"};
    }
    if (!texture) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "ParticleRenderer texture is empty"};
    }
    return impl_->material->setTexture(3, texture);
}

Expected<void, Error> ParticleRenderer::setDepthTexture(
    loom::TextureHandle depth_texture) {
    if (!impl_ || !impl_->material) {
        return Error{Error::Code::InvalidState,
                     "ParticleRenderer is not initialized"};
    }
    if (!depth_texture) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "ParticleRenderer depth texture is empty"};
    }
    return impl_->material->setTexture(4, depth_texture);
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
        glm::vec3 right;
        glm::vec3 up;
        billboardBasis(*ordered[index], impl_->options.billboard_mode, params,
                       camera_right, camera_up, right, up);
        appendBillboard(impl_->vertices, *ordered[index], right, up);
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

    const glm::vec4 soft_params(
        std::max(0.0001f, params.near_plane),
        std::max(params.near_plane + 0.0001f, params.far_plane),
        std::max(0.0001f, impl_->options.soft_distance),
        impl_->options.soft_particles ? 1.0f : 0.0f);
    const std::span<const glm::vec4> soft_span(&soft_params, 1);
    if (auto written = impl_->material->setUniform(
            2, std::as_bytes(soft_span));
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

struct ParticleEffect::Impl {
    ParticleSystem system;
    ParticleRenderer renderer;
};

ParticleEffect::ParticleEffect() = default;
ParticleEffect::~ParticleEffect() = default;
ParticleEffect::ParticleEffect(ParticleEffect&&) noexcept = default;
ParticleEffect& ParticleEffect::operator=(ParticleEffect&&) noexcept = default;

Expected<ParticleEffect, Error> ParticleEffect::create(
    loom::Renderer& renderer, ParticleSystem system,
    const ParticleRendererOptions& options) {
    auto created = ParticleRenderer::create(renderer, options);
    if (!created) {
        return created.error();
    }
    ParticleEffect effect;
    effect.impl_ = std::make_unique<Impl>();
    effect.impl_->system = std::move(system);
    effect.impl_->renderer = std::move(*created);
    return effect;
}

void ParticleEffect::update(float delta_seconds) {
    if (impl_) {
        impl_->system.update(delta_seconds);
    }
}

Expected<void, Error> ParticleEffect::setTexture(loom::TextureHandle texture) {
    if (!impl_) {
        return Error{Error::Code::InvalidState,
                     "ParticleEffect is not initialized"};
    }
    return impl_->renderer.setTexture(texture);
}

Expected<void, Error> ParticleEffect::setDepthTexture(
    loom::TextureHandle depth_texture) {
    if (!impl_) {
        return Error{Error::Code::InvalidState,
                     "ParticleEffect is not initialized"};
    }
    return impl_->renderer.setDepthTexture(depth_texture);
}

Expected<ParticleRenderStats, Error> ParticleEffect::render(
    loom::Renderer& renderer, const ParticleRenderParams& params) {
    if (!impl_) {
        return Error{Error::Code::InvalidState,
                     "ParticleEffect is not initialized"};
    }
    return impl_->renderer.update(renderer, impl_->system, params);
}

void ParticleEffect::draw(loom::CommandBuffer& command_buffer) const {
    if (impl_) {
        impl_->renderer.draw(command_buffer);
    }
}

ParticleSystem& ParticleEffect::system() noexcept {
    return impl_->system;
}

const ParticleSystem& ParticleEffect::system() const noexcept {
    return impl_->system;
}

ParticleEmitter::ParticleEmitter() = default;

ParticleEmitter::ParticleEmitter(ParticleSystem system)
    : system_(std::move(system)) {
    system_.setSpawnTransform(transform_);
}

void ParticleEmitter::setSystem(ParticleSystem system) {
    system_ = std::move(system);
    system_.setSpawnTransform(transform_);
}

void ParticleEmitter::setTransform(const glm::mat4& transform) {
    transform_ = transform;
    system_.setSpawnTransform(transform_);
}

void ParticleEmitter::setPosition(const glm::vec3& position) {
    glm::mat4 transform = transform_;
    transform[3] = glm::vec4(position, 1.0f);
    setTransform(transform);
}

void ParticleEmitter::setEnabled(bool enabled) noexcept {
    enabled_ = enabled;
}

bool ParticleEmitter::enabled() const noexcept { return enabled_; }

void ParticleEmitter::emit(uint32_t count) {
    if (enabled_) {
        system_.emitOnce(count);
    }
}

void ParticleEmitter::update(float delta_seconds) {
    if (enabled_) {
        system_.update(delta_seconds);
    }
}

bool ParticleEmitter::finished() const noexcept { return system_.finished(); }

ParticleSystem& ParticleEmitter::system() noexcept { return system_; }

const ParticleSystem& ParticleEmitter::system() const noexcept {
    return system_;
}

const std::vector<Particle>& ParticleEmitter::particles() const noexcept {
    return system_.particles();
}

ParticleEffectRegistry::ParticleEffectRegistry() = default;
ParticleEffectRegistry::~ParticleEffectRegistry() = default;
ParticleEffectRegistry::ParticleEffectRegistry(
    ParticleEffectRegistry&&) noexcept = default;
ParticleEffectRegistry& ParticleEffectRegistry::operator=(
    ParticleEffectRegistry&&) noexcept = default;

ParticleEffect& ParticleEffectRegistry::add(std::string name,
                                            ParticleEffect effect) {
    auto it = effects_.insert_or_assign(std::move(name),
                                        std::move(effect)).first;
    return it->second;
}

ParticleEffect* ParticleEffectRegistry::find(std::string_view name) noexcept {
    const auto it = effects_.find(std::string(name));
    return it == effects_.end() ? nullptr : &it->second;
}

const ParticleEffect* ParticleEffectRegistry::find(
    std::string_view name) const noexcept {
    const auto it = effects_.find(std::string(name));
    return it == effects_.end() ? nullptr : &it->second;
}

bool ParticleEffectRegistry::remove(std::string_view name) {
    return effects_.erase(std::string(name)) > 0;
}

void ParticleEffectRegistry::clear() { effects_.clear(); }

std::size_t ParticleEffectRegistry::size() const noexcept {
    return effects_.size();
}

bool ParticleEffectRegistry::empty() const noexcept { return effects_.empty(); }

void ParticleEffectRegistry::update(float delta_seconds) {
    for (auto& [name, effect] : effects_) {
        effect.update(delta_seconds);
    }
}

Expected<ParticleRenderStats, Error> ParticleEffectRegistry::render(
    loom::Renderer& renderer, const ParticleRenderParams& params) {
    ParticleRenderStats total;
    for (auto& [name, effect] : effects_) {
        auto stats = effect.render(renderer, params);
        if (!stats) {
            return stats.error();
        }
        total.particle_count += stats->particle_count;
        total.vertex_count += stats->vertex_count;
        total.dropped_particles += stats->dropped_particles;
    }
    return total;
}

void ParticleEffectRegistry::draw(
    loom::CommandBuffer& command_buffer) const {
    for (const auto& [name, effect] : effects_) {
        effect.draw(command_buffer);
    }
}

struct GpuParticleRenderer::Impl {
    loom::MeshOwner mesh;
    loom::MaterialOwner compute_material;
    loom::MaterialOwner render_material;
    loom::BufferHandle particles;
    loom::BufferHandle indirect;
    GpuParticleRendererOptions options;
    uint32_t particle_count = 0;
    bool buffers_ready = false;
};

GpuParticleRenderer::GpuParticleRenderer() = default;
GpuParticleRenderer::~GpuParticleRenderer() = default;
GpuParticleRenderer::GpuParticleRenderer(GpuParticleRenderer&&) noexcept =
    default;
GpuParticleRenderer& GpuParticleRenderer::operator=(
    GpuParticleRenderer&&) noexcept = default;

Expected<GpuParticleRenderer, Error> GpuParticleRenderer::create(
    loom::Renderer& renderer, const GpuParticleRendererOptions& options) {
    if (options.max_particles == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "GpuParticleRenderer max_particles must be greater than 0"};
    }

    const glm::vec3 positions[4] = {
        {-0.5f, 0.0f, -0.5f},
        {0.5f, 0.0f, -0.5f},
        {0.5f, 0.0f, 0.5f},
        {-0.5f, 0.0f, 0.5f},
    };
    const glm::vec2 uvs[4] = {
        {0.0f, 1.0f},
        {1.0f, 1.0f},
        {1.0f, 0.0f},
        {0.0f, 0.0f},
    };
    loom::MeshData quad = loom::mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(positions, 4),
        std::span<const glm::vec2>(uvs, 4));
    quad.indices = {0, 2, 1, 0, 3, 2};

    auto mesh = renderer.createMesh(std::move(quad));
    if (!mesh) {
        return mesh.error();
    }

    auto compute_material = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader =
            shaderPath(options.shader_dir, options.compute_shader),
        .uniform_buffers = {{2, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .storage_buffers = {{0}, {1}},
    });
    if (!compute_material) {
        return compute_material.error();
    }

    auto render_material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            shaderPath(options.shader_dir, options.vertex_shader),
        .fragment_shader =
            shaderPath(options.shader_dir, options.fragment_shader),
        .uniform_buffers = {{2, static_cast<uint32_t>(
                                     sizeof(glm::mat4) +
                                     2 * sizeof(glm::vec4))}},
        .storage_buffers = {{0}},
        .requires_depth = true,
        .depth_write = options.depth_write,
        .blend_mode = options.blend_mode,
        .cull_mode = loom::CullMode::None,
    });
    if (!render_material) {
        return render_material.error();
    }

    GpuParticleRenderer result;
    result.impl_ = std::make_unique<Impl>();
    result.impl_->mesh = std::move(*mesh);
    result.impl_->compute_material = std::move(*compute_material);
    result.impl_->render_material = std::move(*render_material);
    result.impl_->options = options;
    return result;
}

Expected<void, Error> GpuParticleRenderer::setParticleBuffers(
    loom::BufferHandle particles, loom::BufferHandle indirect) {
    if (!impl_) {
        return Error{Error::Code::InvalidState,
                     "GpuParticleRenderer is not initialized"};
    }
    if (!particles || !indirect) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "GpuParticleRenderer buffers are empty"};
    }
    if (auto set = impl_->compute_material->setStorage(0, particles);
        !set) {
        return set.error();
    }
    if (auto set = impl_->compute_material->setStorage(1, indirect);
        !set) {
        return set.error();
    }
    if (auto set = impl_->render_material->setStorage(0, particles);
        !set) {
        return set.error();
    }
    impl_->particles = particles;
    impl_->indirect = indirect;
    impl_->buffers_ready = true;
    return {};
}

Expected<void, Error> GpuParticleRenderer::setSimulationParams(
    float time_seconds, uint32_t particle_count) {
    if (!impl_) {
        return Error{Error::Code::InvalidState,
                     "GpuParticleRenderer is not initialized"};
    }
    if (particle_count > impl_->options.max_particles) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "GpuParticleRenderer particle count exceeds capacity"};
    }
    impl_->particle_count = particle_count;
    const glm::vec4 params(
        time_seconds, static_cast<float>(particle_count), 0.0f, 0.0f);
    const std::span<const glm::vec4> data(&params, 1);
    return impl_->compute_material->setUniform(2, std::as_bytes(data));
}

Expected<void, Error> GpuParticleRenderer::setCameraBasis(
    const glm::mat4& view_projection, const glm::vec3& camera_right,
    const glm::vec3& camera_up) {
    if (!impl_) {
        return Error{Error::Code::InvalidState,
                     "GpuParticleRenderer is not initialized"};
    }
    struct CameraBasis {
        glm::mat4 view_projection;
        glm::vec4 right;
        glm::vec4 up;
    } basis{
        view_projection,
        glm::vec4(camera_right, 0.0f),
        glm::vec4(camera_up, 0.0f),
    };
    const std::span<const CameraBasis> data(&basis, 1);
    return impl_->render_material->setUniform(2, std::as_bytes(data));
}

void GpuParticleRenderer::dispatch(
    loom::CommandBuffer& command_buffer) const {
    if (!impl_ || !impl_->buffers_ready || impl_->particle_count == 0) {
        return;
    }
    if (auto* compute = command_buffer.computeCommands()) {
        compute->bindComputeMaterial(impl_->compute_material.view());
        compute->dispatch((impl_->particle_count + 63) / 64, 1, 1);
    }
}

void GpuParticleRenderer::draw(
    loom::CommandBuffer& command_buffer) const {
    if (!impl_ || !impl_->buffers_ready) {
        return;
    }
    const loom::Mesh& mesh = *impl_->mesh.get();
    command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
    command_buffer.bindIndexBuffer(mesh.indexBuffer());
    command_buffer.bindMaterial(impl_->render_material.view(),
                                mesh.vertexLayout());
    if (auto* indirect = command_buffer.indirectDrawCommands()) {
        indirect->drawIndexedIndirect(impl_->indirect, 0, 1, 20);
    }
}

}  // namespace loom::effex::particles
