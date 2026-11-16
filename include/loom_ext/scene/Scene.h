#pragma once

#include <loom/RenderItem.h>

#include <loom_ext/Export.h>

#include <entt/entt.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace loom::scene {

using Entity = entt::entity;
inline constexpr Entity kInvalidEntity = entt::null;

struct Transform {
    glm::dvec3 translation{0.0};
    glm::dquat rotation{1.0, 0.0, 0.0, 0.0};
    glm::dvec3 scale{1.0};

    glm::dmat4 matrix() const {
        glm::dmat4 result =
            glm::translate(glm::dmat4(1.0), translation);
        result *= glm::mat4_cast(rotation);
        return glm::scale(result, scale);
    }
};

struct WorldTransform {
    glm::dmat4 matrix{1.0};
};

struct Parent {
    Entity entity = kInvalidEntity;
};

struct Visible {
    bool visible = true;
};

struct MeshRenderer {
    MeshHandle     mesh;
    MaterialHandle material;
    BoundingBox    local_bounds;
    uint32_t       layer_mask = 0;
    uint64_t       sort_key = 0;
};

class LOOM_SCENE_API Scene {
public:
    Entity create() {
        const Entity entity = registry_.create();
        registry_.emplace<Transform>(entity);
        registry_.emplace<WorldTransform>(entity);
        registry_.emplace<Visible>(entity);
        return entity;
    }

    void destroy(Entity entity) {
        if (registry_.valid(entity)) {
            registry_.destroy(entity);
        }
    }

    bool alive(Entity entity) const noexcept {
        return registry_.valid(entity);
    }

    void setParent(Entity entity, Entity parent) {
        if (!registry_.valid(entity) ||
            (parent != kInvalidEntity && !registry_.valid(parent))) {
            return;
        }
        if (parent == kInvalidEntity) {
            registry_.remove<Parent>(entity);
        } else {
            registry_.emplace_or_replace<Parent>(entity, Parent{parent});
        }
    }

    Entity parent(Entity entity) const noexcept {
        if (!registry_.valid(entity)) {
            return kInvalidEntity;
        }
        const Parent* parent = registry_.try_get<Parent>(entity);
        return parent != nullptr ? parent->entity : kInvalidEntity;
    }

    void setTransform(Entity entity, const Transform& transform) {
        if (registry_.valid(entity)) {
            registry_.emplace_or_replace<Transform>(entity, transform);
        }
    }

    const Transform* transform(Entity entity) const noexcept {
        return registry_.valid(entity)
                   ? registry_.try_get<Transform>(entity)
                   : nullptr;
    }

    void setMeshRenderer(Entity entity, const MeshRenderer& renderer) {
        if (registry_.valid(entity)) {
            registry_.emplace_or_replace<MeshRenderer>(entity, renderer);
        }
    }

    void setVisible(Entity entity, bool visible) {
        if (registry_.valid(entity)) {
            registry_.emplace_or_replace<Visible>(entity, Visible{visible});
        }
    }

    void updateWorldTransforms() {
        std::unordered_map<Entity, uint8_t> state;
        for (auto [entity, transform] : registry_.view<Transform>().each()) {
            (void)transform;
            (void)resolveWorld(entity, state);
        }
    }

    const glm::dmat4* world(Entity entity) const noexcept {
        if (!registry_.valid(entity)) {
            return nullptr;
        }
        const WorldTransform* world =
            registry_.try_get<WorldTransform>(entity);
        return world != nullptr ? &world->matrix : nullptr;
    }

    void extractRenderItems(std::vector<RenderItem>& out,
                            const glm::dvec3& origin) const {
        for (auto [entity, renderer, world] :
             registry_.view<const MeshRenderer,
                            const WorldTransform>().each()) {
            const Visible* visible = registry_.try_get<Visible>(entity);
            if (visible != nullptr && !visible->visible) {
                continue;
            }
            glm::dmat4 relative = world.matrix;
            relative[3] -= glm::dvec4(origin, 0.0);
            RenderItem item;
            item.mesh = renderer.mesh;
            item.material = renderer.material;
            item.world_transform = glm::mat4(relative);
            item.bounds = transformBounds(renderer.local_bounds, relative);
            item.layer_mask = renderer.layer_mask;
            item.sort_key = renderer.sort_key;
            out.push_back(item);
        }
    }

private:
    glm::dmat4 resolveWorld(Entity entity,
                            std::unordered_map<Entity, uint8_t>& state) {
        auto found = state.find(entity);
        if (found != state.end()) {
            if (found->second == 2) {
                return registry_.get<WorldTransform>(entity).matrix;
            }
            registry_.emplace_or_replace<WorldTransform>(
                entity, WorldTransform{glm::dmat4(1.0)});
            found->second = 2;
            return registry_.get<WorldTransform>(entity).matrix;
        }
        state.emplace(entity, 1);
        const Transform* transform = registry_.try_get<Transform>(entity);
        const glm::dmat4 local =
            transform != nullptr ? transform->matrix() : glm::dmat4(1.0);
        const Parent* parent = registry_.try_get<Parent>(entity);
        const glm::dmat4 world =
            parent != nullptr && registry_.valid(parent->entity)
                ? resolveWorld(parent->entity, state) * local
                : local;
        registry_.emplace_or_replace<WorldTransform>(
            entity, WorldTransform{world});
        state[entity] = 2;
        return world;
    }

    static BoundingBox transformBounds(const BoundingBox& bounds,
                                       const glm::dmat4& world) {
        if (!bounds.isValid()) {
            return bounds;
        }
        const glm::dvec3 corners[8] = {
            {bounds.min.x, bounds.min.y, bounds.min.z},
            {bounds.max.x, bounds.min.y, bounds.min.z},
            {bounds.min.x, bounds.max.y, bounds.min.z},
            {bounds.max.x, bounds.max.y, bounds.min.z},
            {bounds.min.x, bounds.min.y, bounds.max.z},
            {bounds.max.x, bounds.min.y, bounds.max.z},
            {bounds.min.x, bounds.max.y, bounds.max.z},
            {bounds.max.x, bounds.max.y, bounds.max.z},
        };
        BoundingBox result;
        for (const glm::dvec3& corner : corners) {
            const glm::vec3 point(world * glm::dvec4(corner, 1.0));
            result.min = glm::min(result.min, point);
            result.max = glm::max(result.max, point);
        }
        return result;
    }

    entt::registry registry_;
};

}  // namespace loom::scene
