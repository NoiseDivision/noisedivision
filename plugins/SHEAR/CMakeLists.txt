cmake_minimum_required(VERSION 3.22)

# macOS: one "universal" build that runs natively on Apple Silicon and Intel Macs,
# for macOS 10.13 and newer. (Ignored on Windows.) Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(SHEAR VERSION 1.1.0)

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

juce_add_plugin(SHEAR
    COMPANY_NAME "Noise Division"
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.shear
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Shea
    FORMATS VST3 AU Standalone                       # AU is built on macOS only
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE                            # RESONATE can follow MIDI notes
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Distortion
    PRODUCT_NAME "SHEAR")

# Fonts are compiled into the plugin. Both SIL Open Font License (Assets/*-OFL.txt).
juce_add_binary_data(ShearAssets SOURCES
    Assets/shear_logo.png
    Assets/Rajdhani-Medium.ttf
    Assets/Rajdhani-SemiBold.ttf
    Assets/Rajdhani-Bold.ttf
    Assets/JetBrainsMono-Regular.ttf
    Assets/JetBrainsMono-Bold.ttf
    Assets/Presets/hiphoppunch.shearpreset
    Assets/Presets/darkwall.shearpreset
    Assets/Presets/slownotch.shearpreset
    Assets/Presets/notchtopeak.shearpreset
    Assets/Presets/pdeverything.shearpreset
    Assets/Presets/fmintoslices.shearpreset
    Assets/Presets/fmthenfuzz.shearpreset
    Assets/Presets/neurorip.shearpreset)

target_sources(SHEAR PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(SHEAR PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(SHEAR
    PRIVATE
        ShearAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# Engine tests (local only): cmake -DSHEAR_TESTS=ON
option(SHEAR_TESTS "Build the engine test" OFF)
if(SHEAR_TESTS)
    juce_add_console_app(ShearTest PRODUCT_NAME "ShearTest")
    target_sources(ShearTest PRIVATE tests/EngineTest.cpp)
    target_include_directories(ShearTest PRIVATE Source)
    target_compile_definitions(ShearTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(ShearTest PRIVATE juce::juce_dsp juce::juce_audio_formats juce::juce_recommended_config_flags)

    # UI snapshots: renders the editor to PNGs
    juce_add_console_app(ShearShot PRODUCT_NAME "ShearShot")
    target_sources(ShearShot PRIVATE tests/Shot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(ShearShot PRIVATE Source)
    target_compile_definitions(ShearShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(ShearShot PRIVATE ShearAssets juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)

    juce_add_console_app(ShearHost PRODUCT_NAME "ShearHost")
    target_sources(ShearHost PRIVATE tests/HostTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(ShearHost PRIVATE Source)
    target_compile_definitions(ShearHost PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(ShearHost PRIVATE ShearAssets juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
