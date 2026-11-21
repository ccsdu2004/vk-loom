#include <loom_ext/scene/Scene.h>

#include <entt/entt.hpp>

#include <unordered_map>

namespace loom::scene {
namespace {

entt::entity toEntt(Entity entity) noexcept {
    return static_cast<entt::entity>(entity);
}

Entity fromEntt(entt::entity entity) noexcept {
    return static_cast<Entity>(entity);
}

}  // namespace

struct Scene::Impl {
    entt::registry registry;

    glm::dmat4 resolve(entt::entity entity,
                       std::unordered_map<entt::entity, uint8_t>& state) {
        if (const auto it = state.find(entity); it != state.end()) {
            if (it->second == 2) {
                return registry.get<WorldTransform>(entity).matrix;
            }
            registry.emplace_or_replace<WorldTransform>(
                entity, WorldTransform{glm::dmat4(1.0)});
            it->second = 2;
            return registry.get<WorldTransform>(entity).matrix;
        }
        state.emplace(entity, 1);
        const Transform* transform = registry.try_get<Transform>(entity);
        const glm::dmat4 local =
            transform != nullptr ? transform->matrix() : glm::dmat4(1.0);
        const Parent* parent = registry.try_get<Parent>(entity);
        const glm::dmat4 world =
            parent != nullptr && registry.valid(toEntt(parent->entity))
                ? resolve(toEntt(parent->entity), state) * local
                : local;
        registry.emplace_or_replace<WorldTransform>(
            entity, WorldTransform{world});
        state[entity] = 2;
        return world;
    }

    bool isAncestor(entt::entity candidate, entt::entity node) const {
        entt::entity current = node;
        const std::size_t limit = registry.view<Parent>().size() + 1;
        for (std::size_t guard = 0; guard <= limit; ++guard) {
            if (current == candidate) {
                return true;
            }
            const Parent* parent = registry.try_get<Parent>(current);
            if (parent == nullptr ||
                !registry.valid(toEntt(parent->entity))) {
                return false;
            }
            current = toEntt(parent->entity);
        }
        return true;  // existing cycle: refuse to create another edge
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
};

Scene::Scene() : impl_(std::make_unique<Impl>()) {}
Scene::~Scene() = default;
Scene::Scene(Scene&&) noexcept = default;
Scene& Scene::operator=(Scene&&) noexcept = default;

Entity Scene::create() {
    const entt::entity entity = impl_->registry.create();
    impl_->registry.emplace<Transform>(entity);
    impl_->registry.emplace<WorldTransform>(entity);
    impl_->registry.emplace<Visible>(entity);
    return fromEntt(entity);
}

void Scene::destroy(Entity entity) {
    if (impl_->registry.valid(toEntt(entity))) {
        impl_->registry.destroy(toEntt(entity));
    }
}

bool Scene::alive(Entity entity) const noexcept {
    return impl_->registry.valid(toEntt(entity));
}

void Scene::setParent(Entity entity, Entity parent_entity) {
    if (!impl_->registry.valid(toEntt(entity)) ||
        (parent_entity != kInvalidEntity &&
         !impl_->registry.valid(toEntt(parent_entity)))) {
        return;
    }
    if (parent_entity == kInvalidEntity) {
        impl_->registry.remove<Parent>(toEntt(entity));
    } else {
        if (impl_->isAncestor(toEntt(entity), toEntt(parent_entity))) {
            return;
        }
        impl_->registry.emplace_or_replace<Parent>(
            toEntt(entity), Parent{parent_entity});
    }
}

Entity Scene::parent(Entity entity) const noexcept {
    if (!impl_->registry.valid(toEntt(entity))) {
        return kInvalidEntity;
    }
    const Parent* parent = impl_->registry.try_get<Parent>(toEntt(entity));
    return parent != nullptr ? parent->entity : kInvalidEntity;
}

void Scene::setTransform(Entity entity, const Transform& transform) {
    if (impl_->registry.valid(toEntt(entity))) {
        impl_->registry.emplace_or_replace<Transform>(toEntt(entity),
                                                      transform);
    }
}

const Transform* Scene::transform(Entity entity) const noexcept {
    return impl_->registry.valid(toEntt(entity))
               ? impl_->registry.try_get<Transform>(toEntt(entity))
               : nullptr;
}

void Scene::setMeshRenderer(Entity entity, const MeshRenderer& renderer) {
    if (impl_->registry.valid(toEntt(entity))) {
        impl_->registry.emplace_or_replace<MeshRenderer>(toEntt(entity),
                                                         renderer);
    }
}

void Scene::setVisible(Entity entity, bool visible) {
    if (impl_->registry.valid(toEntt(entity))) {
        impl_->registry.emplace_or_replace<Visible>(toEntt(entity),
                                                    Visible{visible});
    }
}

void Scene::updateWorldTransforms() {
    std::unordered_map<entt::entity, uint8_t> state;
    for (auto [entity, transform] : impl_->registry.view<Transform>().each()) {
        (void)transform;
        (void)impl_->resolve(entity, state);
    }
}

const glm::dmat4* Scene::world(Entity entity) const noexcept {
    if (!impl_->registry.valid(toEntt(entity))) {
        return nullptr;
    }
    const WorldTransform* world =
        impl_->registry.try_get<WorldTransform>(toEntt(entity));
    return world != nullptr ? &world->matrix : nullptr;
}

void Scene::extractRenderItems(std::vector<RenderItem>& out,
                               const glm::dvec3& origin) const {
    for (auto [entity, renderer, world] :
         impl_->registry.view<const MeshRenderer,
                              const WorldTransform>().each()) {
        const Visible* visible = impl_->registry.try_get<Visible>(entity);
        if (visible != nullptr && !visible->visible) {
            continue;
        }
        glm::dmat4 relative = world.matrix;
        relative[3] -= glm::dvec4(origin, 0.0);
        RenderItem item;
        item.mesh = renderer.mesh;
        item.material = renderer.material;
        item.world_transform = glm::mat4(relative);
        item.bounds = Impl::transformBounds(renderer.local_bounds, relative);
        item.layer_mask = renderer.layer_mask;
        item.sort_key = renderer.sort_key;
        out.push_back(item);
    }
}

void TransformSystem::update(Scene& scene) {
    scene.updateWorldTransforms();
}

void RenderItemSystem::extract(const Scene& scene,
                               std::vector<RenderItem>& out,
                               const glm::dvec3& origin) {
    scene.extractRenderItems(out, origin);
}

}  // namespace loom::scene
