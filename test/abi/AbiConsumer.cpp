#include <loom/Loom.h>

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cstdio>
#include <string>

// Minimal external consumer that links the published core ABI and exercises a
// representative slice of it at runtime (value-type construction + exported
// free functions). It stays CPU-only so it runs headless in CI. Together with
// abi_exports (symbol hash) and abi_symbol_regression (no symbol removals) this
// guards the "an older consumer still links and runs against the new library"
// contract.
int main() {
    int failures = 0;

    // Value-type construction (layout-sensitive).
    loom::WindowDesc window{};
    window.title = "abi consumer";
    window.width = 320;
    window.height = 200;
    if (window.width != 320 || window.height != 200) {
        ++failures;
    }

    const loom::Profile profile = loom::Profile::Simple();
    (void)profile;

    loom::TextureDesc texture{};
    texture.width = 4;
    texture.height = 4;
    if (texture.width != 4 || texture.height != 4) {
        ++failures;
    }

    // Exported free functions.
    if (loom::formatSize(loom::VertexFormat::FLOAT3) != 12) {
        ++failures;
    }

    const std::array<glm::vec3, 3> positions = {
        glm::vec3(0.0f, 0.0f, 0.0f),
        glm::vec3(1.0f, 0.0f, 0.0f),
        glm::vec3(0.0f, 1.0f, 0.0f),
    };

    const loom::MeshData mesh = loom::mesh_data::fromPositions(positions);
    if (mesh.vertex_data.empty()) {
        ++failures;
    }

    const auto try_mesh = loom::mesh_data::tryFromPositions(positions);
    if (!try_mesh) {
        ++failures;
    }

    const loom::BoundingBox bounds =
        loom::BoundingBox::fromPositions(positions);
    if (!bounds.isValid()) {
        ++failures;
    }

    const loom::BoundingBox moved = loom::transformBounds(
        bounds, glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 2.0f, 3.0f)));
    if (!moved.isValid()) {
        ++failures;
    }

    // Error / Expected round-trip.
    const loom::Error error{loom::Error::Code::InvalidState, "abi"};
    if (error.code != loom::Error::Code::InvalidState) {
        ++failures;
    }

    std::printf("abi_consumer: %d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
