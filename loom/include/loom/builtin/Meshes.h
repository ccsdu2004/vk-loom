#pragma once

#include <loom/MeshData.h>

#include <cstdint>

namespace loom::builtin::meshes {

MeshData triangle();
MeshData cube();

struct CubeOptions {
    float size = 1.0f;
    bool  with_texcoords = true;
};

struct PlaneOptions {
    float    width = 1.0f;
    float    depth = 1.0f;
    uint32_t segments_x = 1;
    uint32_t segments_z = 1;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

struct CircleOptions {
    float    radius = 0.5f;
    uint32_t segments = 32;
};

struct SphereOptions {
    float    radius = 0.5f;
    uint32_t segments = 32;
    uint32_t rings = 16;
    bool     with_texcoords = true;
};

struct CylinderOptions {
    float    radius = 0.5f;
    float    height = 1.0f;
    uint32_t segments = 32;
    bool     caps = true;
    bool     with_texcoords = true;
};

struct ConeOptions {
    float    radius = 0.5f;
    float    height = 1.0f;
    uint32_t segments = 32;
    bool     caps = true;
    bool     with_texcoords = true;
};

MeshData makeCube(const CubeOptions& options = {});
MeshData makePlane(const PlaneOptions& options = {});
MeshData makeCircle(const CircleOptions& options = {});
MeshData makeSphere(const SphereOptions& options = {});
MeshData makeCylinder(const CylinderOptions& options = {});
MeshData makeCone(const ConeOptions& options = {});

// Error-reporting variants of the factories above.
Expected<MeshData, Error> tryMakeCube(const CubeOptions& options = {});
Expected<MeshData, Error> tryMakePlane(const PlaneOptions& options = {});
Expected<MeshData, Error> tryMakeCircle(const CircleOptions& options = {});
Expected<MeshData, Error> tryMakeSphere(const SphereOptions& options = {});
Expected<MeshData, Error> tryMakeCylinder(const CylinderOptions& options = {});
Expected<MeshData, Error> tryMakeCone(const ConeOptions& options = {});

enum class PrimitiveType : uint8_t {
    Triangle,
    Cube,
    Plane,
    Circle,
    Sphere,
    Cylinder,
    Cone,
};

// Unified factory for the built-in primitives. Type-specific options are
// ignored when they do not apply (for example, `rings` for a cube).
struct PrimitiveOptions {
    PrimitiveType type = PrimitiveType::Cube;

    float    width = 1.0f;
    float    depth = 1.0f;
    float    radius = 0.5f;
    float    height = 1.0f;
    uint32_t segments = 32;
    uint32_t rings = 16;
    uint32_t segments_x = 1;
    uint32_t segments_z = 1;
    bool     caps = true;
    bool     with_normals = true;
    bool     with_texcoords = true;
};

MeshData makePrimitive(const PrimitiveOptions& options);
MeshData makePrimitive(PrimitiveType type);
Expected<MeshData, Error> tryMakePrimitive(const PrimitiveOptions& options);
Expected<MeshData, Error> tryMakePrimitive(PrimitiveType type);

}  // namespace loom::builtin::meshes
