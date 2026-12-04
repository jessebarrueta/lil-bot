cmake_minimum_required(VERSION 3.22)
project(AmpPlayground VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(AMP_BUILD_PLUGINS "Build the Live and Studio native plug-ins" ON)
option(AMP_BUILD_TESTS "Build DSP and plug-in contract tests" ON)
option(AMP_BUILD_RENDERER "Build the offline WAV reference renderer" ON)
option(AMP_BUILD_STANDALONE "Also build standalone audio applications" OFF)
set(AMP_JUCE_SOURCE_DIR "" CACHE PATH "An existing JUCE 9.0.6 checkout; otherwise fetch the pinned archive")

add_library(AmpCore STATIC core/AmpEngine.cpp core/Parameters.cpp)
target_include_directories(AmpCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/core")
target_compile_features(AmpCore PUBLIC cxx_std_17)
set_target_properties(AmpCore PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(AmpCore PRIVATE /W4)
else()
    target_compile_options(AmpCore PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(AMP_BUILD_TESTS)
    enable_testing()
    add_executable(AmpCoreTests tests/CoreTests.cpp)
    target_link_libraries(AmpCoreTests PRIVATE AmpCore)
    add_test(NAME AmpCoreTests COMMAND AmpCoreTests)
endif()
if(AMP_BUILD_RENDERER)
    add_executable(amp-render-demo tests/RenderDemo.cpp)
    target_link_libraries(amp-render-demo PRIVATE AmpCore)
endif()

if(NOT AMP_BUILD_PLUGINS)
    return()
endif()

include(cmake/JuceDependency.cmake)

set(AMP_FORMATS VST3)
if(APPLE)
    list(APPEND AMP_FORMATS AU)
endif()
if(AMP_BUILD_STANDALONE)
    list(APPEND AMP_FORMATS Standalone)
endif()

function(amp_add_product target product_name plugin_code variant studio_mode)
    juce_add_plugin(${target}
        VERSION ${PROJECT_VERSION}
        COMPANY_NAME "Enormous Brain"
        COMPANY_WEBSITE "https://enormousbrain.com"
        BUNDLE_ID "com.enormousbrain.ampplayground.${variant}"
        PLUGIN_MANUFACTURER_CODE EnBr
        PLUGIN_CODE ${plugin_code}
        PRODUCT_NAME "${product_name}"
        DESCRIPTION "Two independent guitar effect chains with an automatable morph control"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Distortion Modulation
        AU_MAIN_TYPE kAudioUnitType_Effect
        NEEDS_WEB_BROWSER FALSE
        NEEDS_CURL FALSE
        FORMATS ${AMP_FORMATS})

    target_sources(${target} PRIVATE
        plugin/PluginProcessor.cpp
        plugin/PluginEditor.cpp)
    target_include_directories(${target} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/core"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugin"
        "${JUCE_SOURCE_DIR}/modules")
    target_compile_definitions(${target} PUBLIC
        AMP_STUDIO=${studio_mode}
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_JACK=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0)
    target_link_libraries(${target}
        PRIVATE AmpCore juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    if(AMP_BUILD_TESTS)
        add_executable(${target}Tests tests/PluginTests.cpp)
        target_link_libraries(${target}Tests PRIVATE ${target})
        target_compile_definitions(${target}Tests PRIVATE
            $<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS>)
        add_test(NAME ${target}Tests COMMAND ${target}Tests)
    endif()
endfunction()

amp_add_product(AmpPlaygroundLive "Amp Playground Live" AmLv live 0)
amp_add_product(AmpPlaygroundStudio "Amp Playground Studio" AmSt studio 1)
