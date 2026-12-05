#pragma once

#if defined(_WIN32)
#define LOOM_EXT_DLL_EXPORT __declspec(dllexport)
#define LOOM_EXT_DLL_IMPORT __declspec(dllimport)
#else
#define LOOM_EXT_DLL_EXPORT __attribute__((visibility("default")))
#define LOOM_EXT_DLL_IMPORT
#endif

#if defined(LOOM_INPUT_EXPORTS)
#define LOOM_INPUT_API LOOM_EXT_DLL_EXPORT
#else
#define LOOM_INPUT_API
#endif

#if defined(LOOM_ANIM_EXPORTS)
#define LOOM_ANIM_API LOOM_EXT_DLL_EXPORT
#else
#define LOOM_ANIM_API
#endif

#if defined(LOOM_SCENE_EXPORTS)
#define LOOM_SCENE_API LOOM_EXT_DLL_EXPORT
#else
#define LOOM_SCENE_API
#endif

#if defined(LOOM_TEXT_EXPORTS)
#define LOOM_TEXT_API LOOM_EXT_DLL_EXPORT
#else
#define LOOM_TEXT_API
#endif

#if defined(LOOM_EFFEX_EXPORTS)
#define LOOM_EFFEX_API LOOM_EXT_DLL_EXPORT
#else
#define LOOM_EFFEX_API
#endif

#if defined(LOOM_WORLD_EXPORTS)
#define LOOM_WORLD_API LOOM_EXT_DLL_EXPORT
#else
#define LOOM_WORLD_API
#endif

#if defined(LOOM_MANIPULATOR_EXPORTS)
#define LOOM_MANIPULATOR_API LOOM_EXT_DLL_EXPORT
#else
#define LOOM_MANIPULATOR_API
#endif

#if defined(LOOM_UI_EXPORTS)
#define LOOM_UI_API LOOM_EXT_DLL_EXPORT
#else
#define LOOM_UI_API
#endif

#if defined(LOOM_GEOMETRY_EXPORTS)
#define LOOM_GEOMETRY_API LOOM_EXT_DLL_EXPORT
#else
#define LOOM_GEOMETRY_API
#endif

#if defined(LOOM_IMPORTER_EXPORTS)
#define LOOM_IMPORTER_API LOOM_EXT_DLL_EXPORT
#else
#define LOOM_IMPORTER_API
#endif

#if defined(LOOM_PROTOTYPE_EXPORTS)
#define LOOM_PROTOTYPE_API LOOM_EXT_DLL_EXPORT
#else
#define LOOM_PROTOTYPE_API
#endif
