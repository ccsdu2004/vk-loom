#pragma once

#include <loom/Export.h>

#include <loom/ResourceHandle.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace loom {

enum class QueryType : uint8_t {
    Occlusion,
    PipelineStatistics,
};

struct LOOM_API QueryPoolDesc {
    QueryType type = QueryType::Occlusion;
    uint32_t  count = 1;
};

// Query pool resource. State is hidden behind pimpl so no STL members sit at the
// ABI boundary (see doc/17-LOOM-ABI-POLICY.md §9).
class LOOM_API QueryPool {
public:
    QueryPool();

    explicit QueryPool(std::string name);

    ~QueryPool();

    QueryPool(const QueryPool&) = delete;
    QueryPool& operator=(const QueryPool&) = delete;

    const std::string& name() const noexcept;

    QueryType type() const noexcept;
    void setType(QueryType type) noexcept;

    uint32_t count() const noexcept;
    void setCount(uint32_t count) noexcept;

    uint32_t valuesPerQuery() const noexcept;
    void setValuesPerQuery(uint32_t count) noexcept;

    void* nativeHandle() const noexcept;
    void setNativeHandle(void* native) noexcept;

    void setDestroy(std::function<void()> destroy);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
