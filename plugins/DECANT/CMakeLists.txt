cmake_minimum_required(VERSION 3.22)

# macOS: one "universal" build that runs natively on Apple Silicon and Intel Macs,
# for macOS 10.15 and newer (the separator needs C++17 file and thread support). Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Oldest macOS supported")
project(DECANT VERSION 1.0.0)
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

# The separator: demucs.cpp (MIT, by Sevag Hanssian) on Eigen (MPL 2.0, headers only). Only their sources are
# used; their own build is not. The model file itself is NOT part of DECANT: the user points DECANT at one.
FetchContent_Declare(demucscpp
    GIT_REPOSITORY https://github.com/sevagh/demucs.cpp.git
    GIT_TAG 4edae497a114de1ccb17ac9b4a2b8fc0144714d7)
FetchContent_Declare(eigen
    GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
    GIT_TAG 3.4.0
    GIT_SHALLOW TRUE)
FetchContent_GetProperties(demucscpp)
if(NOT demucscpp_POPULATED)
    FetchContent_Populate(demucscpp)
endif()
FetchContent_GetProperties(eigen)
if(NOT eigen_POPULATED)
    FetchContent_Populate(eigen)
endif()

# A copy of its sources with every tensor shape written as Eigen::Index instead of int: Eigen turns an int shape
# into the tensor's own index type by itself with GCC and Clang, but not with Microsoft's compiler (C2665 in
# Tensor.h). Same numbers, same results.
set(DEMUCS_PATCHED "${CMAKE_CURRENT_BINARY_DIR}/demucs-src")
file(GLOB DEMUCS_ORIGINALS "${demucscpp_SOURCE_DIR}/src/*.cpp" "${demucscpp_SOURCE_DIR}/src/*.hpp")
set(DEMUCS_SOURCES "")
foreach(f ${DEMUCS_ORIGINALS})
    get_filename_component(name "${f}" NAME)
    file(READ "${f}" text)
    string(REGEX REPLACE "Eigen::array<int, *([0-9])>" "Eigen::array<Eigen::Index, \\1>" text "${text}")
    set(out "${DEMUCS_PATCHED}/${name}")
    if(EXISTS "${out}")
        file(READ "${out}" old)
    else()
        set(old "")
    endif()
    if(NOT old STREQUAL text)
        file(WRITE "${out}" "${text}")
    endif()
    if(name MATCHES "\\.cpp$")
        list(APPEND DEMUCS_SOURCES "${out}")
    endif()
endforeach()
add_library(DecantSeparator STATIC ${DEMUCS_SOURCES} Source/Separator.cpp Source/Live.cpp)
target_include_directories(DecantSeparator PUBLIC "${DEMUCS_PATCHED}" SYSTEM PUBLIC "${eigen_SOURCE_DIR}")
target_compile_definitions(DecantSeparator PUBLIC NDEBUG=1 EIGEN_MPL2_ONLY=1)
# Speed matters here (a song is minutes of network inference): fast maths that still keeps NaN/inf checks, and on
# Intel the AVX2/FMA units (DECANT checks the processor has them before separating). Apple Silicon uses NEON.
if(MSVC)
    target_compile_options(DecantSeparator PRIVATE /O2 /fp:fast /arch:AVX2 /bigobj /W0)
elseif(APPLE)
    target_compile_options(DecantSeparator PRIVATE -O3 -ffast-math -fno-finite-math-only -w "SHELL:-Xarch_x86_64 -mavx2" "SHELL:-Xarch_x86_64 -mfma")
else()
    target_compile_options(DecantSeparator PRIVATE -O3 -ffast-math -fno-finite-math-only -w)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
        target_compile_options(DecantSeparator PRIVATE -mavx2 -mfma)
    endif()
endif()
find_package(Threads REQUIRED)
target_link_libraries(DecantSeparator PUBLIC Threads::Threads)

juce_add_plugin(DECANT
    COMPANY_NAME "Noise Division"
    COMPANY_COPYRIGHT "Copyright 2026 Noise Division"
    BUNDLE_ID com.noisedivision.decant
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-small.png"
    PLUGIN_MANUFACTURER_CODE Nsdv                    # the same for all Noise Division plugins
    PLUGIN_CODE Dcnt
    FORMATS VST3 AU Standalone                       # AU is built on macOS only
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Mastering
    PRODUCT_NAME "DECANT")

# The fonts are compiled into the plugin. Inter and JetBrains Mono: SIL Open Font License (Assets/OFL-*.txt).
juce_add_binary_data(DecantAssets SOURCES Assets/Inter-SemiBold.ttf Assets/JetBrainsMono-Medium.ttf Assets/JetBrainsMono-SemiBold.ttf Assets/logo.svg)
set(DECANT_SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Session.cpp)
target_sources(DECANT PRIVATE ${DECANT_SOURCES})
# Downloading models: macOS and Windows use the system's own; on Linux it needs libcurl (if it isn't there, GET says it can't connect)
set(DECANT_CURL 0)
if(UNIX AND NOT APPLE)
    find_package(CURL QUIET)
    if(CURL_FOUND)
        set(DECANT_CURL 1)
    endif()
endif()
target_compile_definitions(DECANT PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=${DECANT_CURL} JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
if(DECANT_CURL)
    target_link_libraries(DECANT PRIVATE CURL::libcurl)
endif()
target_link_libraries(DECANT PRIVATE DecantAssets DecantSeparator juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Local checks: cmake -DDECANT_TESTS=ON builds PluginTest (the plugin as a host sees it) and Shot (pictures of the window).
# The engine's own test needs no JUCE: g++ -O2 -std=c++17 -I Source tests/EngineTest.cpp
option(DECANT_TESTS "Build the plugin tests" OFF)
if(DECANT_TESTS)
    foreach(t PluginTest Shot)
        juce_add_console_app(${t} PRODUCT_NAME "${t}")
        target_sources(${t} PRIVATE tests/${t}.cpp ${DECANT_SOURCES})
        target_include_directories(${t} PRIVATE Source)
        target_compile_definitions(${t} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=${DECANT_CURL} JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="DECANT" JucePlugin_Build_Standalone=0 JucePlugin_VersionString="${PROJECT_VERSION}")
        target_link_libraries(${t} PRIVATE DecantAssets DecantSeparator juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography PUBLIC juce::juce_recommended_config_flags)
        if(DECANT_CURL)
            target_link_libraries(${t} PRIVATE CURL::libcurl)
        endif()
    endforeach()
endif()
