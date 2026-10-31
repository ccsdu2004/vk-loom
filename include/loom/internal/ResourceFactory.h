#pragma once

#include <loom/Error.h>
#include <loom/Material.h>
#include <loom/Mesh.h>
#include <loom/Predef.h>

#include <memory>

namespace loom::detail {

class ResourceFactory {
public:
    static Expected<std::unique_ptr<Mesh>, Error> makeMesh(const MeshData& data);
    static Expected<std::unique_ptr<Material>, Error> makeMaterial(
        const MaterialDesc& desc);
};

}  // namespace loom::detail
