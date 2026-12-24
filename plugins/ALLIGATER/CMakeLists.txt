cmake_minimum_required(VERSION 3.22)

# macOS: one "universal" build that runs natively on Apple Silicon and Intel Macs,
# for macOS 10.13 and newer. (Ignored on Windows.) Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(ALLIGATER VERSION 0.1.0)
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

juce_add_plugin(ALLIGATER
    COMPANY_NAME "Noise Division"
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.alligater
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Algt
    FORMATS VST3 AU Standalone                       # AU is built on macOS only
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE                            # MIDI notes restart the lanes and pick patterns A-D
    NEEDS_MIDI_OUTPUT TRUE                           # MIDI OUT: a lane sent as a CC
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx
    PRODUCT_NAME "ALLIGATER")

# The fonts and the logos are compiled into the plugin. Space Grotesk, Inter and JetBrains Mono: SIL Open Font License (Assets/OFL-*.txt).
juce_add_binary_data(AlligaterAssets SOURCES Assets/SpaceGrotesk-Bold.ttf Assets/Inter-Regular.ttf Assets/Inter-SemiBold.ttf Assets/JetBrainsMono-Medium.ttf Assets/logo-bone.png Assets/logo-ink.png)
target_sources(ALLIGATER PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(ALLIGATER PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(ALLIGATER PRIVATE AlligaterAssets juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Local checks: cmake -DALLIGATER_TESTS=ON builds PluginTest (the plugin as a host sees it) and Shot (pictures of the window).
option(ALLIGATER_TESTS "Build the plugin tests" OFF)
if(ALLIGATER_TESTS)
    foreach(t PluginTest Shot Bench)
        juce_add_console_app(${t} PRODUCT_NAME "${t}")
        target_sources(${t} PRIVATE tests/${t}.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
        target_include_directories(${t} PRIVATE Source)
        target_compile_definitions(${t} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="ALLIGATER" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="${PROJECT_VERSION}")
        target_link_libraries(${t} PRIVATE AlligaterAssets juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
    endforeach()
endif()
