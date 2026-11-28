#pragma once

#include <loom_ext/Export.h>

#include <loom/MeshData.h>

#include <cstdint>
#include <string>
#include <variant>

namespace loom::geometry {

enum class GeometryErrorCode : uint8_t {
    InvalidSize,
    InvalidWidth,
    InvalidDepth,
    InvalidRadius,
    InvalidRadiusX,
    InvalidRadiusZ,
    InvalidHeight,
    InvalidSegments,
    InvalidSegmentsX,
    InvalidSegmentsZ,
    InvalidRings,
    InvalidMajorSegments,
    InvalidMinorSegments,
    InvalidMajorRadius,
    InvalidMinorRadius,
    MeshValidationFailed,
};

struct LOOM_GEOMETRY_API GeometryError {
    GeometryErrorCode code;
    std::string        message;
};

struct LOOM_GEOMETRY_API TriangleOptions {
    bool with_normals = false;
    bool with_texcoords = false;
};

struct LOOM_GEOMETRY_API QuadOptions {
    float width = 1.0f;
    float depth = 1.0f;
    bool  with_normals = true;
    bool  with_texcoords = true;
};

struct LOOM_GEOMETRY_API CubeOptions {
    float size = 1.0f;
    bool  with_normals = true;
    bool  with_texcoords = true;
};

struct LOOM_GEOMETRY_API PlaneOptions {
    float    width = 1.0f;
    float    depth = 1.0f;
    uint32_t segments_x = 1;
    uint32_t segments_z = 1;
    bool     with_normals = true;
    bool     with_texcoords = true;
    bool     with_tangents = false;
};

struct LOOM_GEOMETRY_API CircleOptions {
    float    radius = 0.5f;
    uint32_t segments = 32;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

struct LOOM_GEOMETRY_API EllipseOptions {
    float    radius_x = 0.5f;
    float    radius_z = 0.5f;
    uint32_t segments = 32;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

struct LOOM_GEOMETRY_API SphereOptions {
    float    radius = 0.5f;
    uint32_t segments = 32;
    uint32_t rings = 16;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

struct LOOM_GEOMETRY_API CylinderOptions {
    float    radius = 0.5f;
    float    height = 1.0f;
    uint32_t segments = 32;
    bool     caps = true;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

struct LOOM_GEOMETRY_API ConeOptions {
    float    radius = 0.5f;
    float    height = 1.0f;
    uint32_t segments = 32;
    bool     caps = true;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

struct LOOM_GEOMETRY_API TorusOptions {
    float    major_radius = 0.5f;
    float    minor_radius = 0.2f;
    uint32_t major_segments = 48;
    uint32_t minor_segments = 24;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

enum class PrimitiveType : uint8_t {
    Triangle,
    Quad,
    Cube,
    Plane,
    Circle,
    Ellipse,
    Sphere,
    Cylinder,
    Cone,
    Torus,
};

using PrimitiveSpec =
    std::variant<TriangleOptions, QuadOptions, CubeOptions, PlaneOptions,
                 CircleOptions, EllipseOptions, SphereOptions, CylinderOptions,
                 ConeOptions, TorusOptions>;

LOOM_GEOMETRY_API Expected<MeshData, GeometryError> makeTriangle(
    const TriangleOptions& options = {});
LOOM_GEOMETRY_API Expected<MeshData, GeometryError> makeQuad(const QuadOptions& options = {});
LOOM_GEOMETRY_API Expected<MeshData, GeometryError> makeCube(const CubeOptions& options = {});
LOOM_GEOMETRY_API Expected<MeshData, GeometryError> makePlane(const PlaneOptions& options = {});
LOOM_GEOMETRY_API Expected<MeshData, GeometryError> makeCircle(const CircleOptions& options = {});
LOOM_GEOMETRY_API Expected<MeshData, GeometryError> makeEllipse(
    const EllipseOptions& options = {});
LOOM_GEOMETRY_API Expected<MeshData, GeometryError> makeSphere(const SphereOptions& options = {});
LOOM_GEOMETRY_API Expected<MeshData, GeometryError> makeCylinder(
    const CylinderOptions& options = {});
LOOM_GEOMETRY_API Expected<MeshData, GeometryError> makeCone(const ConeOptions& options = {});
LOOM_GEOMETRY_API Expected<MeshData, GeometryError> makeTorus(const TorusOptions& options = {});

LOOM_GEOMETRY_API PrimitiveType primitiveType(const PrimitiveSpec& spec);
LOOM_GEOMETRY_API Expected<MeshData, GeometryError> makePrimitive(const PrimitiveSpec& spec);

}  // namespace loom::geometry
