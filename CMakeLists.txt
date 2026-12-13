cmake_minimum_required(VERSION 3.28)

set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Target architectures")

project(TupsTaps VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The plugin (JUCE, CLAP) is added by cmake/plugin.cmake. OFF: JUCE is not fetched at all.
option(TUPSTAPS_BUILD_PLUGIN "Build the plugin (needs cmake/plugin.cmake)" ON)
# Address and undefined behaviour sanitizers for core, cli and tests.
option(TUPSTAPS_SANITIZE "Build core, cli and tests with -fsanitize=address,undefined" OFF)

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.1
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(Catch2)

set(TUPSTAPS_BIN_DIR "${CMAKE_BINARY_DIR}/bin")

if(TUPSTAPS_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

enable_testing()

if(TUPSTAPS_BUILD_PLUGIN AND EXISTS "${CMAKE_SOURCE_DIR}/cmake/plugin.cmake")
    include(cmake/plugin.cmake)
endif()

add_subdirectory(src/core)
add_subdirectory(src/cli)
add_subdirectory(tests)
