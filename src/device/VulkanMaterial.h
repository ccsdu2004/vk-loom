#pragma once

#include <loom/Error.h>
#include <loom/Material.h>
#include <loom/internal/ResourceFactory.h>

#include <memory>

namespace loom::detail {

class VulkanContext;

Expected<MaterialGpuData, Error> createVulkanMaterial(
    VulkanContext& context, const MaterialDesc& desc,
    std::weak_ptr<VulkanContext> lifetime);

}  // namespace loom::detail
