cmake_minimum_required(VERSION 3.20)

project(LoomInstallConsumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Loom CONFIG REQUIRED)

add_executable(loom_install_consumer main.cpp)
target_link_libraries(
    loom_install_consumer PRIVATE
    loom::loom
    loom::geometry
    loom::importer
    loom::text
)
