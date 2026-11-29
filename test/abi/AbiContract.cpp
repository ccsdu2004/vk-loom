#include <loom/Loom.h>

#include <cstdio>

// Frozen layouts for the published core ABI. These types are value types
// exposed in public headers, so changing their size or alignment is an ABI
// break. Bump the version and update this table together with an ADR.
// STL-containing types differ between debug and release iterator settings,
// so the baseline is recorded per configuration.
#define LOOM_ABI_ASSERT(T, SIZE, ALIGN) \
    static_assert(sizeof(T) == SIZE, #T " size changed"); \
    static_assert(alignof(T) == ALIGN, #T " alignment changed")

LOOM_ABI_ASSERT(loom::BoundingBox, 24, 4);
LOOM_ABI_ASSERT(loom::VertexAttribute, 12, 4);
LOOM_ABI_ASSERT(loom::Profile, 64, 8);
LOOM_ABI_ASSERT(loom::TextureDesc, 28, 4);
LOOM_ABI_ASSERT(loom::DepthDesc, 16, 4);
LOOM_ABI_ASSERT(loom::BufferDesc, 16, 8);
LOOM_ABI_ASSERT(loom::RenderItem, 144, 8);
LOOM_ABI_ASSERT(loom::Rect2D, 16, 4);
LOOM_ABI_ASSERT(loom::Viewport, 24, 4);
LOOM_ABI_ASSERT(loom::FrameParams, 144, 4);

#ifdef NDEBUG
LOOM_ABI_ASSERT(loom::VertexLayout, 40, 8);
LOOM_ABI_ASSERT(loom::MeshData, 112, 8);
LOOM_ABI_ASSERT(loom::WindowDesc, 48, 8);
LOOM_ABI_ASSERT(loom::MaterialDesc, 480, 8);
#else
LOOM_ABI_ASSERT(loom::VertexLayout, 48, 8);
LOOM_ABI_ASSERT(loom::MeshData, 136, 8);
LOOM_ABI_ASSERT(loom::WindowDesc, 56, 8);
LOOM_ABI_ASSERT(loom::MaterialDesc, 600, 8);
#endif

#undef LOOM_ABI_ASSERT

int main() {
    std::printf("abi_contract: published value layouts match baseline\n");
    return 0;
}
