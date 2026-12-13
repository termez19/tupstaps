# tupstaps_core: the engine as a static library. Pure C++20 and std, no JUCE (no JUCE include dirs here).
# Every include is rooted at src/: "core/types.h".
# Sanitizers (TUPSTAPS_SANITIZE) are set globally in the root CMakeLists.txt.

file(GLOB_RECURSE TUPSTAPS_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

find_package(Threads REQUIRED)

add_library(tupstaps_core STATIC ${TUPSTAPS_CORE_SOURCES})
target_include_directories(tupstaps_core PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_compile_features(tupstaps_core PUBLIC cxx_std_20)
target_link_libraries(tupstaps_core PUBLIC Threads::Threads)
# Numerics must match the JS reference: no fused multiply-add, no fast-math.
target_compile_options(tupstaps_core PUBLIC -ffp-contract=off -fno-fast-math)
