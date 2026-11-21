#pragma once

#include <loom/RenderItem.h>

#include <loom_ext/Export.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace loom::scene {

using Entity = uint32_t;
inline constexpr Entity kInvalidEntity =
    std::numeric_limits<Entity>::max();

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

class Scene;

// Stateless systems operating on a Scene. Kept separate from Scene so callers
// can schedule transform propagation and render extraction explicitly.
class LOOM_SCENE_API TransformSystem {
public:
    static void update(Scene& scene);
};

class LOOM_SCENE_API RenderItemSystem {
public:
    static void extract(const Scene& scene, std::vector<RenderItem>& out,
                        const glm::dvec3& origin);
};

class LOOM_SCENE_API Scene {
public:
    Scene();
    ~Scene();
    Scene(Scene&&) noexcept;
    Scene& operator=(Scene&&) noexcept;
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    Entity create();
    void destroy(Entity entity);
    bool alive(Entity entity) const noexcept;

    void setParent(Entity entity, Entity parent);
    Entity parent(Entity entity) const noexcept;

    void setTransform(Entity entity, const Transform& transform);
    const Transform* transform(Entity entity) const noexcept;

    void setMeshRenderer(Entity entity, const MeshRenderer& renderer);
    void setVisible(Entity entity, bool visible);

    void updateWorldTransforms();
    const glm::dmat4* world(Entity entity) const noexcept;
    void extractRenderItems(std::vector<RenderItem>& out,
                            const glm::dvec3& origin) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::scene
