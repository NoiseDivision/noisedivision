cmake_minimum_required(VERSION 3.22)

# macOS: one "universal" build that runs natively on Apple Silicon and Intel Macs,
# for macOS 10.13 and newer. (Ignored on Windows.) Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(SAUCE VERSION 1.2.0)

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

juce_add_plugin(SAUCE
    COMPANY_NAME "Noise Division"                    # shown as the vendor in FL Studio and other hosts
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.sauce
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Sauc
    FORMATS VST3 AU Standalone                       # AU is built on macOS only (Logic, GarageBand)
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx EQ Dynamics
    PRODUCT_NAME "SAUCE")

# The fonts are compiled into the plugin. Outfit, Barlow Condensed, IBM Plex Mono: SIL Open Font License (Assets/*-OFL.txt).
juce_add_binary_data(SauceAssets SOURCES
    Assets/sauce-letters.png
    Assets/BarlowCondensed-Bold.ttf
    Assets/BarlowCondensed-SemiBold.ttf
    Assets/IBMPlexMono-Regular.ttf
    Assets/IBMPlexMono-SemiBold.ttf)

target_sources(SAUCE PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(SAUCE PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(SAUCE
    PRIVATE
        SauceAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Local checks of ALIGN: cmake -DSAUCE_TESTS=ON, then run AlignTest
option(SAUCE_TESTS "Build the ALIGN test" OFF)
if(SAUCE_TESTS)
    juce_add_console_app(AlignTest PRODUCT_NAME "AlignTest")
    target_sources(AlignTest PRIVATE tests/AlignTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(AlignTest PRIVATE Source)
    target_compile_definitions(AlignTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JucePlugin_Name="SAUCE" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="1.1.0")
    target_link_libraries(AlignTest PRIVATE SauceAssets juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
    juce_add_console_app(CookTest PRODUCT_NAME "CookTest")
    target_sources(CookTest PRIVATE tests/CookTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(CookTest PRIVATE Source)
    target_compile_definitions(CookTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JucePlugin_Name="SAUCE" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="1.1.0")
    target_link_libraries(CookTest PRIVATE SauceAssets juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
    juce_add_console_app(SauceShot PRODUCT_NAME "SauceShot")            # the window as a PNG, for the website's pictures
    target_sources(SauceShot PRIVATE tests/Shot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(SauceShot PRIVATE Source)
    target_compile_definitions(SauceShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_DISPLAY_SPLASH_SCREEN=0 JucePlugin_Name="SAUCE" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="1.2.0")
    target_link_libraries(SauceShot PRIVATE SauceAssets juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
endif()
