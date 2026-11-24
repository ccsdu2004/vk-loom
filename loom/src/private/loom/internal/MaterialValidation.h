#pragma once

#include <loom/Error.h>
#include <loom/Material.h>

namespace loom::detail {

Expected<void, Error> validateMaterialDesc(const MaterialDesc& desc);

}  // namespace loom::detail
