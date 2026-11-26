#include <loom_ext/scene/Scene.h>

#include <entt/entt.hpp>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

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

struct SceneChildren {
    std::vector<Entity> children;
};

struct DirtyTransform {
    bool queued = true;
};

struct VisibilityState {
    bool effective = true;
};

}  // namespace

struct Scene::Impl {
    entt::registry registry;
    std::vector<Entity> dirty_roots_;

    std::vector<Entity> childrenOf(Entity entity) const {
        if (!registry.valid(toEntt(entity))) {
            return {};
        }
        const SceneChildren* children =
            registry.try_get<SceneChildren>(toEntt(entity));
        return children != nullptr ? children->children : std::vector<Entity>{};
    }

    void addChild(Entity parent_entity, Entity child) {
        if (!registry.valid(toEntt(parent_entity))) {
            return;
        }
        SceneChildren& children =
            registry.get_or_emplace<SceneChildren>(toEntt(parent_entity));
        if (std::find(children.children.begin(), children.children.end(),
                      child) == children.children.end()) {
            children.children.push_back(child);
        }
    }

    void removeChild(Entity parent_entity, Entity child) {
        if (!registry.valid(toEntt(parent_entity))) {
            return;
        }
        SceneChildren* children =
            registry.try_get<SceneChildren>(toEntt(parent_entity));
        if (children == nullptr) {
            return;
        }
        children->children.erase(
            std::remove(children->children.begin(), children->children.end(),
                        child),
            children->children.end());
    }

    void markDirty(Entity entity) {
        if (!registry.valid(toEntt(entity))) {
            return;
        }
        DirtyTransform* dirty =
            registry.try_get<DirtyTransform>(toEntt(entity));
        if (dirty == nullptr) {
            dirty = &registry.emplace<DirtyTransform>(toEntt(entity));
        }
        if (!dirty->queued) {
            dirty->queued = true;
            dirty_roots_.push_back(entity);
        }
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

    bool effectiveVisible(entt::entity entity) const {
        const VisibilityState* state =
            registry.try_get<VisibilityState>(entity);
        if (state != nullptr) {
            return state->effective;
        }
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

    void refreshVisibility(Entity entity, bool parent_effective) {
        if (!registry.valid(toEntt(entity))) {
            return;
        }
        const Visible* visible = registry.try_get<Visible>(toEntt(entity));
        const bool own_visible =
            visible == nullptr || visible->visible;
        const bool effective = own_visible && parent_effective;
        registry.emplace_or_replace<VisibilityState>(
            toEntt(entity), VisibilityState{effective});
        const SceneChildren* children =
            registry.try_get<SceneChildren>(toEntt(entity));
        if (children != nullptr) {
            for (const Entity child : children->children) {
                refreshVisibility(child, effective);
            }
        }
    }

    void updateSubtree(Entity entity, const glm::dmat4& parent_world) {
        if (!registry.valid(toEntt(entity))) {
            return;
        }
        const Transform* transform =
            registry.try_get<Transform>(toEntt(entity));
        const glm::dmat4 local =
            transform != nullptr ? transform->matrix() : glm::dmat4(1.0);
        const glm::dmat4 world = parent_world * local;
        registry.emplace_or_replace<WorldTransform>(
            toEntt(entity), WorldTransform{world});
        if (DirtyTransform* dirty =
                registry.try_get<DirtyTransform>(toEntt(entity))) {
            dirty->queued = false;
        }
        const SceneChildren* children =
            registry.try_get<SceneChildren>(toEntt(entity));
        if (children != nullptr) {
            for (const Entity child : children->children) {
                updateSubtree(child, world);
            }
        }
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
    impl_->registry.emplace<SceneChildren>(entity);
    impl_->registry.emplace<DirtyTransform>(entity);
    impl_->registry.emplace<VisibilityState>(entity);
    impl_->dirty_roots_.push_back(fromEntt(entity));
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
    if (const Parent* parent = impl_->registry.try_get<Parent>(node)) {
        impl_->removeChild(parent->entity, entity);
    }
    if (const SceneChildren* children =
            impl_->registry.try_get<SceneChildren>(node)) {
        const std::vector<Entity> detached = children->children;
        for (const Entity child : detached) {
            impl_->registry.remove<Parent>(toEntt(child));
            impl_->markDirty(child);
            impl_->refreshVisibility(child, true);
        }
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
    if (parent_entity != kInvalidEntity &&
        impl_->isAncestor(toEntt(entity), toEntt(parent_entity))) {
        return makeError(SceneErrorCode::ParentCycle,
                         "parent relationship would create a cycle");
    }

    if (const Parent* old_parent =
            impl_->registry.try_get<Parent>(toEntt(entity))) {
        impl_->removeChild(old_parent->entity, entity);
    }
    if (parent_entity == kInvalidEntity) {
        impl_->registry.remove<Parent>(toEntt(entity));
    } else {
        impl_->registry.emplace_or_replace<Parent>(toEntt(entity),
                                                   Parent{parent_entity});
        impl_->addChild(parent_entity, entity);
    }
    impl_->markDirty(entity);
    const bool parent_effective =
        parent_entity != kInvalidEntity
            ? impl_->effectiveVisible(toEntt(parent_entity))
            : true;
    impl_->refreshVisibility(entity, parent_effective);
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
    return impl_->childrenOf(entity);
}

std::size_t Scene::childCount(Entity entity) const {
    if (!impl_->registry.valid(toEntt(entity))) {
        return 0;
    }
    const SceneChildren* children =
        impl_->registry.try_get<SceneChildren>(toEntt(entity));
    return children != nullptr ? children->children.size() : 0;
}

void Scene::setTransform(Entity entity, const Transform& transform) {
    if (impl_->registry.valid(toEntt(entity))) {
        impl_->registry.emplace_or_replace<Transform>(toEntt(entity),
                                                      transform);
        impl_->markDirty(entity);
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
        const bool parent_effective =
            parent(entity) != kInvalidEntity
                ? impl_->effectiveVisible(toEntt(parent(entity)))
                : true;
        impl_->refreshVisibility(entity, parent_effective);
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
    std::vector<Entity> roots = std::move(impl_->dirty_roots_);
    impl_->dirty_roots_.clear();
    for (const Entity entity : roots) {
        if (!impl_->registry.valid(toEntt(entity))) {
            continue;
        }
        DirtyTransform* dirty =
            impl_->registry.try_get<DirtyTransform>(toEntt(entity));
        if (dirty != nullptr && !dirty->queued) {
            continue;
        }
        glm::dmat4 parent_world(1.0);
        if (const Parent* parent =
                impl_->registry.try_get<Parent>(toEntt(entity))) {
            if (impl_->registry.valid(toEntt(parent->entity))) {
                if (const WorldTransform* parent_transform =
                        impl_->registry.try_get<WorldTransform>(
                            toEntt(parent->entity))) {
                    parent_world = parent_transform->matrix;
                }
            }
        }
        impl_->updateSubtree(entity, parent_world);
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
    const auto view = impl_->registry.view<const MeshRenderer,
                                           const WorldTransform>();
    out.reserve(out.size() + view.size_hint());
    for (auto [entity, renderer, world] : view.each()) {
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

