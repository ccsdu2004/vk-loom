#include <loom_ext/manipulator/DraggerRegistry.h>

#include <loom_ext/manipulator/Draggers.h>

namespace loom::manipulator {

DraggerRegistry::DraggerRegistry() {
    add("translate_x", [] {
        return std::make_unique<TranslateAxisDragger>(
            glm::dvec3(1.0, 0.0, 0.0));
    });
    add("translate_y", [] {
        return std::make_unique<TranslateAxisDragger>(
            glm::dvec3(0.0, 1.0, 0.0));
    });
    add("translate_z", [] {
        return std::make_unique<TranslateAxisDragger>(
            glm::dvec3(0.0, 0.0, 1.0));
    });
    add("translate_xy", [] {
        return std::make_unique<TranslatePlaneDragger>(
            glm::dvec3(0.0, 0.0, 1.0));
    });
    add("translate_yz", [] {
        return std::make_unique<TranslatePlaneDragger>(
            glm::dvec3(1.0, 0.0, 0.0));
    });
    add("translate_zx", [] {
        return std::make_unique<TranslatePlaneDragger>(
            glm::dvec3(0.0, 1.0, 0.0));
    });
    add("rotate_x", [] {
        return std::make_unique<RotateRingDragger>(
            glm::dvec3(1.0, 0.0, 0.0));
    });
    add("rotate_y", [] {
        return std::make_unique<RotateRingDragger>(
            glm::dvec3(0.0, 1.0, 0.0));
    });
    add("rotate_z", [] {
        return std::make_unique<RotateRingDragger>(
            glm::dvec3(0.0, 0.0, 1.0));
    });
    add("scale_x", [] {
        return std::make_unique<ScaleAxisDragger>(
            glm::dvec3(1.0, 0.0, 0.0));
    });
    add("scale_y", [] {
        return std::make_unique<ScaleAxisDragger>(
            glm::dvec3(0.0, 1.0, 0.0));
    });
    add("scale_z", [] {
        return std::make_unique<ScaleAxisDragger>(
            glm::dvec3(0.0, 0.0, 1.0));
    });
    add("scale_uniform", [] {
        return std::make_unique<UniformScaleDragger>();
    });
    add("free_translate", [] {
        return std::make_unique<FreeTranslateDragger>();
    });
}

void DraggerRegistry::add(std::string name, Factory factory) {
    if (!name.empty() && factory) {
        factories_[std::move(name)] = std::move(factory);
    }
}

bool DraggerRegistry::contains(std::string_view name) const {
    return factories_.find(std::string(name)) != factories_.end();
}

std::unique_ptr<Dragger> DraggerRegistry::create(
    std::string_view name) const {
    const auto it = factories_.find(std::string(name));
    return it == factories_.end() ? nullptr : it->second();
}

DraggerRegistry& DraggerRegistry::builtins() {
    static DraggerRegistry registry;
    return registry;
}

}  // namespace loom::manipulator

