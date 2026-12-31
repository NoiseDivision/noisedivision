cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(AZIMOTH VERSION 1.1.1)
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
juce_add_plugin(AZIMOTH
    COMPANY_NAME "Noise Division"
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.azimoth
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Azmt
    FORMATS VST3 AU Standalone                     # (as the rest of the suite: the installers carry VST3, AU and the app)
    AAX_CATEGORY AAX_ePlugInCategory_Reverb
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Reverb Spatial
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"      # the standalone app's icon
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PRODUCT_NAME "AZIMOTH")
target_sources(AZIMOTH PRIVATE Source/PluginProcessor.cpp)
# CLAP, through clap-juce-extensions (cmake -DAZIMOTH_CLAP=OFF to leave it out)
option(AZIMOTH_CLAP "Build the CLAP plugin too" ON)
if(AZIMOTH_CLAP)
    FetchContent_Declare(clap-juce-extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG cacbc07d54a86f35c2c4430ab37cdb57b6b746da)  # main, December 2026 (supports JUCE 8). Not shallow: a shallow clone
                                                          # holds only the newest commit, so a pinned older one can't be checked out
    FetchContent_MakeAvailable(clap-juce-extensions)
    clap_juce_extensions_plugin(TARGET AZIMOTH
        CLAP_ID "com.noisedivision.azimoth"
        CLAP_FEATURES audio-effect reverb stereo surround)
endif()
juce_add_binary_data(AzimothData SOURCES Assets/azimoth-logo.png Assets/moth_test.flac
    Assets/fonts/ChakraPetch-SemiBold.ttf Assets/fonts/ChakraPetch-Bold.ttf Assets/fonts/Montserrat-Medium.ttf)
target_compile_definitions(AZIMOTH PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(AZIMOTH PRIVATE AzimothData juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
# Link and render test (local only): cmake -DAZIMOTH_TESTS=ON
option(AZIMOTH_TESTS "Build the host test" OFF)
if(AZIMOTH_TESTS)
    juce_add_console_app(AzHost PRODUCT_NAME "AzHost")
    target_sources(AzHost PRIVATE tests/HostTest.cpp Source/PluginProcessor.cpp)
    target_include_directories(AzHost PRIVATE Source)
    target_compile_definitions(AzHost PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 JucePlugin_Name="AZIMOTH" JucePlugin_Build_Standalone=0)
    target_link_libraries(AzHost PRIVATE AzimothData juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
    juce_add_console_app(AzRender PRODUCT_NAME "AzRender")              # one file through a preset (for matching presets by ear)
    target_sources(AzRender PRIVATE tests/Render.cpp Source/PluginProcessor.cpp)
    target_include_directories(AzRender PRIVATE Source)
    target_compile_definitions(AzRender PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="AZIMOTH" JucePlugin_Build_Standalone=0)
    target_link_libraries(AzRender PRIVATE AzimothData juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
    juce_add_console_app(AzShot PRODUCT_NAME "AzShot")                  # the window as a PNG, for the website's pictures
    target_sources(AzShot PRIVATE tests/Shot.cpp Source/PluginProcessor.cpp)
    target_include_directories(AzShot PRIVATE Source)
    target_compile_definitions(AzShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="AZIMOTH" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="1.1.0")
    target_link_libraries(AzShot PRIVATE AzimothData juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
endif()
# CPU bench (run it on the machine you mix on): cmake -DAZIMOTH_BENCH=ON, then build the AzBench target
option(AZIMOTH_BENCH "Build the CPU bench" OFF)
if(AZIMOTH_BENCH OR AZIMOTH_TESTS)
    juce_add_console_app(AzBench PRODUCT_NAME "AzBench")
    target_sources(AzBench PRIVATE tests/Bench.cpp Source/PluginProcessor.cpp)
    target_include_directories(AzBench PRIVATE Source)
    target_compile_definitions(AzBench PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="AZIMOTH" JucePlugin_Build_Standalone=0)
    target_link_libraries(AzBench PRIVATE AzimothData juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
endif()
