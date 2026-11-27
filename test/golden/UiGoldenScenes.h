#pragma once

#include <cstdint>
#include <string>

int runPrimitivesScene(int frames, uint32_t size, const std::string& output);
int runButtonScene(int frames, uint32_t size, const std::string& output);
int runLabelScene(int frames, uint32_t size, const std::string& output);
int runImageButtonScene(int frames, uint32_t size, const std::string& output);
int runToggleScene(int frames, uint32_t size, const std::string& output);
int runLineEditScene(int frames, uint32_t size, const std::string& output);
int runSliderProgressScene(int frames, uint32_t size, const std::string& output);
int runCollectionsScene(int frames, uint32_t size, const std::string& output);
int runPanelWidgetsScene(int frames, uint32_t size, const std::string& output);
int runThemeScene(int frames, uint32_t size, const std::string& output);
