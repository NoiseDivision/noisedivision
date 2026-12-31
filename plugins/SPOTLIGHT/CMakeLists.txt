cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(SPOTLIGHT VERSION 1.3.0)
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
juce_add_plugin(SPOTLIGHT
    COMPANY_NAME "Noise Division"
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.spotlight
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Sptl
    FORMATS VST3 AU Standalone                       # AU is built on macOS only
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Dynamics EQ Reverb
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"      # the standalone app's icon
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PRODUCT_NAME "SPOTLIGHT")
# The logo and the fonts are compiled in. Montserrat: SIL Open Font License (Assets/OFL-montserrat.txt).
# The room-*.flac files are impulse responses rendered from AZIMOTH's MICS rooms (see tests/make-rooms.md).
juce_add_binary_data(SpotlightAssets SOURCES Assets/spotlight-logo.png Assets/Montserrat-Medium.ttf Assets/Montserrat-SemiBold.ttf
    Assets/room-live.flac Assets/room-rock.flac Assets/room-wood.flac Assets/room-chamber.flac Assets/room-chapel.flac Assets/room-scoring.flac)
target_sources(SPOTLIGHT PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(SPOTLIGHT PUBLIC JUCE_USE_FLAC=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(SPOTLIGHT PRIVATE SpotlightAssets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# Local checks: cmake -DSPOTLIGHT_TESTS=ON
option(SPOTLIGHT_TESTS "Build the tests" OFF)
if(SPOTLIGHT_TESTS)
    foreach(t SpotTest SpotRender)
        juce_add_console_app(${t} PRODUCT_NAME "${t}")
        target_sources(${t} PRIVATE Source/PluginProcessor.cpp)
        target_include_directories(${t} PRIVATE Source)
        target_compile_definitions(${t} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 SPOTLIGHT_NO_EDITOR=1 JucePlugin_Name="SPOTLIGHT" JucePlugin_Build_Standalone=0)
        target_link_libraries(${t} PRIVATE SpotlightAssets juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
    endforeach()
    target_sources(SpotTest PRIVATE tests/EngineTest.cpp)
    target_sources(SpotRender PRIVATE tests/Render.cpp)
    juce_add_console_app(SpotShot PRODUCT_NAME "SpotShot")           # renders the UI to PNGs
    target_sources(SpotShot PRIVATE tests/Shot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(SpotShot PRIVATE Source)
    target_compile_definitions(SpotShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="SPOTLIGHT" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(SpotShot PRIVATE SpotlightAssets juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
endif()
