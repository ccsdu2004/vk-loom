#include <loom_ext/ui/UiRenderTarget.h>

#include <loom/Renderer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

namespace loom::ui {
namespace {

struct UiVertex {
    Vec2 position;
    Vec2 uv;
    Color color;
};

static_assert(sizeof(UiVertex) == 20, "UI vertex must stay tightly packed");

constexpr std::uint32_t kInitialVertexCapacity = 1u << 16;
constexpr int kCornerSegments = 6;

Vec2 toNdc(float x, float y, float width, float height) {
    return {2.0f * x / width - 1.0f, 2.0f * y / height - 1.0f};
}

bool sameTexture(TextureHandle a, TextureHandle b) {
    return a.get() == b.get();
}

}  // namespace

struct UiRenderTarget::Impl {
    struct Batch {
        std::uint32_t first = 0;
        std::uint32_t count = 0;
        TextureHandle texture;
        Rect clip;
        bool mask = false;
        std::uint32_t stencil_ref = 0;
    };
    struct ClipEntry {
        Rect rect;
        bool stencil = false;
    };

    explicit Impl(loom::Renderer& renderer, std::string shader_dir)
        : renderer(&renderer), shader_dir(std::move(shader_dir)) {
        if (this->shader_dir.empty()) {
#if defined(LOOM_UI_SHADER_DIR)
            this->shader_dir = LOOM_UI_SHADER_DIR;
#endif
        }
        initialize();
    }

    void initialize();

    loom::MaterialOwner* materialFor(TextureHandle texture, int mode);
    void ensureCapacity(std::uint32_t vertex_count);
    void reset();
    void appendQuad(const Rect& rect, const Rect& uv, Color color);
    void appendVertex(const Vec2& point, const Vec2& uv, Color color);
    void appendRoundedRect(const Rect& rect, float corner_radius, Color color,
                           bool mask);
    Batch& appendBatch(TextureHandle texture, bool mask = false);
    void applyTransform(Vec2& point) const;
    Rect clipIntersect(const Rect& a, const Rect& b) const;

    loom::Renderer* renderer = nullptr;
    std::string shader_dir;

    // One material per texture: descriptors are bound once at creation, so
    // recording never updates a descriptor set that a command buffer still
    // has bound (VUID-vkCmdBindDescriptorSets-commandBuffer-recording).
    std::map<std::pair<const void*, int>, loom::MaterialOwner> materials;
    loom::BufferOwner vertex_buffer;
    loom::TextureOwner white_texture;
    loom::VertexLayout layout;
    std::uint32_t vertex_capacity = 0;
    bool ready = false;

    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Vec2 current_size{0.0f, 0.0f};
    Stats stats;

