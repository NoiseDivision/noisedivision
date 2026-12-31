cmake_minimum_required(VERSION 3.22)

# macOS: one "universal" build that runs natively on Apple Silicon and Intel Macs,
# for macOS 10.13 and newer. (Ignored on Windows.) Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(BACKDRAFT VERSION 1.0.0)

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

juce_add_plugin(BACKDRAFT
    COMPANY_NAME "Noise Division"                    # shown as the vendor in FL Studio and other hosts
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.backdraft
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"      # the app icon: Windows .ico and macOS .icns are made from these
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Bkdf
    FORMATS VST3 AU Standalone                       # AU is built on macOS only (Logic, GarageBand)
    IS_SYNTH TRUE                                    # an instrument: it plays the riser from MIDI
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Instrument Sampler
    PRODUCT_NAME "BACKDRAFT")

# The logo and fonts are compiled into the plugin. Space Grotesk and IBM Plex Mono: SIL Open Font License (Assets/*-OFL.txt).
juce_add_binary_data(BackdraftAssets SOURCES
    Assets/logo.svg
    Assets/SpaceGrotesk-Bold.ttf
    Assets/SpaceGrotesk-Medium.ttf
    Assets/IBMPlexMono-Regular.ttf
    Assets/IBMPlexMono-SemiBold.ttf)

target_sources(BACKDRAFT PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(BACKDRAFT PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1                       # samples may be MP3s (decoding only)
    JUCE_USE_FLAC=1)

target_link_libraries(BACKDRAFT
    PRIVATE
        BackdraftAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# Local checks: cmake -DBACKDRAFT_TESTS=ON builds PluginTest (the plugin as a host sees it) and Shot (pictures of the window). (The engine's own test needs no JUCE: see tests/EngineTest.cpp)
option(BACKDRAFT_TESTS "Build the tests" OFF)
if(BACKDRAFT_TESTS)
    foreach(t PluginTest Shot)
        juce_add_console_app(${t} PRODUCT_NAME "${t}")
        target_sources(${t} PRIVATE tests/${t}.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
        target_include_directories(${t} PRIVATE Source)
        target_compile_definitions(${t} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_FLAC=1 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="BACKDRAFT" JucePlugin_VersionString="${PROJECT_VERSION}")
        target_link_libraries(${t} PRIVATE BackdraftAssets juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
    endforeach()
endif()
