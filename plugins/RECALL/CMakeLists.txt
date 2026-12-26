cmake_minimum_required(VERSION 3.22)

# macOS: one "universal" build that runs natively on Apple Silicon and Intel Macs,
# for macOS 10.13 and newer. (Ignored on Windows.) Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(RECALL VERSION 1.0.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Windows: build the Microsoft C++ runtime into the plugin, so it runs on PCs
# without Visual Studio or the VC++ Redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(RECALL
    COMPANY_NAME "Noise Division"
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.recall
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Rcll
    FORMATS VST3 AU Standalone                       # AU is built on macOS only (Logic, GarageBand)
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Delay
    PRODUCT_NAME "RECALL")

# The fonts are compiled into the plugin. Barlow Condensed, IBM Plex Mono: SIL Open Font License (Assets/*-OFL.txt).
juce_add_binary_data(RecallAssets SOURCES
    Assets/BarlowCondensed-Bold.ttf
    Assets/BarlowCondensed-SemiBold.ttf
    Assets/IBMPlexMono-Regular.ttf
    Assets/IBMPlexMono-SemiBold.ttf)

target_sources(RECALL PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(RECALL PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(RECALL
    PRIVATE
        RecallAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Local checks: cmake -DRECALL_TESTS=ON builds PluginTest (state, bypass, block sizes) and Shot (a picture of the window).
# The engine's own test needs no JUCE: g++ -O2 -std=c++17 tests/CharTest.cpp
option(RECALL_TESTS "Build the plugin tests" OFF)
if(RECALL_TESTS)
    foreach(t PluginTest Shot)
        juce_add_console_app(${t} PRODUCT_NAME "${t}")
        target_sources(${t} PRIVATE tests/${t}.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
        target_include_directories(${t} PRIVATE Source)
        target_compile_definitions(${t} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JucePlugin_Name="RECALL" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="${PROJECT_VERSION}")
        target_link_libraries(${t} PRIVATE RecallAssets juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
    endforeach()
endif()
