#include <loom/Loom.h>
#include <loom/import/Import.h>
#include <loom_ext/geometry/Primitives.h>
#include <loom_ext/text/Text.h>

int main() {
    const auto triangle = loom::geometry::makeTriangle(
        loom::geometry::TriangleOptions{});
    if (!triangle) {
        return 1;
    }
    if (loom::detectImportFormat("asset.obj") != loom::ImportFormat::Obj) {
        return 1;
    }
    loom::text::TextStyle style;
    style.size = 16;
    return style.size == 16 ? 0 : 1;
}
