#pragma once

#include <loom/Export.h>

#include <loom/Error.h>
#include <loom/FrameContext.h>
#include <loom/Material.h>
#include <loom/Mesh.h>
#include <loom/Predef.h>
#include <loom/RenderGraph.h>

#include "MaterialGpuData.h"
#include "MeshGpuData.h"

#include <memory>

namespace loom::detail {

class RenderGraphBackend;

class LOOM_API ResourceFactory {
public:
    static Expected<std::unique_ptr<Mesh>, Error> makeMesh(const MeshData& data);
    static Expected<std::unique_ptr<Material>, Error> makeMaterial(
        const MaterialDesc& desc);
    static void attachMeshGpuData(Mesh& mesh, MeshGpuData data);
    static const MeshGpuData& meshGpuData(const Mesh& mesh);
    static void attachMaterialGpuData(Material& material, MaterialGpuData data);
    static const MaterialGpuData& materialGpuData(const Material& material);
    static MaterialGpuData& materialGpuData(Material& material);
    static FrameContext makeFrameContext(FrameContextState& state);
    static RenderGraph makeRenderGraph(
        SubmitPolicy& submit_policy,
        RenderGraphBackend* backend = nullptr);
    static void rebindSubmitPolicy(RenderGraph& graph,
                                   SubmitPolicy& submit_policy);
};

}  // namespace loom::detail
