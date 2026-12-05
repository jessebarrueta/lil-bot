cmake_minimum_required(VERSION 3.22)
project(AmpPlayground VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(AMP_BUILD_PLUGINS "Build the Live and Studio native plug-ins" ON)
option(AMP_BUILD_TESTS "Build DSP and plug-in contract tests" ON)
option(AMP_BUILD_EDITOR_TESTS "Build desktop editor interaction tests (requires a display)" OFF)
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

# The optional camera companion uses the already-vendored browser runtime.
# Restore its pinned WASM bytes at build time; installed plug-ins need no Node.
get_filename_component(AMP_REPOSITORY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
find_program(AMP_NODE_EXECUTABLE NAMES node nodejs REQUIRED)
execute_process(
    COMMAND "${AMP_NODE_EXECUTABLE}" "${AMP_REPOSITORY_DIR}/scripts/prepare-amp-runtime.mjs"
    WORKING_DIRECTORY "${AMP_REPOSITORY_DIR}"
    RESULT_VARIABLE AMP_CAMERA_PREPARE_RESULT
    OUTPUT_VARIABLE AMP_CAMERA_PREPARE_OUTPUT
    ERROR_VARIABLE AMP_CAMERA_PREPARE_ERROR)
if(NOT AMP_CAMERA_PREPARE_RESULT EQUAL 0)
    message(FATAL_ERROR "Could not prepare the offline camera runtime: ${AMP_CAMERA_PREPARE_ERROR}")
endif()
string(STRIP "${AMP_CAMERA_PREPARE_OUTPUT}" AMP_CAMERA_PREPARE_OUTPUT)
message(STATUS "${AMP_CAMERA_PREPARE_OUTPUT}")

set(AMP_CAMERA_VENDOR_DIR "${AMP_REPOSITORY_DIR}/dist/vendor/mediapipe")
file(READ "${AMP_CAMERA_VENDOR_DIR}/manifest.json" AMP_CAMERA_MANIFEST)
string(JSON AMP_CAMERA_PACKAGE GET "${AMP_CAMERA_MANIFEST}" package)
string(JSON AMP_CAMERA_VERSION GET "${AMP_CAMERA_MANIFEST}" version)
if(NOT AMP_CAMERA_PACKAGE STREQUAL "@mediapipe/tasks-vision" OR NOT AMP_CAMERA_VERSION STREQUAL "1.2.3")
    message(FATAL_ERROR "Expected the reviewed @mediapipe/tasks-vision 1.2.3 camera assets")
endif()
set(AMP_CAMERA_RUNTIME_ASSETS
    vision_bundle.mjs
    wasm/vision_wasm_internal.js
    wasm/vision_wasm_internal.wasm
    hand_landmarker.task)
set(AMP_CAMERA_RUNTIME_FILES)
foreach(asset IN LISTS AMP_CAMERA_RUNTIME_ASSETS)
    string(JSON expected_hash GET "${AMP_CAMERA_MANIFEST}" assets "${asset}" sha256)
    string(JSON expected_size GET "${AMP_CAMERA_MANIFEST}" assets "${asset}" bytes)
    file(SHA256 "${AMP_CAMERA_VENDOR_DIR}/${asset}" actual_hash)
    file(SIZE "${AMP_CAMERA_VENDOR_DIR}/${asset}" actual_size)
    if(NOT actual_hash STREQUAL expected_hash OR NOT actual_size EQUAL expected_size)
        message(FATAL_ERROR "Offline camera asset does not match its reviewed manifest: ${asset}")
    endif()
    list(APPEND AMP_CAMERA_RUNTIME_FILES "${AMP_CAMERA_VENDOR_DIR}/${asset}")
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${AMP_REPOSITORY_DIR}/scripts/prepare-amp-runtime.mjs"
    "${AMP_REPOSITORY_DIR}/vendor-cache/mediapipe/vision_wasm_internal.wasm.gz"
    "${AMP_CAMERA_VENDOR_DIR}/manifest.json"
    ${AMP_CAMERA_RUNTIME_FILES})
juce_add_binary_data(AmpCameraAssets
    HEADER_NAME AmpCameraAssets.h
    NAMESPACE AmpCameraAssets
    SOURCES
        companion/index.html
        companion/style.css
        companion/app.js
        "${AMP_REPOSITORY_DIR}/dist/amps/playground/camera.js"
        ${AMP_CAMERA_RUNTIME_FILES}
        "${AMP_CAMERA_VENDOR_DIR}/LICENSE"
        "${AMP_CAMERA_VENDOR_DIR}/NOTICE.md"
        "${AMP_CAMERA_VENDOR_DIR}/manifest.json")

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
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Distortion Modulation
        AU_MAIN_TYPE kAudioUnitType_Effect
        NEEDS_WEB_BROWSER FALSE
        NEEDS_CURL FALSE
        FORMATS ${AMP_FORMATS})

    target_sources(${target} PRIVATE
        plugin/PluginProcessor.cpp
        plugin/PluginEditor.cpp
        plugin/PresetFile.cpp
        plugin/CameraCompanion.cpp)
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
        PRIVATE AmpCore AmpCameraAssets juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(WIN32)
        target_link_libraries(${target} PRIVATE bcrypt)
    elseif(APPLE)
        find_library(AMP_SECURITY_FRAMEWORK Security REQUIRED)
        target_link_libraries(${target} PRIVATE "${AMP_SECURITY_FRAMEWORK}")
        # With COPY_PLUGIN_AFTER_BUILD off, pinned JUCE omits the final AU seal
        # and signs VST3 before generating moduleinfo.json, invalidating that
        # resource seal. Sign both completed development bundles here, after
        # JUCE's resource/manifest steps and before validation/package creation.
        # Never repair signatures at install.
        # Public macOS distribution still needs the later Developer ID/notary
        # step. Ad-hoc signing does not establish developer trust in Gatekeeper.
        foreach(format AU VST3)
            add_custom_command(TARGET ${target}_${format} POST_BUILD
                COMMAND /usr/bin/codesign --force --sign - --timestamp=none
                    "$<TARGET_BUNDLE_DIR:${target}_${format}>"
                COMMAND /usr/bin/codesign --verify --deep --strict --all-architectures
                    "$<TARGET_BUNDLE_DIR:${target}_${format}>"
                COMMENT "Seal and verify the completed development ${format} bundle"
                VERBATIM)
        endforeach()
    endif()

    if(AMP_BUILD_TESTS)
        add_executable(${target}Tests tests/PluginTests.cpp)
        target_link_libraries(${target}Tests PRIVATE ${target})
        target_compile_definitions(${target}Tests PRIVATE
            $<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS>)
        add_test(NAME ${target}Tests COMMAND ${target}Tests)
    endif()
    if(AMP_BUILD_EDITOR_TESTS)
        add_executable(${target}EditorTests tests/EditorTests.cpp)
        target_link_libraries(${target}EditorTests PRIVATE ${target})
        target_compile_definitions(${target}EditorTests PRIVATE
            $<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS>)
        if(AMP_BUILD_TESTS)
            add_test(NAME ${target}EditorTests COMMAND ${target}EditorTests)
            set_tests_properties(${target}EditorTests PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
        endif()
    endif()
endfunction()

amp_add_product(AmpPlaygroundLive "Amp Playground Live" AmLv live 0)
amp_add_product(AmpPlaygroundStudio "Amp Playground Studio" AmSt studio 1)

if(AMP_BUILD_TESTS)
    if(APPLE)
        enable_language(OBJCXX)
        add_executable(AmpAUViewTests tests/AUViewTests.mm)
        set_target_properties(AmpAUViewTests PROPERTIES
            OBJCXX_STANDARD 17 OBJCXX_STANDARD_REQUIRED YES OBJCXX_EXTENSIONS NO)
        target_compile_options(AmpAUViewTests PRIVATE -fobjc-arc)
        target_link_libraries(AmpAUViewTests PRIVATE
            "-framework Cocoa" "-framework AudioToolbox" "-framework AudioUnit")
        # Run after installing the built .component bundles and refreshing the
        # AU registrar. Ordinary pre-install CTest runs exclude this label.
        add_test(NAME AmpAUViewTests COMMAND AmpAUViewTests
            "$ENV{HOME}/Library/Audio/Plug-Ins/Components"
            "${CMAKE_CURRENT_BINARY_DIR}/validation")
        set_tests_properties(AmpAUViewTests PROPERTIES
            LABELS installed-au TIMEOUT 60 RUN_SERIAL TRUE)
    endif()

    add_executable(AmpPresetFileTests tests/PresetFileTests.cpp plugin/PresetFile.cpp)
    target_include_directories(AmpPresetFileTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/plugin")
    target_link_libraries(AmpPresetFileTests PRIVATE AmpCore juce::juce_core)
    target_compile_definitions(AmpPresetFileTests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    add_test(NAME AmpPresetFileTests COMMAND AmpPresetFileTests)
    set_tests_properties(AmpPresetFileTests PROPERTIES TIMEOUT 30)

    add_executable(AmpCameraCompanionTests tests/CameraCompanionTests.cpp)
    target_link_libraries(AmpCameraCompanionTests PRIVATE AmpPlaygroundLive AmpCameraAssets)
    target_compile_definitions(AmpCameraCompanionTests PRIVATE
        $<TARGET_PROPERTY:AmpPlaygroundLive,COMPILE_DEFINITIONS>)
    add_test(NAME AmpCameraCompanionTests COMMAND AmpCameraCompanionTests)
    set_tests_properties(AmpCameraCompanionTests PROPERTIES TIMEOUT 30)
endif()
