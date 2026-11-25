#include <loom_ext/manipulator/GizmoGeometry.h>

#include <algorithm>
#include <cmath>

namespace loom::manipulator {
namespace {

constexpr glm::vec4 kAxisX(0.95f, 0.25f, 0.25f, 1.0f);
constexpr glm::vec4 kAxisY(0.35f, 0.9f, 0.35f, 1.0f);
constexpr glm::vec4 kAxisZ(0.3f, 0.55f, 1.0f, 1.0f);

void appendCircle(GizmoGeometry& geometry, const glm::dvec3& origin,
                  const glm::dvec3& axis, double radius, uint32_t segments,
                  const glm::vec4& color) {
    if (segments < 3) {
        return;
    }
    const glm::dvec3 a = glm::normalize(axis);
    const glm::dvec3 helper =
        std::abs(a.y) < 0.99 ? glm::dvec3(0.0, 1.0, 0.0)
                             : glm::dvec3(1.0, 0.0, 0.0);
    const glm::dvec3 tangent = glm::normalize(glm::cross(helper, a));
    const glm::dvec3 bitangent = glm::cross(a, tangent);
    glm::dvec3 previous =
        origin + tangent * radius;
    for (uint32_t index = 1; index <= segments; ++index) {
        const double angle =
            6.283185307179586 * static_cast<double>(index) / segments;
        const glm::dvec3 current =
            origin + (tangent * std::cos(angle) +
                      bitangent * std::sin(angle)) *
                         radius;
        geometry.addLine(glm::vec3(previous), glm::vec3(current), color);
        previous = current;
    }
}

void appendBox(GizmoGeometry& geometry, const glm::dvec3& center,
               double half_size, const glm::vec4& color) {
    const glm::dvec3 h(half_size);
    const glm::dvec3 corners[8] = {
        center + glm::dvec3(-h.x, -h.y, -h.z),
        center + glm::dvec3(h.x, -h.y, -h.z),
        center + glm::dvec3(h.x, h.y, -h.z),
        center + glm::dvec3(-h.x, h.y, -h.z),
        center + glm::dvec3(-h.x, -h.y, h.z),
        center + glm::dvec3(h.x, -h.y, h.z),
        center + glm::dvec3(h.x, h.y, h.z),
        center + glm::dvec3(-h.x, h.y, h.z),
    };
    const int edges[12][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
        {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7},
    };
    for (const auto& edge : edges) {
        geometry.addLine(glm::vec3(corners[edge[0]]),
                         glm::vec3(corners[edge[1]]), color);
    }
}

}  // namespace

void GizmoGeometry::addLine(const glm::vec3& start, const glm::vec3& end,
                            const glm::vec4& color) {
    lines.push_back({start, end, color});
}

void GizmoGeometry::append(const GizmoGeometry& other) {
    lines.insert(lines.end(), other.lines.begin(), other.lines.end());
}

GizmoGeometry makeTranslateGizmo(double size, const glm::dvec3& origin) {
    GizmoGeometry geometry;
    const double length = std::max(0.001, size);
    geometry.addLine(glm::vec3(origin),
                     glm::vec3(origin + glm::dvec3(length, 0.0, 0.0)),
                     kAxisX);
    geometry.addLine(glm::vec3(origin),
                     glm::vec3(origin + glm::dvec3(0.0, length, 0.0)),
                     kAxisY);
    geometry.addLine(glm::vec3(origin),
                     glm::vec3(origin + glm::dvec3(0.0, 0.0, length)),
                     kAxisZ);
    const double plane = length * 0.3;
    geometry.addLine(glm::vec3(origin + glm::dvec3(0.0, plane, plane)),
                     glm::vec3(origin + glm::dvec3(plane, plane, plane)),
                     kAxisX);
    geometry.addLine(glm::vec3(origin + glm::dvec3(plane, 0.0, plane)),
                     glm::vec3(origin + glm::dvec3(plane, plane, plane)),
                     kAxisY);
    geometry.addLine(glm::vec3(origin + glm::dvec3(plane, plane, 0.0)),
                     glm::vec3(origin + glm::dvec3(plane, plane, plane)),
                     kAxisZ);
    return geometry;
}

GizmoGeometry makeRotateGizmo(double size, const glm::dvec3& origin,
                              uint32_t segments) {
    GizmoGeometry geometry;
    const double radius = std::max(0.001, size);
    appendCircle(geometry, origin, glm::dvec3(1.0, 0.0, 0.0), radius,
                 segments, kAxisX);
    appendCircle(geometry, origin, glm::dvec3(0.0, 1.0, 0.0), radius,
                 segments, kAxisY);
    appendCircle(geometry, origin, glm::dvec3(0.0, 0.0, 1.0), radius,
                 segments, kAxisZ);
    return geometry;
}

GizmoGeometry makeScaleGizmo(double size, const glm::dvec3& origin) {
    GizmoGeometry geometry = makeTranslateGizmo(size, origin);
    const double tip = std::max(0.001, size) * 0.08;
    const glm::vec4 white(0.9f, 0.9f, 0.9f, 1.0f);
    appendBox(geometry, origin + glm::dvec3(size, 0.0, 0.0), tip, kAxisX);
    appendBox(geometry, origin + glm::dvec3(0.0, size, 0.0), tip, kAxisY);
    appendBox(geometry, origin + glm::dvec3(0.0, 0.0, size), tip, kAxisZ);
    return geometry;
}

GizmoGeometry makeUniformScaleGizmo(double size,
                                    const glm::dvec3& origin) {
    GizmoGeometry geometry;
    appendBox(geometry, origin, std::max(0.001, size) * 0.35,
              glm::vec4(0.9f, 0.9f, 0.9f, 1.0f));
    return geometry;
}

}  // namespace loom::manipulator

