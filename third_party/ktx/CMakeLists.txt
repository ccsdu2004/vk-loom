# Vendored libktx 3.0 reader subset (Khronos Group, Apache-2.0).

set(LOOM_KTX_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/checkheader.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/errstr.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/filestream.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/hashlist.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/memstream.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/swap.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/texture.c
)

add_library(loom_ktx STATIC ${LOOM_KTX_SOURCES})
add_library(loom::ktx ALIAS loom_ktx)
target_include_directories(
    loom_ktx SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
set_target_properties(loom_ktx PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)

if(UNIX)
    target_link_libraries(loom_ktx PUBLIC m)
endif()
