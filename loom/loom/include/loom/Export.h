#pragma once

// Public ABI export macro for the core loom library.
#if defined(LOOM_SHARED) && defined(_WIN32)
#  if defined(LOOM_BUILDING_LOOM)
#    define LOOM_API __declspec(dllexport)
#  else
#    define LOOM_API __declspec(dllimport)
#  endif
#elif defined(LOOM_SHARED) && defined(__GNUC__)
#  define LOOM_API __attribute__((visibility("default")))
#else
#  define LOOM_API
#endif