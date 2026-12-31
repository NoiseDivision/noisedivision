cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(BRUNT VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(BRUNT
    COMPANY_NAME "Noise Division"
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.brunt
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Brnt
    FORMATS VST3 AU Standalone                       # AU is built on macOS only
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Dynamics
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"      # the standalone app's icon
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PRODUCT_NAME "BRUNT")
# The fonts and the wordmark are compiled in.
# Barlow Condensed and IBM Plex Mono: SIL Open Font License (Assets/OFL-barlow-condensed.txt, Assets/OFL-ibm-plex-mono.txt).
juce_add_binary_data(BruntAssets SOURCES Assets/BarlowCondensed-SemiBold.ttf Assets/BarlowCondensed-Bold.ttf
    Assets/IBMPlexMono-Regular.ttf Assets/IBMPlexMono-Medium.ttf)
target_sources(BRUNT PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(BRUNT PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(BRUNT PRIVATE BruntAssets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# Local checks: cmake -DBRUNT_TESTS=ON
option(BRUNT_TESTS "Build the tests" OFF)
if(BRUNT_TESTS)
    juce_add_console_app(BrTest PRODUCT_NAME "BrTest")
    target_sources(BrTest PRIVATE Source/PluginProcessor.cpp tests/EngineTest.cpp)
    target_include_directories(BrTest PRIVATE Source)
    target_compile_definitions(BrTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 BRUNT_NO_EDITOR=1 JucePlugin_Name="BRUNT" JucePlugin_Build_Standalone=0)
    target_link_libraries(BrTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
    juce_add_console_app(BrShot PRODUCT_NAME "BrShot")             # renders the UI to PNGs
    target_sources(BrShot PRIVATE tests/Shot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(BrShot PRIVATE Source)
    target_compile_definitions(BrShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="BRUNT" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="1.0.0")
    target_link_libraries(BrShot PRIVATE BruntAssets juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
    juce_add_console_app(BrBench PRODUCT_NAME "BrBench")           # CPU and memory figures (build in Release)
    target_sources(BrBench PRIVATE Source/PluginProcessor.cpp tests/Bench.cpp)
    target_include_directories(BrBench PRIVATE Source)
    target_compile_definitions(BrBench PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 BRUNT_NO_EDITOR=1 JucePlugin_Name="BRUNT" JucePlugin_Build_Standalone=0)
    target_link_libraries(BrBench PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
endif()