    std::vector<UiVertex> vertices;
    std::vector<Batch> batches;
    std::vector<ClipEntry> clip_stack;
    std::vector<Transform2D> transform_stack;
    Transform2D transform;
    UiResourceRegistry registry;
    bool stencil_enabled = false;
    std::uint32_t stencil_ref = 0;
};

void UiRenderTarget::Impl::initialize() {
    layout.stride = static_cast<std::uint32_t>(sizeof(UiVertex));
    layout.attributes = {
        {0, loom::VertexFormat::FLOAT2,
         static_cast<std::uint32_t>(offsetof(UiVertex, position))},
        {1, loom::VertexFormat::FLOAT2,
         static_cast<std::uint32_t>(offsetof(UiVertex, uv))},
        {2, loom::VertexFormat::UNORM8_4,
         static_cast<std::uint32_t>(offsetof(UiVertex, color))},
    };
    layout.input_rate = loom::VertexInputRate::PerVertex;

    if (renderer == nullptr || shader_dir.empty()) {
        return;
    }

    const std::array<std::byte, 4> white = {
        std::byte{0xFF}, std::byte{0xFF}, std::byte{0xFF}, std::byte{0xFF}};
    loom::TextureDesc white_desc;
    white_desc.format = loom::TextureFormat::RGBA8_UNORM;
    white_desc.width = 1;
    white_desc.height = 1;
    auto created_white =
        renderer->createTexture(white_desc, std::span<const std::byte>(white));
    if (!created_white) {
        return;
    }
    white_texture = std::move(*created_white);

    if (materialFor(white_texture.view(), 0) == nullptr) {
        return;
    }

    vertex_capacity = kInitialVertexCapacity;
    loom::BufferDesc buffer_desc;
    buffer_desc.size_bytes = static_cast<std::size_t>(vertex_capacity) *
                             sizeof(UiVertex);
    auto created_buffer = renderer->createBuffer(buffer_desc);
    if (!created_buffer) {
        return;
    }
    vertex_buffer = std::move(*created_buffer);
    ready = true;
}

loom::MaterialOwner* UiRenderTarget::Impl::materialFor(TextureHandle texture,
                                                       int mode) {
    if (renderer == nullptr || shader_dir.empty() || !texture) {
        return nullptr;
    }
    const auto key = std::make_pair(texture.get(), mode);
    const auto found = materials.find(key);
    if (found != materials.end()) {
        return &found->second;
    }

    loom::MaterialDesc desc{
        .vertex_shader = shader_dir + "/ui.vert.spv",
        .fragment_shader = shader_dir + "/ui.frag.spv",
        .image_views = {{0}},
        .depth_test = false,
        .depth_write = false,
        .blend_mode = loom::BlendMode::AlphaBlend,
        .cull_mode = loom::CullMode::None,
    };
    if (mode == 1) {
        loom::StencilState stencil;
        stencil.compare = loom::CompareOp::Equal;
        stencil.fail = loom::StencilOp::Keep;
        stencil.pass = loom::StencilOp::Keep;
        stencil.depth_fail = loom::StencilOp::Keep;
        stencil.write_mask = 0;
        desc.stencil = stencil;
    } else if (mode == 2) {
        loom::StencilState stencil;
        stencil.compare = loom::CompareOp::Always;
        stencil.fail = loom::StencilOp::Keep;
        stencil.pass = loom::StencilOp::Replace;
        stencil.depth_fail = loom::StencilOp::Keep;
        stencil.write_mask = 0xFF;
        desc.stencil = stencil;
    }

    auto created = renderer->createMaterial(desc);
    if (!created) {
        return nullptr;
    }
    if (auto bound = created->get()->setTexture(0, texture); !bound) {
        return nullptr;
    }
    const auto inserted = materials.emplace(key, std::move(*created));
    return &inserted.first->second;
}

void UiRenderTarget::Impl::ensureCapacity(std::uint32_t vertex_count) {
    if (vertex_count <= vertex_capacity || renderer == nullptr) {
        return;
    }
    std::uint32_t capacity = std::max(vertex_capacity, 1u);
    while (capacity < vertex_count) {
        capacity *= 2u;
    }
    loom::BufferDesc desc;
    desc.size_bytes = static_cast<std::size_t>(capacity) * sizeof(UiVertex);
    auto created = renderer->createBuffer(desc);
    if (!created) {
        return;
    }
    vertex_buffer = std::move(*created);
    vertex_capacity = capacity;
}

void UiRenderTarget::Impl::reset() {
    vertices.clear();
    batches.clear();
    clip_stack.clear();
    transform_stack.clear();
    clip_stack.push_back({{0.0f, 0.0f, static_cast<float>(width),
                          static_cast<float>(height)}, false});
    stencil_ref = 0;
    transform = Transform2D{};
    stats = {};
}

void UiRenderTarget::Impl::appendVertex(const Vec2& point, const Vec2& uv,
                                        Color color) {
    Vec2 transformed = point;
    applyTransform(transformed);
    vertices.push_back(UiVertex{
        toNdc(transformed.x, transformed.y, static_cast<float>(width),
              static_cast<float>(height)),
        uv, color});
}

void UiRenderTarget::Impl::applyTransform(Vec2& point) const {
    point = transform.transformPoint(point);
}

Rect UiRenderTarget::Impl::clipIntersect(const Rect& a, const Rect& b) const {
    return a.intersect(b);
}

void UiRenderTarget::Impl::appendQuad(const Rect& rect, const Rect& uv,
                                      Color color) {
    if (rect.size.x <= 0.0f || rect.size.y <= 0.0f) {
        return;
    }
    const Vec2 uv0 = uv.position;
    const Vec2 uv1{uv.position.x + uv.size.x, uv.position.y + uv.size.y};
    const Vec2 p0{rect.position.x, rect.position.y};
    const Vec2 p1{rect.position.x + rect.size.x, rect.position.y};
    const Vec2 p2{rect.position.x + rect.size.x,
                  rect.position.y + rect.size.y};
    const Vec2 p3{rect.position.x, rect.position.y + rect.size.y};

    appendVertex(p0, uv0, color);
    appendVertex(p1, {uv1.x, uv0.y}, color);
    appendVertex(p2, uv1, color);
    appendVertex(p0, uv0, color);
    appendVertex(p2, uv1, color);
    appendVertex(p3, {uv0.x, uv1.y}, color);
}

UiRenderTarget::Impl::Batch& UiRenderTarget::Impl::appendBatch(
    TextureHandle texture, bool mask) {
    const Rect clip = clip_stack.empty() ? Rect{} : clip_stack.back().rect;
    if (!batches.empty() && batches.back().count > 0) {
        Batch& last = batches.back();
        if (sameTexture(last.texture, texture) && last.mask == mask &&
            last.stencil_ref == stencil_ref &&
            last.clip.position == clip.position && last.clip.size == clip.size) {
            return last;
        }
    }
    Batch batch;
    batch.first = vertices.empty() ? 0u
                                   : static_cast<std::uint32_t>(vertices.size());
    batch.count = 0;
    batch.texture = texture;
    batch.clip = clip;
    batch.mask = mask;
    batch.stencil_ref = stencil_ref;
    batches.push_back(batch);
    return batches.back();
}

UiRenderTarget::UiRenderTarget(loom::Renderer& renderer, std::string shader_dir)
    : impl_(std::make_unique<Impl>(renderer, std::move(shader_dir))) {}

UiRenderTarget::~UiRenderTarget() = default;
UiRenderTarget::UiRenderTarget(UiRenderTarget&&) noexcept = default;
UiRenderTarget& UiRenderTarget::operator=(UiRenderTarget&&) noexcept = default;

bool UiRenderTarget::valid() const noexcept { return impl_->ready; }

void UiRenderTarget::begin(std::uint32_t width, std::uint32_t height) {
    impl_->width = width;
    impl_->height = height;
    impl_->current_size = {static_cast<float>(width), static_cast<float>(height)};
    impl_->reset();
}

Vec2 UiRenderTarget::size() const noexcept { return impl_->current_size; }

const UiRenderTarget::Stats& UiRenderTarget::stats() const noexcept {
    return impl_->stats;
}

UiResourceRegistry& UiRenderTarget::textures() noexcept {
    return impl_->registry;
}

const UiResourceRegistry& UiRenderTarget::textures() const noexcept {
    return impl_->registry;
}

void UiRenderTarget::Impl::appendRoundedRect(const Rect& rect,
                                             float corner_radius,
                                             Color color, bool mask) {
    const TextureHandle texture = white_texture.view();
    if (corner_radius <= 0.0f) {
        auto& batch = appendBatch(texture, mask);
        appendQuad(rect, {{0.0f, 0.0f}, {1.0f, 1.0f}}, color);
        batch.count = static_cast<std::uint32_t>(vertices.size() -
                                                   batch.first);
        return;
    }

    const float radius = std::min(
        {corner_radius, rect.size.x * 0.5f, rect.size.y * 0.5f});
    const Vec2 center{rect.position.x + rect.size.x * 0.5f,
                      rect.position.y + rect.size.y * 0.5f};
    std::array<Vec2, 4 * (kCornerSegments + 1)> outline{};
    std::size_t count = 0;

    const Vec2 corners[4] = {
        {rect.position.x + radius, rect.position.y + radius},
        {rect.position.x + rect.size.x - radius, rect.position.y + radius},
        {rect.position.x + rect.size.x - radius,
         rect.position.y + rect.size.y - radius},
        {rect.position.x + radius, rect.position.y + rect.size.y - radius},
    };
    const float start_angles[4] = {3.14159265f, -1.57079633f, 0.0f,
                                   1.57079633f};
    for (int corner = 0; corner < 4; ++corner) {
        for (int segment = 0; segment <= kCornerSegments; ++segment) {
            const float t = static_cast<float>(segment) /
                            static_cast<float>(kCornerSegments);
            const float angle = start_angles[corner] + t * 1.57079633f;
            outline[count++] = {
                corners[corner].x + std::cos(angle) * radius,
                corners[corner].y + std::sin(angle) * radius};
        }
    }

    auto& batch = appendBatch(texture, mask);
    const Vec2 uv{0.0f, 0.0f};
    for (std::size_t i = 0; i < count; ++i) {
        appendVertex(center, uv, color);
        appendVertex(outline[i], uv, color);
        appendVertex(outline[(i + 1) % count], uv, color);
    }
    batch.count = static_cast<std::uint32_t>(vertices.size() - batch.first);
}

void UiRenderTarget::fillRect(const Rect& rect, Color color,
                              float corner_radius) {
    if (!impl_->ready || rect.size.x <= 0.0f || rect.size.y <= 0.0f) {
        return;
    }
    impl_->appendRoundedRect(rect, corner_radius, color, false);
}

void UiRenderTarget::drawTexture(const Rect& rect, TextureHandle texture,
                                 const Rect& uv, Color tint) {
    if (!impl_->ready) {
        return;
    }
    if (!texture) {
        texture = impl_->white_texture.view();
    }
    auto& batch = impl_->appendBatch(texture);
    impl_->appendQuad(rect, uv, tint);
    batch.count = static_cast<std::uint32_t>(impl_->vertices.size() -
                                               batch.first);
}

void UiRenderTarget::pushClip(const Rect& rect) {
    Rect clip = rect;
    if (!impl_->clip_stack.empty()) {
        clip = impl_->clip_stack.back().rect.intersect(rect);
    }
    impl_->clip_stack.push_back({clip, false});
}

void UiRenderTarget::pushClipRounded(const Rect& rect, float corner_radius) {
    if (!impl_->stencil_enabled || corner_radius <= 0.0f ||
        impl_->stencil_ref >= 15) {
        pushClip(rect);
        return;
    }
    Rect clip = rect;
    if (!impl_->clip_stack.empty()) {
        clip = impl_->clip_stack.back().rect.intersect(rect);
    }
    impl_->clip_stack.push_back({clip, true});
    ++impl_->stencil_ref;
    impl_->appendRoundedRect(rect, corner_radius, Color{0, 0, 0, 0}, true);
}

void UiRenderTarget::popClip() {
    if (impl_->clip_stack.size() <= 1) {
        return;
    }
    if (impl_->clip_stack.back().stencil && impl_->stencil_ref > 0) {
        --impl_->stencil_ref;
    }
    impl_->clip_stack.pop_back();
}

void UiRenderTarget::setStencilEnabled(bool enabled) noexcept {
    impl_->stencil_enabled = enabled;
}

bool UiRenderTarget::stencilEnabled() const noexcept {
    return impl_->stencil_enabled;
}

void UiRenderTarget::pushTransform(const Transform2D& transform) {
    impl_->transform_stack.push_back(impl_->transform);
    Transform2D composed;
    composed.scale_factor = impl_->transform.scale_factor * transform.scale_factor;
    composed.translation =
        impl_->transform.translation +
        impl_->transform.scale_factor * transform.translation;
    impl_->transform = composed;
}

void UiRenderTarget::popTransform() {
    if (!impl_->transform_stack.empty()) {
        impl_->transform = impl_->transform_stack.back();
        impl_->transform_stack.pop_back();
    }
}

TextureHandle UiRenderTarget::resolveTexture(std::string_view key,
                                             Vec2* size) const {
    return impl_->registry.texture(key, size);
}

void UiRenderTarget::end(loom::CommandBuffer& command_buffer) {
    if (!impl_->ready || impl_->vertices.empty() || impl_->batches.empty()) {
        return;
    }
    impl_->ensureCapacity(static_cast<std::uint32_t>(impl_->vertices.size()));
    if (impl_->vertices.size() > impl_->vertex_capacity) {
        impl_->stats.skipped_draws +=
            static_cast<std::uint32_t>(impl_->batches.size());
        return;
    }

    const std::span<const UiVertex> span(impl_->vertices);
    if (auto uploaded = impl_->renderer->updateBuffer(
            impl_->vertex_buffer.view(), std::as_bytes(span));
        !uploaded) {
        impl_->stats.skipped_draws +=
            static_cast<std::uint32_t>(impl_->batches.size());
        return;
    }

    command_buffer.bindVertexBuffer(0, impl_->vertex_buffer.view());
    const Rect viewport{0.0f, 0.0f, static_cast<float>(impl_->width),
                        static_cast<float>(impl_->height)};
    for (const Impl::Batch& batch : impl_->batches) {
        const Rect clip = batch.clip.intersect(viewport);
        if (clip.size.x <= 0.0f || clip.size.y <= 0.0f) {
            impl_->stats.skipped_draws++;
            continue;
        }
        loom::Rect2D scissor;
        scissor.x = static_cast<std::int32_t>(std::floor(clip.position.x));
        scissor.y = static_cast<std::int32_t>(std::floor(clip.position.y));
        scissor.width = static_cast<std::uint32_t>(
            std::ceil(clip.position.x + clip.size.x) - scissor.x);
        scissor.height = static_cast<std::uint32_t>(
            std::ceil(clip.position.y + clip.size.y) - scissor.y);
        command_buffer.setScissor(scissor);

        const int material_mode =
            batch.mask ? 2 : (batch.stencil_ref > 0 ? 1 : 0);
        command_buffer.setStencilReference(batch.stencil_ref);
        loom::MaterialOwner* material =
            impl_->materialFor(batch.texture, material_mode);
        if (material == nullptr) {
            impl_->stats.skipped_draws++;
            continue;
        }
        command_buffer.bindMaterial(material->view(), impl_->layout);
        command_buffer.draw(batch.count, 1, batch.first);
        impl_->stats.draw_calls++;
        impl_->stats.vertices += batch.count;
        if (clip.size.x != viewport.size.x ||
            clip.size.y != viewport.size.y) {
            impl_->stats.clipped_draws++;
        }
    }
}

}  // namespace loom::ui
