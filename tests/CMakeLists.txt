include(${catch2_SOURCE_DIR}/extras/Catch.cmake)

set(TUPSTAPS_GOLDEN_DIR "${CMAKE_SOURCE_DIR}/build-golden")

# (a) Test helpers: golden loaders, known-diffs. Helpers only, never TEST_CASE here
#     (a static library drops self-registering tests at link time).
file(GLOB_RECURSE TUPSTAPS_TEST_SUPPORT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/support/*.cpp)
add_library(tupstaps_test_support STATIC ${TUPSTAPS_TEST_SUPPORT_SOURCES})
target_include_directories(tupstaps_test_support PUBLIC ${CMAKE_SOURCE_DIR}/tests)
target_compile_definitions(tupstaps_test_support PUBLIC
    TUPSTAPS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    TUPSTAPS_GOLDEN_DIR="${TUPSTAPS_GOLDEN_DIR}")
target_link_libraries(tupstaps_test_support PUBLIC tupstaps_core Catch2::Catch2)

function(tupstaps_setup_test_runner target)
    target_compile_definitions(${target} PRIVATE
        TUPSTAPS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
        TUPSTAPS_GOLDEN_DIR="${TUPSTAPS_GOLDEN_DIR}")
    set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${TUPSTAPS_BIN_DIR}")
    catch_discover_tests(${target} DISCOVERY_MODE PRE_TEST)
endfunction()

# (b) Core tests: every tests/**/*.cpp except tests/plugin/ and tests/support/.
file(GLOB_RECURSE TUPSTAPS_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
list(FILTER TUPSTAPS_TEST_SOURCES EXCLUDE REGEX "/tests/(plugin|support)/")
add_executable(tupstaps_tests ${TUPSTAPS_TEST_SOURCES})
target_link_libraries(tupstaps_tests
    PRIVATE
        tupstaps_test_support
        tupstaps_core
        Catch2::Catch2WithMain)
tupstaps_setup_test_runner(tupstaps_tests)

# (c) Golden data: reference JS output that the core tests compare against, generated into build-golden.
#     node and ref/make-golden.mjs are needed: without them the tests would have nothing to compare with and every
#     golden test would skip, and a skip is not a failure for ctest. So the configure stops here (no empty manifest).
#     The CONFIGURE_DEPENDS glob makes the build reconfigure itself when ref/make-golden.mjs changes.
find_program(TUPSTAPS_NODE node HINTS /opt/homebrew/bin /usr/local/bin)
file(GLOB TUPSTAPS_MAKE_GOLDEN CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/ref/make-golden.mjs)
if(NOT TUPSTAPS_NODE)
    message(FATAL_ERROR "node is not found: the golden data cannot be made, and without it the golden tests only skip. Install node (brew install node).")
endif()
if(NOT TUPSTAPS_MAKE_GOLDEN)
    message(FATAL_ERROR "ref/make-golden.mjs is missing: the golden data cannot be made.")
endif()
set(TUPSTAPS_MANIFEST ${TUPSTAPS_GOLDEN_DIR}/manifest.json)
# An empty manifest left from an older configure must not hide the real generator.
if(EXISTS ${TUPSTAPS_MANIFEST})
    file(READ ${TUPSTAPS_MANIFEST} TUPSTAPS_MANIFEST_TEXT)
    string(FIND "${TUPSTAPS_MANIFEST_TEXT}" "\"node\"" TUPSTAPS_MANIFEST_NODE)
    if(TUPSTAPS_MANIFEST_NODE EQUAL -1)
        file(REMOVE ${TUPSTAPS_MANIFEST})
    endif()
endif()
file(GLOB_RECURSE TUPSTAPS_REF_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/ref/*)
add_custom_command(
    OUTPUT ${TUPSTAPS_MANIFEST}
    COMMAND ${TUPSTAPS_NODE} ref/make-golden.mjs --out ${TUPSTAPS_GOLDEN_DIR}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    DEPENDS ${TUPSTAPS_REF_SOURCES}
    COMMENT "Generating golden data with node"
    VERBATIM)
add_custom_target(golden_data DEPENDS ${TUPSTAPS_MANIFEST})
add_dependencies(tupstaps_tests golden_data)
