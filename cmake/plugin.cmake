# The plugin: JUCE, clap-juce-extensions, the three formats (VST3, CLAP, Standalone), the plugin test runner and the
# UI review tool. Included by CMakeLists.txt when TUPSTAPS_BUILD_PLUGIN is ON. With OFF nothing here runs and JUCE is
# never fetched. Sources are fetched by FetchContent; tools/configure.sh points it at ready checkouts (no network).

set(TUPSTAPS_JUCE_TAG "9.0.6" CACHE STRING "JUCE git tag")
FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ${TUPSTAPS_JUCE_TAG}
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(juce)

FetchContent_Declare(clap_juce_extensions
    GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
    GIT_TAG 1a1f724153f7fe9960804b045d8d708f3eb29ac3
    GIT_SUBMODULES_RECURSE TRUE
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(clap_juce_extensions)

include(${catch2_SOURCE_DIR}/extras/Catch.cmake)

# Options for the plugin targets only (core and the tests stay free of them).
set(TUPSTAPS_PLUGIN_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

# JUCE modules the plugin code (src/plugin) uses. src/core is pure C++ and takes none.
set(TUPSTAPS_PLUGIN_JUCE_MODULES
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_audio_basics
    juce::juce_audio_formats
    juce::juce_gui_basics
    juce::juce_core)

# Plugin sources: everything under src/plugin (engine, audio, ui ...). Compiled straight into the plugin, into the
# test runner and into the UI tool (the plugin target keeps its JUCE modules PRIVATE).
file(GLOB_RECURSE TUPSTAPS_PLUGIN_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/plugin/*.cpp)

# UI assets: the JetBrains Mono font (OFL licence next to it). Declared here, not in tests/, so the generated sources
# live outside build/tests (the static check wants -ffp-contract=off only for src/core and tests).
juce_add_binary_data(TupsTapsUiData
    HEADER_NAME TupsTapsUiData.h
    NAMESPACE TupsTapsUiData
    SOURCES ${CMAKE_SOURCE_DIR}/assets/fonts/JetBrainsMono.ttf)
set_target_properties(TupsTapsUiData PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---- The plugin ----------------------------------------------------------------------------------------------
juce_add_plugin(TupsTaps
    COMPANY_NAME "TupsTaps"
    BUNDLE_ID "com.tupstaps.tupstaps"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Tups
    PLUGIN_CODE Ttp1
    FORMATS VST3 Standalone
    PRODUCT_NAME "TupsTaps"
    # the app icon: a green beat line on black, made by `tupstaps_ui_tool icon --out assets/icon/tupstaps-icon-1024.png`
    ICON_BIG ${CMAKE_SOURCE_DIR}/assets/icon/tupstaps-icon-1024.png)

target_sources(TupsTaps PRIVATE ${TUPSTAPS_PLUGIN_SOURCES})
target_include_directories(TupsTaps PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(TupsTaps PRIVATE ${TUPSTAPS_PLUGIN_DEFINITIONS})
target_link_libraries(TupsTaps
    PRIVATE
        tupstaps_core
        TupsTapsUiData
        ${TUPSTAPS_PLUGIN_JUCE_MODULES}
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

clap_juce_extensions_plugin(TARGET TupsTaps
    CLAP_ID "com.tupstaps.tupstaps"
    CLAP_FEATURES instrument drum-machine sampler)

# ---- The plugin test runner (Catch2, console app) ------------------------------------------------------------
# The runner has no message loop: tests that need JUCE start it themselves (tests/plugin/PluginTestSupport.h).
file(GLOB_RECURSE TUPSTAPS_PLUGIN_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/plugin/*.cpp)
juce_add_console_app(tupstaps_plugin_tests PRODUCT_NAME "tupstaps_plugin_tests")
target_sources(tupstaps_plugin_tests PRIVATE ${TUPSTAPS_PLUGIN_SOURCES} ${TUPSTAPS_PLUGIN_TEST_SOURCES})
target_include_directories(tupstaps_plugin_tests PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR})
target_compile_definitions(tupstaps_plugin_tests PRIVATE
    ${TUPSTAPS_PLUGIN_DEFINITIONS}
    TUPSTAPS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(tupstaps_plugin_tests
    PRIVATE
        tupstaps_core
        TupsTapsUiData
        Catch2::Catch2WithMain
        ${TUPSTAPS_PLUGIN_JUCE_MODULES}
        juce::juce_recommended_config_flags)
set_target_properties(tupstaps_plugin_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${TUPSTAPS_BIN_DIR}")
catch_discover_tests(tupstaps_plugin_tests DISCOVERY_MODE PRE_TEST)

# ---- The UI review tool --------------------------------------------------------------------------------------
# `tupstaps_ui_tool snap --out DIR` writes a PNG of every registered UI state (tools/ui/states/*.cpp), `list` prints
# their number. Not a test runner: tools/check.sh builds and runs it.
file(GLOB_RECURSE TUPSTAPS_UI_TOOL_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tools/ui/*.cpp)
juce_add_console_app(tupstaps_ui_tool PRODUCT_NAME "tupstaps_ui_tool")
target_sources(tupstaps_ui_tool PRIVATE ${TUPSTAPS_PLUGIN_SOURCES} ${TUPSTAPS_UI_TOOL_SOURCES})
target_include_directories(tupstaps_ui_tool PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR})
target_compile_definitions(tupstaps_ui_tool PRIVATE ${TUPSTAPS_PLUGIN_DEFINITIONS})
target_link_libraries(tupstaps_ui_tool
    PRIVATE
        tupstaps_core
        TupsTapsUiData
        ${TUPSTAPS_PLUGIN_JUCE_MODULES}
        juce::juce_recommended_config_flags
        # The same link-time optimisation as the plugin, so the pictures show what the plugin draws: a global the LTO
        # build folded to the wrong value (the transparent groove colour) was invisible only in the plugin.
        juce::juce_recommended_lto_flags)
set_target_properties(tupstaps_ui_tool PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${TUPSTAPS_BIN_DIR}")
