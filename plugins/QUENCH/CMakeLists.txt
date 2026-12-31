cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(QUENCH VERSION 1.0.0)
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
juce_add_plugin(QUENCH
    COMPANY_NAME "Noise Division"
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.quench
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Qnch
    FORMATS VST3 AU Standalone                       # AU is built on macOS only
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Dynamics
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"      # the standalone app's icon
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PRODUCT_NAME "QUENCH")
# The fonts and the wordmark are compiled in.
# Barlow Condensed and IBM Plex Mono: SIL Open Font License (Assets/OFL-barlow-condensed.txt, Assets/OFL-ibm-plex-mono.txt).
juce_add_binary_data(QuenchAssets SOURCES Assets/BarlowCondensed-SemiBold.ttf Assets/BarlowCondensed-Bold.ttf
    Assets/IBMPlexMono-Regular.ttf Assets/IBMPlexMono-Medium.ttf Assets/quench-logo.png)
target_sources(QUENCH PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(QUENCH PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(QUENCH PRIVATE QuenchAssets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# Local checks: cmake -DQUENCH_TESTS=ON
option(QUENCH_TESTS "Build the tests" OFF)
if(QUENCH_TESTS)
    juce_add_console_app(QnTest PRODUCT_NAME "QnTest")
    target_sources(QnTest PRIVATE Source/PluginProcessor.cpp tests/EngineTest.cpp)
    target_include_directories(QnTest PRIVATE Source)
    target_compile_definitions(QnTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 QUENCH_NO_EDITOR=1 JucePlugin_Name="QUENCH" JucePlugin_Build_Standalone=0)
    target_link_libraries(QnTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
    juce_add_console_app(QnShot PRODUCT_NAME "QnShot")             # renders the UI to PNGs
    target_sources(QnShot PRIVATE tests/Shot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(QnShot PRIVATE Source)
    target_compile_definitions(QnShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="QUENCH" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="1.0.0")
    target_link_libraries(QnShot PRIVATE QuenchAssets juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
    juce_add_console_app(QnBench PRODUCT_NAME "QnBench")           # CPU and memory figures (build in Release)
    target_sources(QnBench PRIVATE Source/PluginProcessor.cpp tests/Bench.cpp)
    target_include_directories(QnBench PRIVATE Source)
    target_compile_definitions(QnBench PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 QUENCH_NO_EDITOR=1 JucePlugin_Name="QUENCH" JucePlugin_Build_Standalone=0)
    target_link_libraries(QnBench PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
endif()
