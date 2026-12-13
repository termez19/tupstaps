# tupstaps-cli: command line over tupstaps_core (beat, analyze, rng, render-state). No JUCE.
file(GLOB TUPSTAPS_CLI_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_executable(tupstaps-cli ${TUPSTAPS_CLI_SOURCES})
target_link_libraries(tupstaps-cli PRIVATE tupstaps_core)
set_target_properties(tupstaps-cli PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${TUPSTAPS_BIN_DIR}")

# Smoke test of the command line. The second argument is the golden data (tests/CMakeLists.txt generates it into the same
# place): the test compares the first step of the golden session fresh-kitchen-1 with the cli.
add_test(NAME cli_smoke COMMAND sh ${CMAKE_SOURCE_DIR}/tests/cli/cli_smoke.sh $<TARGET_FILE:tupstaps-cli> ${CMAKE_SOURCE_DIR}/build-golden)
