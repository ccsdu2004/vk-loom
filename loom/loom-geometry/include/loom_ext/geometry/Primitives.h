#pragma once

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

struct GeometryError {
    GeometryErrorCode code;
    std::string        message;
};

struct TriangleOptions {
    bool with_normals = false;
    bool with_texcoords = false;
};

struct QuadOptions {
    float width = 1.0f;
    float depth = 1.0f;
    bool  with_normals = true;
    bool  with_texcoords = true;
};

struct CubeOptions {
    float size = 1.0f;
    bool  with_normals = true;
    bool  with_texcoords = true;
};

struct PlaneOptions {
    float    width = 1.0f;
    float    depth = 1.0f;
    uint32_t segments_x = 1;
    uint32_t segments_z = 1;
    bool     with_normals = true;
    bool     with_texcoords = true;
    bool     with_tangents = false;
};

struct CircleOptions {
    float    radius = 0.5f;
    uint32_t segments = 32;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

struct EllipseOptions {
    float    radius_x = 0.5f;
    float    radius_z = 0.5f;
    uint32_t segments = 32;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

struct SphereOptions {
    float    radius = 0.5f;
    uint32_t segments = 32;
    uint32_t rings = 16;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

struct CylinderOptions {
    float    radius = 0.5f;
    float    height = 1.0f;
    uint32_t segments = 32;
    bool     caps = true;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

struct ConeOptions {
    float    radius = 0.5f;
    float    height = 1.0f;
    uint32_t segments = 32;
    bool     caps = true;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

struct TorusOptions {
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

Expected<MeshData, GeometryError> makeTriangle(
    const TriangleOptions& options = {});
Expected<MeshData, GeometryError> makeQuad(const QuadOptions& options = {});
Expected<MeshData, GeometryError> makeCube(const CubeOptions& options = {});
Expected<MeshData, GeometryError> makePlane(const PlaneOptions& options = {});
Expected<MeshData, GeometryError> makeCircle(const CircleOptions& options = {});
Expected<MeshData, GeometryError> makeEllipse(
    const EllipseOptions& options = {});
Expected<MeshData, GeometryError> makeSphere(const SphereOptions& options = {});
Expected<MeshData, GeometryError> makeCylinder(
    const CylinderOptions& options = {});
Expected<MeshData, GeometryError> makeCone(const ConeOptions& options = {});
Expected<MeshData, GeometryError> makeTorus(const TorusOptions& options = {});

PrimitiveType primitiveType(const PrimitiveSpec& spec);
Expected<MeshData, GeometryError> makePrimitive(const PrimitiveSpec& spec);

}  // namespace loom::geometry
