#pragma once

#include <loom_ext/scene/Scene.h>

#include <loom_ext/Export.h>
#include <loom_ext/world/Terrain.h>

#include <glm/glm.hpp>

#include <utility>
#include <vector>

namespace loom::world {

class LOOM_WORLD_API World {
public:
    void setHeightField(HeightField field) {
        height_field_ = std::move(field);
    }

    const HeightField& heightField() const noexcept { return height_field_; }

    scene::Scene& scene() noexcept { return scene_; }
    const scene::Scene& scene() const noexcept { return scene_; }

    void extractRenderItems(std::vector<RenderItem>& out,
                            const glm::dvec3& origin) const {
        scene_.extractRenderItems(out, origin);
    }

private:
    HeightField height_field_;
    scene::Scene scene_;
};

}  // namespace loom::world
