cmake_minimum_required(VERSION 3.22)

# macOS: one "universal" build that runs natively on Apple Silicon and Intel Macs,
# for macOS 10.13 and newer. (Ignored on Windows.) Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(PeakSlayer VERSION 1.3.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Windows: build the Microsoft C++ runtime into the plugin, so it runs on PCs
# that don't have Visual Studio or the VC++ Redistributable installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(PeakSlayer
    COMPANY_NAME "Noise Division"                    # shown as the vendor in FL Studio and other hosts
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.peakslayer
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"      # the app icon: Windows .ico and macOS .icns are made from these
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PLUGIN_MANUFACTURER_CODE Nsdv                    # 4 letters, first one upper case; the same for all Noise Division plugins
    PLUGIN_CODE Pksl
    FORMATS VST3 AU Standalone                       # AU is built on macOS only (Logic, GarageBand)
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Dynamics Distortion                # "Fx" = effect (not a synth/instrument)
    PRODUCT_NAME "PEAKSLAYER")

# The logo is compiled into the plugin, so the .vst3 needs no extra files.
juce_add_binary_data(PeakSlayerAssets SOURCES
    Assets/peakslayer_logo.png)

target_sources(PeakSlayer PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(PeakSlayer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(PeakSlayer
    PRIVATE
        PeakSlayerAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# Test host (not part of the release): cmake -DPS_TESTS=ON
option(PS_TESTS "Build the PEAKSLAYER test host" OFF)
if (PS_TESTS)
    juce_add_console_app(PsTest PRODUCT_NAME "PsTest")
    target_sources(PsTest PRIVATE tests/PsTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/PsChecks.inc")
        target_compile_definitions(PsTest PRIVATE PS_CHECKS=1)
    endif()
    target_compile_definitions(PsTest PRIVATE PS_TEST_HOOKS=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="PEAKSLAYER")
    target_include_directories(PsTest PRIVATE Source)
    target_link_libraries(PsTest PRIVATE PeakSlayerAssets juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats
        PUBLIC juce::juce_recommended_config_flags)
endif()

# The window as a PNG, for the website's pictures (local only): cmake -DPS_SHOT=ON
option(PS_SHOT "Build the PEAKSLAYER screenshot tool" OFF)
if (PS_SHOT)
    juce_add_console_app(PsShot PRODUCT_NAME "PsShot")
    target_sources(PsShot PRIVATE tests/Shot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(PsShot PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="PEAKSLAYER" JucePlugin_VersionString="1.3.0")
    target_include_directories(PsShot PRIVATE Source)
    target_link_libraries(PsShot PRIVATE PeakSlayerAssets juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats
        PUBLIC juce::juce_recommended_config_flags)
endif()
