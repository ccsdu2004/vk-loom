#pragma once

#include <glm/glm.hpp>

#include <loom_ext/Export.h>

#include <cstdint>
#include <vector>

namespace loom::manipulator {

struct LOOM_MANIPULATOR_API GizmoLine {
    glm::vec3 start{0.0f};
    glm::vec3 end{0.0f};
    glm::vec4 color{1.0f};
};

struct LOOM_MANIPULATOR_API GizmoGeometry {
    std::vector<GizmoLine> lines;

    void addLine(const glm::vec3& start, const glm::vec3& end,
                 const glm::vec4& color);
    void append(const GizmoGeometry& other);
};

LOOM_MANIPULATOR_API GizmoGeometry makeTranslateGizmo(
    double size = 1.0, const glm::dvec3& origin = glm::dvec3(0.0));
LOOM_MANIPULATOR_API GizmoGeometry makeRotateGizmo(
    double size = 1.0, const glm::dvec3& origin = glm::dvec3(0.0),
    uint32_t segments = 64);
LOOM_MANIPULATOR_API GizmoGeometry makeScaleGizmo(
    double size = 1.0, const glm::dvec3& origin = glm::dvec3(0.0));
LOOM_MANIPULATOR_API GizmoGeometry makeUniformScaleGizmo(
    double size = 1.0, const glm::dvec3& origin = glm::dvec3(0.0));

}  // namespace loom::manipulator

