cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
endif()

project(DLAnalogue VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    enable_language(OBJCXX)
endif()

option(DL_ANALOGUE_COPY_PLUGIN "Copy built VST3/AU to local system plug-in folder after build" OFF)
option(DL_ANALOGUE_BUILD_TESTS "Build standalone C++20 DSP physics unit tests" ON)
set(DL_ANALOGUE_JUCE_DIR "" CACHE PATH "Optional path to a local JUCE checkout")

include(FetchContent)

if(DL_ANALOGUE_JUCE_DIR AND EXISTS "${DL_ANALOGUE_JUCE_DIR}/CMakeLists.txt")
    message(STATUS "Using local JUCE from: ${DL_ANALOGUE_JUCE_DIR}")
    add_subdirectory("${DL_ANALOGUE_JUCE_DIR}" JUCE)
else()
    # JUCE 8.0.15 (bundles the MIT-licensed VST3 SDK 3.8). Pinned to an
    # immutable commit archive + SHA-256 so the dependency cannot silently change.
    FetchContent_Declare(
        JUCE
        URL      https://github.com/juce-framework/JUCE/archive/91ad83ae34a81e0833b1a2b0866f54846370ae53.tar.gz
        URL_HASH SHA256=04f8d5055382582c757be9da069ea98338005f98248facd9c2804435ac853e70
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(DL_PLUGIN_FORMATS VST3 AU Standalone)
else()
    set(DL_PLUGIN_FORMATS VST3 Standalone)
endif()

juce_add_plugin(DLAnalogue
    COMPANY_NAME                "DL Analogue"
    BUNDLE_ID                   "com.dominicknola.dlanalogue"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${DL_ANALOGUE_COPY_PLUGIN}
    PLUGIN_MANUFACTURER_CODE    DLAn
    PLUGIN_CODE                 DLvu
    FORMATS                     ${DL_PLUGIN_FORMATS}
    PRODUCT_NAME                "DL Analogue"
    VST3_CATEGORIES             "Analyzer"
    AU_MAIN_TYPE                "kAudioUnitType_Effect"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT  "DL Analogue needs audio input access to meter incoming signals."
    HARDENED_RUNTIME_ENABLED    TRUE
    HARDENED_RUNTIME_OPTIONS    com.apple.security.device.audio-input
)

target_sources(DLAnalogue
    PRIVATE
        source/PluginProcessor.cpp
        source/PluginProcessor.h
        source/PluginEditor.cpp
        source/PluginEditor.h
        source/dsp/AnalogMeterPhysics.h
        source/dsp/StereoMeterEngine.h
        source/ui/MeterPalettes.h
        source/ui/ConsoleLookAndFeel.h
        source/ui/AnalogVuMeterComponent.cpp
        source/ui/AnalogVuMeterComponent.h
        source/ui/PlatformPin.h
)

if(APPLE)
    target_sources(DLAnalogue PRIVATE source/ui/PlatformPin_mac.mm)
    target_link_libraries(DLAnalogue PRIVATE "-framework Cocoa")
else()
    target_sources(DLAnalogue PRIVATE source/ui/PlatformPin_other.cpp)
endif()

target_include_directories(DLAnalogue PRIVATE source)

target_compile_definitions(DLAnalogue
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_REPORT_APP_USAGE=0
)

target_link_libraries(DLAnalogue
    PRIVATE
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if(DL_ANALOGUE_BUILD_TESTS)
    enable_testing()
    add_executable(dl_analogue_tests tests/MeterPhysicsTests.cpp)
    target_include_directories(dl_analogue_tests PRIVATE source)
    add_test(NAME MeterPhysicsTests COMMAND dl_analogue_tests)
endif()
