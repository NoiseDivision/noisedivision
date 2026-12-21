cmake_minimum_required(VERSION 3.22)

# macOS: one "universal" build that runs natively on Apple Silicon and Intel Macs,
# for macOS 10.13 and newer. (Ignored on Windows.) Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(MERGE VERSION 1.1.0)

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

juce_add_plugin(MERGE
    COMPANY_NAME "Noise Division"                    # shown as the vendor in FL Studio and other hosts
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.merge
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"      # the app icon: Windows .ico and macOS .icns are made from these
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Mrge
    FORMATS VST3 AU Standalone                       # AU is built on macOS only (Logic, GarageBand)
    IS_SYNTH TRUE                                    # an instrument: it plays the compound from MIDI
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Instrument Drum
    PRODUCT_NAME "MERGE")

# The logo and fonts are compiled into the plugin. Space Grotesk and IBM Plex Mono: SIL Open Font License (Assets/*-OFL.txt).
juce_add_binary_data(MergeAssets SOURCES
    Assets/merge_logo.png
    Assets/SpaceGrotesk-Bold.ttf
    Assets/SpaceGrotesk-Medium.ttf
    Assets/IBMPlexMono-Regular.ttf
    Assets/IBMPlexMono-SemiBold.ttf)

target_sources(MERGE PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(MERGE PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1                       # samples may be MP3s (decoding only)
    JUCE_USE_FLAC=1)

target_link_libraries(MERGE
    PRIVATE
        MergeAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# Local checks: cmake -DMERGE_TESTS=ON
option(MERGE_TESTS "Build the tests" OFF)
if(MERGE_TESTS)
    juce_add_console_app(MgTest PRODUCT_NAME "MgTest")             # measured checks of the engine and the plugin
    target_sources(MgTest PRIVATE tests/EngineTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(MgTest PRIVATE Source)
    target_compile_definitions(MgTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="MERGE" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(MgTest PRIVATE MergeAssets juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
    juce_add_console_app(MgShot PRODUCT_NAME "MgShot")             # renders the window to PNGs
    target_sources(MgShot PRIVATE tests/Shot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(MgShot PRIVATE Source)
    target_compile_definitions(MgShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="MERGE" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(MgShot PRIVATE MergeAssets juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
endif()
