#pragma once

#include <loom_ext/Export.h>

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace loom::world {

struct LOOM_WORLD_API HeightField {
    glm::dvec3          origin{0.0};
    double              spacing = 1.0;
    uint32_t            width = 0;
    uint32_t            depth = 0;
    std::vector<double> heights;

    bool valid() const noexcept;

    template <typename Function>
    static HeightField generate(const glm::dvec3& origin, double spacing,
                                uint32_t width, uint32_t depth,
                                Function&& function) {
        HeightField field;
        field.origin = origin;
        field.spacing = spacing;
        field.width = width;
        field.depth = depth;
        field.heights.resize(static_cast<std::size_t>(width) * depth);
        for (uint32_t z = 0; z < depth; ++z) {
            for (uint32_t x = 0; x < width; ++x) {
                const double wx = origin.x + static_cast<double>(x) * spacing;
                const double wz = origin.z + static_cast<double>(z) * spacing;
                field.heights[static_cast<std::size_t>(z) * width + x] =
                    function(wx, wz);
            }
        }
        return field;
    }

    double heightAt(double x, double z) const noexcept;

    glm::dvec3 normalAt(double x, double z) const noexcept;
};

}  // namespace loom::world
