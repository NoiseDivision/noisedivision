cmake_minimum_required(VERSION 3.22)

# macOS: one "universal" build that runs natively on Apple Silicon and Intel Macs,
# for macOS 10.13 and newer. (Ignored on Windows.) Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(ALLOY VERSION 1.2.0)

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

juce_add_plugin(ALLOY
    COMPANY_NAME "Noise Division"                    # shown as the vendor in FL Studio and other hosts
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.alloy
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"      # the app icon: Windows .ico and macOS .icns are made from these
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Aloy
    FORMATS VST3 AU Standalone                       # AU is built on macOS only (Logic, GarageBand)
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx EQ
    PRODUCT_NAME "ALLOY")

# The rendered hardware and the fonts are compiled into the plugin. Barlow Condensed and VT323: SIL Open Font License (Assets/*-OFL.txt).
juce_add_binary_data(AlloyAssets SOURCES
    Assets/plate.jpg
    Assets/ear.jpg
    Assets/screw.png
    Assets/knob2.png
    Assets/pointer2.png
    Assets/vubridge.jpg
    Assets/vuglass2.png
    Assets/crtglass.png
    Assets/lamp_on.png
    Assets/lamp_off.png
    Assets/nameplate.png
    Assets/BarlowCondensed-SemiBold.ttf
    Assets/BarlowCondensed-Bold.ttf
    Assets/VT323-Regular.ttf)

target_sources(ALLOY PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(ALLOY PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(ALLOY
    PRIVATE
        AlloyAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# Local checks: cmake -DALLOY_TESTS=ON builds PluginTest (the plugin as a host sees it: FIND, ring notches, the guards)
# and Shot (the website's pictures of the window: Shot <music file> <folder>).
option(ALLOY_TESTS "Build the plugin tests" OFF)
if(ALLOY_TESTS)
    foreach(t PluginTest Shot)
        juce_add_console_app(${t} PRODUCT_NAME "${t}")
        target_sources(${t} PRIVATE tests/${t}.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
        target_include_directories(${t} PRIVATE Source)
        target_compile_definitions(${t} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="ALLOY" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="${PROJECT_VERSION}")
        target_link_libraries(${t} PRIVATE AlloyAssets juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
    endforeach()
endif()
