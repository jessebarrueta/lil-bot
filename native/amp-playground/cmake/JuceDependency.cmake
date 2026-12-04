# JUCE 9.0.6, verified against the upstream release tag. Keep the archive hash and
# commit together when updating; no third-party source is vendored in this repo.
set(AMP_JUCE_COMMIT "654bdbc7a9db0dae90849b44abe91f339e9f0768")
set(AMP_JUCE_ARCHIVE_SHA256 "152ac7a137bf738454ee49309ae969d0ae3abdeef7ebf1fb0c479c1f9ccc39b9")

if(AMP_JUCE_SOURCE_DIR)
    if(NOT EXISTS "${AMP_JUCE_SOURCE_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "AMP_JUCE_SOURCE_DIR is not a JUCE source directory")
    endif()
    add_subdirectory("${AMP_JUCE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/juce")
else()
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Declare(JUCE
        URL "https://github.com/juce-framework/JUCE/archive/${AMP_JUCE_COMMIT}.tar.gz"
        URL_HASH "SHA256=${AMP_JUCE_ARCHIVE_SHA256}")
    FetchContent_MakeAvailable(JUCE)
endif()
