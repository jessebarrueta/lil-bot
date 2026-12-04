cmake_minimum_required(VERSION 3.22)
project(AmpEditorChecks LANGUAGES C CXX)

# Optional, isolated runner: the production build and release CI do not include it.
set(AMP_EDITOR_VARIANT Live CACHE STRING "Editor variant to exercise: Live or Studio")
set_property(CACHE AMP_EDITOR_VARIANT PROPERTY STRINGS Live Studio)
if(NOT AMP_EDITOR_VARIANT MATCHES "^(Live|Studio)$")
    message(FATAL_ERROR "AMP_EDITOR_VARIANT must be Live or Studio")
endif()
set(AMP_BUILD_TESTS OFF CACHE BOOL "Build the separate core/processor test executables")
set(AMP_BUILD_RENDERER OFF CACHE BOOL "Build the separate offline renderer")
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../.." "${CMAKE_BINARY_DIR}/amp")

set(product AmpPlayground${AMP_EDITOR_VARIANT})
add_executable(AmpEditorTests "${CMAKE_CURRENT_LIST_DIR}/../EditorTests.cpp")
target_compile_features(AmpEditorTests PRIVATE cxx_std_17)
target_link_libraries(AmpEditorTests PRIVATE ${product})
target_compile_definitions(AmpEditorTests PRIVATE $<TARGET_PROPERTY:${product},COMPILE_DEFINITIONS>)
