#include "UiGoldenScenes.h"

#include <CLI/CLI.hpp>

#include <cstdint>
#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    int frames = 1;
    uint32_t size = 128;
    std::string output;
    std::string scene = "primitives";
    CLI::App app{"Loom UI golden scenes"};
    app.add_option("--frames", frames, "Frames to render");
    app.add_option("--size", size, "Square render size");
    app.add_option("--output", output, "PPM output path");
    app.add_option("--scene", scene,
                   "Scene: primitives|button|label|image_button|toggle|"
                   "line_edit|slider_progress|collections|panel_widgets|theme|"
                   "segment|toast|pictures|rich|layout|stress");
    CLI11_PARSE(app, argc, argv);

    if (scene == "primitives") {
        return runPrimitivesScene(frames, size, output);
    }
    if (scene == "button") {
        return runButtonScene(frames, size, output);
    }
    if (scene == "label") {
        return runLabelScene(frames, size, output);
    }
    if (scene == "image_button") {
        return runImageButtonScene(frames, size, output);
    }
    if (scene == "toggle") {
        return runToggleScene(frames, size, output);
    }
    if (scene == "line_edit") {
        return runLineEditScene(frames, size, output);
    }
    if (scene == "slider_progress") {
        return runSliderProgressScene(frames, size, output);
    }
    if (scene == "collections") {
        return runCollectionsScene(frames, size, output);
    }
    if (scene == "panel_widgets") {
        return runPanelWidgetsScene(frames, size, output);
    }
    if (scene == "theme") {
        return runThemeScene(frames, size, output);
    }
    if (scene == "segment") {
        return runSegmentScene(frames, size, output);
    }
    if (scene == "toast") {
        return runToastScene(frames, size, output);
    }
    if (scene == "pictures") {
        return runPicturesScene(frames, size, output);
    }
    if (scene == "rich") {
        return runRichScene(frames, size, output);
    }
    if (scene == "layout") {
        return runLayoutScene(frames, size, output);
    }
    if (scene == "stress") {
        return runStressScene(frames, size, output);
    }
    std::fprintf(stderr, "ui_golden: unknown scene '%s'\n", scene.c_str());
    return 1;
}
