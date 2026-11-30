# R3PL1C4 · SWTD AUDIO – sound design training.
# The plugin (VST3, AU on the Mac, LV2 on Linux) and the standalone app, with JUCE 8.
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release
cmake_minimum_required (VERSION 3.22)

if (APPLE)
    set (CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()
if (MSVC)
    set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

file (STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" R3_VERSION LIMIT_COUNT 1)
string (STRIP "${R3_VERSION}" R3_VERSION)
project (R3PL1C4 VERSION ${R3_VERSION} LANGUAGES C CXX)

set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# Core: plain C++, no JUCE. Reference synth, analysis, scoring, the training.
# ---------------------------------------------------------------------------
add_library (r3_core STATIC core/Synth.cpp core/Analysis.cpp core/Score.cpp core/Challenges.cpp)
target_include_directories (r3_core PUBLIC core)
set_target_properties (r3_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

option (R3_BUILD_TESTS "Build core tests" ON)
if (R3_BUILD_TESTS)
    enable_testing()
    add_executable (CoreTests tests/CoreTests.cpp)
    target_link_libraries (CoreTests PRIVATE r3_core)
    add_test (NAME CoreTests COMMAND CoreTests)
endif()

option (R3_BUILD_PLUGIN "Build the JUCE plugin" ON)
if (NOT R3_BUILD_PLUGIN)
    return()
endif()

# ---------------------------------------------------------------------------
# JUCE: ./JUCE, -DSWTD_JUCE_PATH=..., or the pinned version from GitHub.
# ---------------------------------------------------------------------------
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory (JUCE)
elseif (DEFINED SWTD_JUCE_PATH)
    add_subdirectory ("${SWTD_JUCE_PATH}" JUCE)
else()
    include (FetchContent)
    FetchContent_Declare (JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable (JUCE)
endif()

set (R3_FORMATS VST3 Standalone)
if (APPLE)
    list (APPEND R3_FORMATS AU)
endif()
if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list (APPEND R3_FORMATS LV2)
endif()

juce_add_plugin (R3PL1C4
    PRODUCT_NAME "R3PL1C4"
    COMPANY_NAME "SWTD AUDIO"
    BUNDLE_ID "com.swtdaudio.r3pl1c4"
    LV2URI "https://github.com/swtdr34mz-afk/R3PL1C4"
    PLUGIN_MANUFACTURER_CODE Swtd
    PLUGIN_CODE R3p4
    FORMATS ${R3_FORMATS}
    VERSION ${PROJECT_VERSION}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer Tools
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "R3PL1C4 listens to your synth through your audio interface's input."
    HARDENED_RUNTIME_ENABLED FALSE)

juce_add_binary_data (R3Data SOURCES
    resources/fonts/FiraSans-Regular.ttf
    resources/fonts/FiraSans-SemiBold.ttf
    resources/fonts/FiraSans-Bold.ttf
    resources/fonts/DejaVuSansMono.ttf)
set_target_properties (R3Data PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources (R3PL1C4 PRIVATE
    app/Processor.cpp
    app/Editor.cpp
    app/LinkServer.cpp)

target_include_directories (R3PL1C4 PRIVATE app swtd-core)

target_compile_definitions (R3PL1C4 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

option (R3_SELFTEST "Test builds only: UI scale from the environment, the screenshot tool" OFF)
if (R3_SELFTEST)
    target_compile_definitions (R3PL1C4 PUBLIC R3PL1C4_SELFTEST=1)
endif()

# Local test builds on machines without every Linux dev package.
option (R3_MINIMAL_LINUX "No ALSA/JACK/Xrandr/Xinerama/Xcursor (local tests only)" OFF)
if (R3_MINIMAL_LINUX)
    target_compile_definitions (R3PL1C4 PUBLIC JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
endif()

target_link_libraries (R3PL1C4
    PRIVATE
        r3_core
        R3Data
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_audio_devices
        ${CMAKE_DL_LIBS}
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Test builds: the processor driven like a DAW would, and pictures of the window.
if (R3_SELFTEST)
    get_target_property (_juce_mods juce::juce_core INTERFACE_INCLUDE_DIRECTORIES)
    foreach (tool ProcessorTest Snap)
        juce_add_console_app (${tool} PRODUCT_NAME "${tool}")
        if (tool STREQUAL "Snap")
            target_sources (${tool} PRIVATE tools/Snap.cpp)
        else()
            target_sources (${tool} PRIVATE tests/ProcessorTest.cpp)
        endif()
        target_link_libraries (${tool} PRIVATE R3PL1C4 R3Data r3_core)
        target_include_directories (${tool} PRIVATE app core swtd-core ${_juce_mods})
        target_compile_definitions (${tool} PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 JUCE_MODULE_AVAILABLE_juce_audio_basics=1
            JUCE_MODULE_AVAILABLE_juce_audio_devices=1 JUCE_MODULE_AVAILABLE_juce_audio_processors=1 JUCE_MODULE_AVAILABLE_juce_events=1
            JUCE_MODULE_AVAILABLE_juce_gui_basics=1 JUCE_MODULE_AVAILABLE_juce_graphics=1 JUCE_MODULE_AVAILABLE_juce_data_structures=1
            JUCE_MODULE_AVAILABLE_juce_core=1 JUCE_MODULE_AVAILABLE_juce_gui_extra=1 JUCE_MODULE_AVAILABLE_juce_audio_utils=1
            JUCE_MODULE_AVAILABLE_juce_audio_formats=1 JUCE_STANDALONE_APPLICATION=0 R3PL1C4_SELFTEST=1)
    endforeach()
    add_test (NAME ProcessorTest COMMAND ProcessorTest)
endif()
