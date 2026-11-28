#include <loom/Loom.h>

#include <string>

int main() {
    loom::WindowDesc window{};
    window.title = "abi consumer";
    window.width = 320;
    window.height = 200;

    const loom::Profile profile = loom::Profile::Simple();
    loom::TextureDesc texture{};
    texture.width = 4;
    texture.height = 4;

    const loom::BoundingBox bounds{{0.0f, 0.0f, 0.0f},
                                   {1.0f, 1.0f, 1.0f}};
    return window.width == 320 && window.height == 200 &&
                   texture.width == 4 && bounds.isValid()
               ? 0
               : 1;
}