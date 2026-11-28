#pragma once

#include <loom/Export.h>

#include <loom/ResourceHandle.h>

#include <cstdint>
#include <functional>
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

class LOOM_API QueryPool {
public:
    QueryPool() = default;

    explicit QueryPool(std::string name) : name_(std::move(name)) {}

    ~QueryPool() {
        if (destroy_) {
            destroy_();
        }
    }

    QueryPool(const QueryPool&) = delete;
    QueryPool& operator=(const QueryPool&) = delete;

    const std::string& name() const noexcept { return name_; }

    QueryType type() const noexcept { return type_; }
    void setType(QueryType type) noexcept { type_ = type; }

    uint32_t count() const noexcept { return count_; }
    void setCount(uint32_t count) noexcept { count_ = count; }

    uint32_t valuesPerQuery() const noexcept { return values_per_query_; }
    void setValuesPerQuery(uint32_t count) noexcept {
        values_per_query_ = count;
    }

    void* nativeHandle() const noexcept { return native_; }
    void setNativeHandle(void* native) noexcept { native_ = native; }

    void setDestroy(std::function<void()> destroy) {
        destroy_ = std::move(destroy);
    }

private:
    std::string           name_;
    QueryType             type_ = QueryType::Occlusion;
    uint32_t              count_ = 0;
    uint32_t              values_per_query_ = 1;
    void*                 native_ = nullptr;
    std::function<void()> destroy_;
};

}  // namespace loom
