cmake_minimum_required(VERSION 3.22)
project(VocalPlayground VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(VOCAL_BUILD_PLUGIN "Build the Studio AU/VST3" ON)
option(VOCAL_BUILD_TESTS "Build DSP and processor checks" ON)
option(VOCAL_BUILD_EDITOR_TESTS "Build desktop editor checks" OFF)
set(AMP_JUCE_SOURCE_DIR "" CACHE PATH "Existing pinned JUCE checkout")
set(AMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../amp-playground")
add_library(VocalCore STATIC core/VocalParameters.cpp "${AMP_DIR}/core/AmpEngine.cpp" "${AMP_DIR}/core/Parameters.cpp")
target_include_directories(VocalCore PUBLIC core "${AMP_DIR}/core")
set_target_properties(VocalCore PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(VOCAL_BUILD_TESTS)
    enable_testing()
    add_executable(VocalCoreTests tests/CoreTests.cpp)
    target_link_libraries(VocalCoreTests PRIVATE VocalCore)
    add_test(NAME VocalCoreTests COMMAND VocalCoreTests)
endif()
if(NOT VOCAL_BUILD_PLUGIN)
    return()
endif()
include("${AMP_DIR}/cmake/JuceDependency.cmake")
set(VOCAL_FORMATS VST3)
if(APPLE)
    list(APPEND VOCAL_FORMATS AU)
endif()
juce_add_plugin(VocalPlaygroundStudio
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Enormous Brain"
    COMPANY_WEBSITE "https://enormousbrain.com"
    BUNDLE_ID "com.enormousbrain.vocalplayground.studio"
    PLUGIN_MANUFACTURER_CODE EnBr
    PLUGIN_CODE VcSt
    PRODUCT_NAME "Vocal Playground Studio"
    DESCRIPTION "Preset-led pitch correction and voice-driven synthesis"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Pitch\ Shift
    AU_MAIN_TYPE kAudioUnitType_Effect
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE
    FORMATS ${VOCAL_FORMATS})
target_sources(VocalPlaygroundStudio PRIVATE plugin/PluginProcessor.cpp plugin/PluginEditor.cpp)
target_include_directories(VocalPlaygroundStudio PUBLIC core plugin "${AMP_DIR}/core" "${JUCE_SOURCE_DIR}/modules")
target_compile_definitions(VocalPlaygroundStudio PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_JACK=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(VocalPlaygroundStudio PRIVATE VocalCore juce::juce_audio_processors juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if(APPLE)
    foreach(format AU VST3)
        add_custom_command(TARGET VocalPlaygroundStudio_${format} POST_BUILD
            COMMAND /usr/bin/codesign --force --sign - --timestamp=none "$<TARGET_BUNDLE_DIR:VocalPlaygroundStudio_${format}>"
            COMMAND /usr/bin/codesign --verify --deep --strict --all-architectures "$<TARGET_BUNDLE_DIR:VocalPlaygroundStudio_${format}>"
            VERBATIM)
    endforeach()
endif()
if(VOCAL_BUILD_TESTS)
    add_executable(VocalPluginTests tests/PluginTests.cpp)
    target_link_libraries(VocalPluginTests PRIVATE VocalPlaygroundStudio)
    target_compile_definitions(VocalPluginTests PRIVATE $<TARGET_PROPERTY:VocalPlaygroundStudio,COMPILE_DEFINITIONS>)
    add_test(NAME VocalPluginTests COMMAND VocalPluginTests)
    if(VOCAL_BUILD_EDITOR_TESTS)
        add_executable(VocalEditorTests tests/EditorTests.cpp)
        target_link_libraries(VocalEditorTests PRIVATE VocalPlaygroundStudio)
        target_compile_definitions(VocalEditorTests PRIVATE $<TARGET_PROPERTY:VocalPlaygroundStudio,COMPILE_DEFINITIONS>)
        add_test(NAME VocalEditorTests COMMAND VocalEditorTests)
        set_tests_properties(VocalEditorTests PROPERTIES RUN_SERIAL TRUE TIMEOUT 60)
    endif()
endif()
