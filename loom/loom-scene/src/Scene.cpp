#include <loom_ext/scene/Scene.h>

#include <entt/entt.hpp>

#include <string>
#include <unordered_map>
#include <utility>

namespace loom::scene {
namespace {

entt::entity toEntt(Entity entity) noexcept {
    return static_cast<entt::entity>(entity);
}

Entity fromEntt(entt::entity entity) noexcept {
    return static_cast<Entity>(entity);
}

SceneError makeError(SceneErrorCode code, std::string message) {
    return SceneError{code, std::move(message)};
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
        return true;
    }

    std::vector<Entity> childrenOf(entt::entity entity) const {
        std::vector<Entity> result;
        for (auto [child, parent] : registry.view<const Parent>().each()) {
            if (parent.entity == fromEntt(entity)) {
                result.push_back(fromEntt(child));
            }
        }
        return result;
    }

    bool effectiveVisible(entt::entity entity) const {
        entt::entity current = entity;
        const std::size_t limit = registry.view<Parent>().size() + 1;
        for (std::size_t guard = 0; guard <= limit; ++guard) {
            const Visible* visible = registry.try_get<Visible>(current);
            if (visible != nullptr && !visible->visible) {
                return false;
            }
            const Parent* parent = registry.try_get<Parent>(current);
            if (parent == nullptr ||
                !registry.valid(toEntt(parent->entity))) {
                return true;
            }
            current = toEntt(parent->entity);
        }
        return true;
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

Entity Scene::create(Entity parent_entity) {
    if (parent_entity != kInvalidEntity &&
        !impl_->registry.valid(toEntt(parent_entity))) {
        return kInvalidEntity;
    }
    const entt::entity entity = impl_->registry.create();
    impl_->registry.emplace<Transform>(entity);
    impl_->registry.emplace<WorldTransform>(entity);
    impl_->registry.emplace<Visible>(entity);
    if (parent_entity != kInvalidEntity) {
        if (!setParent(fromEntt(entity), parent_entity)) {
            impl_->registry.destroy(entity);
            return kInvalidEntity;
        }
    }
    return fromEntt(entity);
}

Entity Scene::createChild(Entity parent_entity) {
    return create(parent_entity);
}

void Scene::destroy(Entity entity) {
    if (!impl_->registry.valid(toEntt(entity))) {
        return;
    }
    const entt::entity node = toEntt(entity);
    for (const Entity child : impl_->childrenOf(node)) {
        impl_->registry.remove<Parent>(toEntt(child));
    }
    impl_->registry.destroy(node);
}

bool Scene::alive(Entity entity) const noexcept {
    return impl_->registry.valid(toEntt(entity));
}

Expected<void, SceneError> Scene::setParent(Entity entity,
                                             Entity parent_entity) {
    if (!impl_->registry.valid(toEntt(entity))) {
        return makeError(SceneErrorCode::InvalidEntity,
                         "entity does not exist");
    }
    if (parent_entity != kInvalidEntity &&
        !impl_->registry.valid(toEntt(parent_entity))) {
        return makeError(SceneErrorCode::InvalidParent,
                         "parent entity does not exist");
    }
    if (entity == parent_entity) {
        return makeError(SceneErrorCode::ParentCycle,
                         "entity cannot parent itself");
    }
    if (parent_entity == kInvalidEntity) {
        impl_->registry.remove<Parent>(toEntt(entity));
        return {};
    }
    if (impl_->isAncestor(toEntt(entity), toEntt(parent_entity))) {
        return makeError(SceneErrorCode::ParentCycle,
                         "parent relationship would create a cycle");
    }
    impl_->registry.emplace_or_replace<Parent>(toEntt(entity),
                                               Parent{parent_entity});
    return {};
}

Entity Scene::parent(Entity entity) const noexcept {
    if (!impl_->registry.valid(toEntt(entity))) {
        return kInvalidEntity;
    }
    const Parent* parent = impl_->registry.try_get<Parent>(toEntt(entity));
    return parent != nullptr ? parent->entity : kInvalidEntity;
}

std::vector<Entity> Scene::children(Entity entity) const {
    if (!impl_->registry.valid(toEntt(entity))) {
        return {};
    }
    return impl_->childrenOf(toEntt(entity));
}

std::size_t Scene::childCount(Entity entity) const {
    return children(entity).size();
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

Transform* Scene::transform(Entity entity) noexcept {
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

const MeshRenderer* Scene::meshRenderer(Entity entity) const noexcept {
    return impl_->registry.valid(toEntt(entity))
               ? impl_->registry.try_get<MeshRenderer>(toEntt(entity))
               : nullptr;
}

MeshRenderer* Scene::meshRenderer(Entity entity) noexcept {
    return impl_->registry.valid(toEntt(entity))
               ? impl_->registry.try_get<MeshRenderer>(toEntt(entity))
               : nullptr;
}

void Scene::removeMeshRenderer(Entity entity) {
    if (impl_->registry.valid(toEntt(entity))) {
        impl_->registry.remove<MeshRenderer>(toEntt(entity));
    }
}

void Scene::setVisible(Entity entity, bool visible) {
    if (impl_->registry.valid(toEntt(entity))) {
        impl_->registry.emplace_or_replace<Visible>(toEntt(entity),
                                                    Visible{visible});
    }
}

bool Scene::visible(Entity entity) const noexcept {
    if (!impl_->registry.valid(toEntt(entity))) {
        return false;
    }
    const Visible* visible = impl_->registry.try_get<Visible>(toEntt(entity));
    return visible == nullptr || visible->visible;
}

bool Scene::effectiveVisible(Entity entity) const noexcept {
    return impl_->registry.valid(toEntt(entity))
               ? impl_->effectiveVisible(toEntt(entity))
               : false;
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
                               const glm::dvec3& origin,
                               const RenderItemFilter& filter) const {
    for (auto [entity, renderer, world] :
         impl_->registry.view<const MeshRenderer,
                              const WorldTransform>().each()) {
        if (!filter.include_hidden &&
            !impl_->effectiveVisible(entity)) {
            continue;
        }
        if (filter.use_layer_mask &&
            (renderer.layer_mask & filter.layer_mask) == 0) {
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
                               const glm::dvec3& origin,
                               const RenderItemFilter& filter) {
    scene.extractRenderItems(out, origin, filter);
}

}  // namespace loom::scene

