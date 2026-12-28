cmake_minimum_required(VERSION 3.22)
project(GritBus VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use a local JUCE checkout if one is passed in (-DJUCE_PATH=...), otherwise download it.
if(DEFINED JUCE_PATH AND EXISTS "${JUCE_PATH}/CMakeLists.txt")
    add_subdirectory(${JUCE_PATH} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(NOT DEFINED GRIT_FORMATS)
    set(GRIT_FORMATS VST3)
    if(APPLE)
        list(APPEND GRIT_FORMATS AU)
    endif()
endif()

juce_add_plugin(GritBus
    COMPANY_NAME "Devin Washington"
    PLUGIN_MANUFACTURER_CODE Dwsh
    PLUGIN_CODE Grtb
    FORMATS ${GRIT_FORMATS}
    PRODUCT_NAME "Grit Bus"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Dynamics Distortion)

target_sources(GritBus PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(GritBus PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(GritBus
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------- Grit Space (reverb + delay)
juce_add_plugin(GritSpace
    COMPANY_NAME "Devin Washington"
    PLUGIN_MANUFACTURER_CODE Dwsh
    PLUGIN_CODE Grsp
    FORMATS ${GRIT_FORMATS}
    PRODUCT_NAME "Grit Space"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Reverb Delay)

target_sources(GritSpace PRIVATE
    GritSpace/Source/SpaceProcessor.cpp
    GritSpace/Source/SpaceEditor.cpp)

target_compile_definitions(GritSpace PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(GritSpace
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------- Grit Riot (step-sequenced effects)
juce_add_binary_data(GritRiotAssets HEADER_NAME RiotAssets.h NAMESPACE RiotAssets SOURCES
    GritRiot/Assets/BarlowCondensed-Medium.ttf
    GritRiot/Assets/BarlowCondensed-Bold.ttf
    GritRiot/Assets/DMMono-Medium.ttf)
set_target_properties(GritRiotAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

juce_add_plugin(GritRiot
    COMPANY_NAME "Devin Washington"
    PLUGIN_MANUFACTURER_CODE Dwsh
    PLUGIN_CODE Grrt
    FORMATS ${GRIT_FORMATS}
    PRODUCT_NAME "Grit Riot"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Distortion Modulation)

target_sources(GritRiot PRIVATE
    GritRiot/Source/RiotProcessor.cpp
    GritRiot/Source/RiotEditor.cpp)

target_compile_definitions(GritRiot PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(GritRiot
    PRIVATE
        GritRiotAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Offline render test (not needed for the plugin itself)
option(GRIT_BUILD_TESTS "Build the offline render test" OFF)
if(GRIT_BUILD_TESTS)
    juce_add_console_app(GritRenderTest PRODUCT_NAME "GritRenderTest")
    target_sources(GritRenderTest PRIVATE Tests/RenderTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(GritRenderTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="Grit Bus")
    target_link_libraries(GritRenderTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats)

    juce_add_console_app(GritSpaceTest PRODUCT_NAME "GritSpaceTest")
    target_sources(GritSpaceTest PRIVATE Tests/SpaceTest.cpp GritSpace/Source/SpaceProcessor.cpp GritSpace/Source/SpaceEditor.cpp)
    target_compile_definitions(GritSpaceTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="Grit Space")
    target_link_libraries(GritSpaceTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats)

    juce_add_console_app(GritRiotTest PRODUCT_NAME "GritRiotTest")
    target_sources(GritRiotTest PRIVATE Tests/RiotTest.cpp GritRiot/Source/RiotProcessor.cpp GritRiot/Source/RiotEditor.cpp)
    target_compile_definitions(GritRiotTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="Grit Riot")
    target_link_libraries(GritRiotTest PRIVATE GritRiotAssets juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats)
endif()
