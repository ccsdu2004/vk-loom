#pragma once

#include <loom/MeshData.h>

#include <cstdint>

namespace loom::builtin::meshes {

MeshData triangle();
MeshData cube();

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

MeshData makePlane(const PlaneOptions& options = {});
MeshData makeCircle(const CircleOptions& options = {});
MeshData makeSphere(const SphereOptions& options = {});
MeshData makeCylinder(const CylinderOptions& options = {});
MeshData makeCone(const ConeOptions& options = {});

}  // namespace loom::builtin::meshes
