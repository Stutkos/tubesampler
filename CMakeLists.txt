cmake_minimum_required(VERSION 3.22)
project(TubeSampler VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/MP /utf-8)
endif()

# JUCE: -DJUCE_PATH=... ile yerel klasör, yoksa GitHub'dan indirilir
if(DEFINED JUCE_PATH)
    add_subdirectory(${JUCE_PATH} juce)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.15
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(TubeSampler
    COMPANY_NAME "Emre"
    PRODUCT_NAME "TubeSampler"
    PLUGIN_MANUFACTURER_CODE Embb
    PLUGIN_CODE Tbsm
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    NEEDS_CURL TRUE
    VST3_CATEGORIES Fx Tools
    FORMATS VST3 Standalone)

set(TS_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Engine.cpp
    Source/Dsp.cpp)

target_sources(TubeSampler PRIVATE ${TS_SOURCES})

target_compile_definitions(TubeSampler PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(TubeSampler
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Yerel test (CI'da kapalı)
option(TS_TESTS "build engine test app" OFF)
if(TS_TESTS)
    juce_add_console_app(TubeSamplerTest PRODUCT_NAME "TubeSamplerTest" NEEDS_CURL TRUE)
    target_sources(TubeSamplerTest PRIVATE Tests/TestMain.cpp Source/Engine.cpp Source/Dsp.cpp)
    target_compile_definitions(TubeSamplerTest PUBLIC JUCE_WEB_BROWSER=0)
    target_link_libraries(TubeSamplerTest PRIVATE juce::juce_audio_formats juce::juce_audio_basics juce::juce_events
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
