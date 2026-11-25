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
    style.bold = true;
    loom::text::TextLine line{"Loom", 16, glm::vec4(1.0f), style};
    return line.size == 16 && line.style.bold ? 0 : 1;
}
