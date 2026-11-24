#pragma once

#include <loom_ext/Export.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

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
class ParticleInitializer {
public:
    virtual ~ParticleInitializer() = default;
    virtual void initialize(Particle& particle) = 0;
};

// Updates a live particle each frame (gravity, drag, color/scale changes...).
class ParticleAffector {
public:
    virtual ~ParticleAffector() = default;
    virtual void update(Particle& particle, float delta_seconds) = 0;
};

class ParticleSystem {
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
};

// Fluent construction for the common emitter/affector combinations. Custom
// behavior can still be added through ParticleSystem::addInitializer() /
// addAffector().
class ParticleBuilder {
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
    ParticleBuilder& addFixedLifetimeInitializer(float seconds);
    ParticleBuilder& addRandomRangeLifetimeInitializer(float min_seconds,
                                                       float max_seconds);
    ParticleBuilder& addFixedSpeedInitializer(const glm::vec3& velocity);
    ParticleBuilder& addConeSpeedInitializer(float speed,
                                             float start_angle_degrees,
                                             float end_angle_degrees);
    ParticleBuilder& addRandomColorInitializer();
    ParticleBuilder& addFixedColorInitializer(const glm::vec4& color);
    ParticleBuilder& addGradientColorInitializer(const glm::vec4& start,
                                                 const glm::vec4& end);

    ParticleBuilder& addGravityAffector(const glm::vec3& acceleration);
    ParticleBuilder& addForceAffector(const glm::vec3& acceleration);
    ParticleBuilder& addAttractorAffector(const glm::vec3& target,
                                          float force, float radius);
    ParticleBuilder& addRepellerAffector(const glm::vec3& position,
                                         float force, float radius);
    ParticleBuilder& addVortexAffector(const glm::vec3& center, float strength,
                                       float radius, bool clockwise = true);
    ParticleBuilder& addTurbulenceAffector(float strength, float frequency);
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
