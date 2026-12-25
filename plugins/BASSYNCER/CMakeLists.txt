cmake_minimum_required(VERSION 3.22)

# macOS: one "universal" build that runs natively on Apple Silicon and Intel Macs,
# for macOS 10.13 and newer. (Ignored on Windows.) Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(BASSYNCER VERSION 1.1.0)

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

juce_add_plugin(BASSYNCER
    COMPANY_NAME "Noise Division"
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.bassyncer
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Bsyn
    FORMATS VST3 AU Standalone                       # AU is built on macOS only
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE                            # the bass notes, when the DAW sends them
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx EQ
    PRODUCT_NAME "BASSYNCER")

# Logo and fonts are compiled into the plugin.
# Barlow Semi Condensed and JetBrains Mono: SIL Open Font License (Assets/*-OFL.txt).
juce_add_binary_data(BassyncerAssets SOURCES
    Assets/bassyncer_logo.png
    Assets/logo_30.png Assets/logo_38.png Assets/logo_45.png Assets/logo_53.png Assets/logo_60.png Assets/logo_75.png Assets/logo_90.png
    Assets/BarlowSemiCondensed-SemiBold.ttf
    Assets/BarlowSemiCondensed-Bold.ttf
    Assets/JetBrainsMono-Regular.ttf
    Assets/JetBrainsMono-Bold.ttf)

target_sources(BASSYNCER PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(BASSYNCER PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(BASSYNCER
    PRIVATE
        BassyncerAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# BassyncerShot: the window as a PNG, for the website's pictures (cmake -DBASSYNCER_TESTS=ON)
option(BASSYNCER_TESTS "Build the screenshot tool" OFF)
if(BASSYNCER_TESTS)
    juce_add_console_app(BassyncerShot PRODUCT_NAME "BassyncerShot")
    target_sources(BassyncerShot PRIVATE tests/Shot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(BassyncerShot PRIVATE Source)
    target_compile_definitions(BassyncerShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="BASSYNCER" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="1.1.0")
    target_link_libraries(BassyncerShot PRIVATE BassyncerAssets juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
endif()
