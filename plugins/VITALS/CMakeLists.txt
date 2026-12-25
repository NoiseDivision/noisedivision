cmake_minimum_required(VERSION 3.22)

# macOS: one "universal" build that runs natively on Apple Silicon and Intel Macs,
# for macOS 10.13 and newer. (Ignored on Windows.) Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS supported")
project(VITALS VERSION 1.5.0)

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

juce_add_plugin(VITALS
    COMPANY_NAME "Noise Division"                    # shown as the vendor in FL Studio and other hosts
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.vitals
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"      # the app icon: Windows .ico and macOS .icns are made from these
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Vtls
    FORMATS VST3 AU Standalone                       # AU on macOS only. The standalone meters your computer's audio, no DAW needed.
    MICROPHONE_PERMISSION_ENABLED TRUE              # macOS: the standalone may also listen to an input
    MICROPHONE_PERMISSION_TEXT "VITALS meters the input you choose."
    PLIST_TO_MERGE "<plist><dict><key>NSAudioCaptureUsageDescription</key><string>VITALS meters what your computer plays. Nothing is recorded or sent anywhere.</string></dict></plist>"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Analyzer
    PRODUCT_NAME "VITALS")

# Fonts are compiled into the plugin.
# Chakra Petch, JetBrains Mono and Michroma (the wordmark) are licensed under the SIL Open Font License (see Assets/*-OFL.txt).
juce_add_binary_data(VtlsAssets SOURCES
    Assets/ChakraPetch-Bold.ttf
    Assets/ChakraPetch-SemiBold.ttf
    Assets/Michroma-Regular.ttf
    Assets/JetBrainsMono-Regular.ttf
    Assets/JetBrainsMono-Bold.ttf)

target_sources(VITALS PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Engine.cpp
    Source/Modules.cpp
    Source/Modules2.cpp
    Source/Modules3.cpp
    Source/Modules4.cpp
    Source/Analysis.cpp
    Source/StandaloneApp.cpp
    Source/Capture_win.cpp
    Source/Capture_other.cpp
    Source/AppBar_win.cpp
    Source/Reference.cpp
    Source/Strip.cpp
    Source/Link.cpp)
# computer audio: WASAPI loopback (Windows), a Core Audio process tap (macOS 14.2+)
if(APPLE)
    target_sources(VITALS PRIVATE Source/Capture_mac.mm)
endif()
if(WIN32)
    target_link_libraries(VITALS PRIVATE ole32)
endif()

target_compile_definitions(VITALS PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    # our own standalone app (Source/StandaloneApp.cpp): no audio out, a source picker
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
    JUCE_USE_MP3AUDIOFORMAT=1                       # reference tracks may be MP3s (decoding only)
    JUCE_USE_FLAC=1)

target_link_libraries(VITALS
    PRIVATE
        VtlsAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

option(VITALS_TESTS "build the screenshot tool" OFF)
if (VITALS_TESTS)
    juce_add_console_app(VtShot PRODUCT_NAME "VtShot")
    target_sources(VtShot PRIVATE tests/VtShot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Engine.cpp Source/Modules.cpp
        Source/Modules2.cpp Source/Modules3.cpp Source/Modules4.cpp Source/Analysis.cpp Source/Reference.cpp Source/Strip.cpp Source/Link.cpp Source/Capture_other.cpp Source/AppBar_win.cpp)
    target_include_directories(VtShot PRIVATE Source)
    target_compile_definitions(VtShot PRIVATE JucePlugin_VersionString="1.5.0" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_MODAL_LOOPS_PERMITTED=1 VITALS_TESTHOOKS=1)
    target_link_libraries(VtShot PRIVATE VtlsAssets juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
endif()
