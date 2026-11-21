#include <loom/internal/ResourceManager.h>

#include <limits>

namespace loom {

ResourceManager::~ResourceManager() {
    deletion_queue_.process(std::numeric_limits<uint64_t>::max());
}

}  // namespace loom
