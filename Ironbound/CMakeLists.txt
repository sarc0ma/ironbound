cmake_minimum_required(VERSION 3.22)

# Platform settings: must come before project().
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
# Windows: link the C++ runtime statically, so the plugin runs on PCs without the VC++ Redistributable installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(Ironbound VERSION 0.2.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Always optimise by default: an unoptimised build of a DSP plugin can be 10x slower.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# OFF by default: copying into C:\Program Files\Common Files\VST3 needs an Administrator shell and would fail the build otherwise.
option(IRONBOUND_COPY_AFTER_BUILD "Copy the VST3 to the system plugin folder after building" OFF)
option(IRONBOUND_BUILD_TESTS "Build the standalone DSP self-test (needs no JUCE to run)" OFF)

juce_add_plugin(Ironbound
    COMPANY_NAME "ArturoAudio"
    PLUGIN_MANUFACTURER_CODE Artu
    PLUGIN_CODE Irnb
    FORMATS VST3 Standalone
    PRODUCT_NAME "Ironbound"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    COPY_PLUGIN_AFTER_BUILD ${IRONBOUND_COPY_AFTER_BUILD}
    VST3_CATEGORIES Fx Distortion)

target_sources(Ironbound PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/Biquad.h
    Source/Preamp.h
    Source/FastMath.h)

target_compile_definitions(Ironbound PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Ironbound
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(IRONBOUND_BUILD_TESTS)
    enable_testing()
    add_executable(IronboundDspTest Tests/DspSelfTest.cpp)
    add_test(NAME IronboundDsp COMMAND IronboundDspTest)
endif()
