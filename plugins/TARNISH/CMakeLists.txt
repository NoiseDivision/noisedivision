cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(TARNISH VERSION 1.0.1)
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
juce_add_plugin(TARNISH
    COMPANY_NAME "Noise Division"
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.tarnish
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Trns
    FORMATS VST3 AU Standalone                       # AU is built on macOS only
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Distortion Modulation Delay
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"      # the standalone app's icon
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PRODUCT_NAME "TARNISH")
# The fonts are compiled in. Montserrat: SIL Open Font License (Assets/OFL-montserrat.txt).
# The room-*.flac files are impulse responses rendered from AZIMOTH's MICS rooms (see tests/make-rooms.md).
juce_add_binary_data(TarnishAssets SOURCES Assets/Montserrat-Medium.ttf Assets/Montserrat-SemiBold.ttf
    Assets/room-live.flac Assets/room-rock.flac Assets/room-wood.flac Assets/room-chamber.flac Assets/room-chapel.flac Assets/room-scoring.flac)
target_sources(TARNISH PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(TARNISH PUBLIC JUCE_USE_FLAC=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(TARNISH PRIVATE TarnishAssets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# Local checks: cmake -DTARNISH_TESTS=ON
option(TARNISH_TESTS "Build the tests" OFF)
if(TARNISH_TESTS)
    foreach(t TarTest TarRender)
        juce_add_console_app(${t} PRODUCT_NAME "${t}")
        target_sources(${t} PRIVATE Source/PluginProcessor.cpp)
        target_include_directories(${t} PRIVATE Source)
        target_compile_definitions(${t} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 TARNISH_NO_EDITOR=1 JucePlugin_Name="TARNISH" JucePlugin_Build_Standalone=0)
        target_link_libraries(${t} PRIVATE TarnishAssets juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
    endforeach()
    target_sources(TarTest PRIVATE tests/EngineTest.cpp)
    target_sources(TarRender PRIVATE tests/Render.cpp)
    juce_add_console_app(TarShot PRODUCT_NAME "TarShot")           # renders the UI to PNGs
    target_sources(TarShot PRIVATE tests/Shot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(TarShot PRIVATE Source)
    target_compile_definitions(TarShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="TARNISH" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="1.0.0")
    target_link_libraries(TarShot PRIVATE TarnishAssets juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
endif()
