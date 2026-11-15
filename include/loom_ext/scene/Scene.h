#pragma once

#include <loom/RenderItem.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

namespace loom::scene {

using Entity = uint32_t;
inline constexpr Entity kInvalidEntity = std::numeric_limits<Entity>::max();

struct Transform {
    glm::dvec3 translation{0.0};
    glm::dquat rotation{1.0, 0.0, 0.0, 0.0};
    glm::dvec3 scale{1.0};

    glm::dmat4 matrix() const {
        glm::dmat4 result =
            glm::translate(glm::dmat4(1.0), translation);
        result *= glm::mat4_cast(rotation);
        result = glm::scale(result, scale);
        return result;
    }
};

struct MeshRenderer {
    MeshHandle     mesh;
    MaterialHandle material;
    BoundingBox    local_bounds;
    uint32_t       layer_mask = 0;
    uint64_t       sort_key = 0;
};

class Scene {
public:
    Entity create() {
        const Entity entity = static_cast<Entity>(alive_.size());
        alive_.push_back(true);
        parents_.push_back(kInvalidEntity);
        transforms_.push_back(Transform{});
        worlds_.push_back(glm::dmat4(1.0));
        renderers_.push_back(std::nullopt);
        visible_.push_back(true);
        return entity;
    }

    void destroy(Entity entity) {
        if (!alive(entity)) {
            return;
        }
        alive_[entity] = false;
        parents_[entity] = kInvalidEntity;
        transforms_[entity].reset();
        renderers_[entity].reset();
        visible_[entity] = false;
    }

    bool alive(Entity entity) const noexcept {
        return entity < alive_.size() && alive_[entity];
    }

    void setParent(Entity entity, Entity parent) {
        if (!alive(entity) ||
            (parent != kInvalidEntity && !alive(parent))) {
            return;
        }
        parents_[entity] = parent;
    }

    Entity parent(Entity entity) const noexcept {
        return alive(entity) ? parents_[entity] : kInvalidEntity;
    }

    void setTransform(Entity entity, const Transform& transform) {
        if (alive(entity)) {
            transforms_[entity] = transform;
        }
    }

    const Transform* transform(Entity entity) const noexcept {
        return alive(entity) && transforms_[entity].has_value()
                   ? &*transforms_[entity]
                   : nullptr;
    }

    void setMeshRenderer(Entity entity, const MeshRenderer& renderer) {
        if (alive(entity)) {
            renderers_[entity] = renderer;
        }
    }

    void setVisible(Entity entity, bool visible) {
        if (alive(entity)) {
            visible_[entity] = visible;
        }
    }

    void updateWorldTransforms() {
        std::vector<uint8_t> state(alive_.size(), 0);
        for (Entity entity = 0; entity < alive_.size(); ++entity) {
            if (alive_[entity]) {
                (void)resolveWorld(entity, state);
            }
        }
    }

    const glm::dmat4* world(Entity entity) const noexcept {
        return alive(entity) ? &worlds_[entity] : nullptr;
    }

    void extractRenderItems(std::vector<RenderItem>& out,
                            const glm::dvec3& origin) const {
        for (Entity entity = 0; entity < alive_.size(); ++entity) {
            if (!alive_[entity] || !visible_[entity] ||
                !renderers_[entity].has_value()) {
                continue;
            }
            const MeshRenderer& renderer = *renderers_[entity];
            glm::dmat4 relative = worlds_[entity];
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
    glm::dmat4 resolveWorld(Entity entity, std::vector<uint8_t>& state) {
        if (state[entity] == 2) {
            return worlds_[entity];
        }
        if (state[entity] == 1) {
            worlds_[entity] = glm::dmat4(1.0);
            state[entity] = 2;
            return worlds_[entity];
        }
        state[entity] = 1;
        const glm::dmat4 local =
            transforms_[entity] ? transforms_[entity]->matrix()
                                : glm::dmat4(1.0);
        const Entity parent = parents_[entity];
        worlds_[entity] =
            parent != kInvalidEntity && alive_[parent]
                ? resolveWorld(parent, state) * local
                : local;
        state[entity] = 2;
        return worlds_[entity];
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

    std::vector<bool>                         alive_;
    std::vector<Entity>                       parents_;
    std::vector<std::optional<Transform>>     transforms_;
    std::vector<glm::dmat4>                   worlds_;
    std::vector<std::optional<MeshRenderer>>  renderers_;
    std::vector<bool>                         visible_;
};

}  // namespace loom::scene
