cmake_minimum_required(VERSION 3.28)

set(CMAKE_OSX_DEPLOYMENT_TARGET 12.0 CACHE STRING "Minimum macOS version")

# Programs for Windows bring the C++ library along, so that nothing else has to be installed.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(SpritzDAW VERSION 0.1.0 LANGUAGES C CXX)

option(DAW_BUILD_TESTS "Build the test suite" ON)
# Otherwise macOS paints the smallest rectangle around everything that changed, which for a
# playhead and a meter is most of the window.
option(DAW_MAC_PAINT_PARTS "On macOS, paint each changed part of a window on its own" ON)
option(DAW_DSP_ONLY "Build only the DSP library and its tests, without JUCE or Tracktion" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(cmake/Dependencies.cmake)
if(NOT DAW_DSP_ONLY)
    include(cmake/Sounds.cmake)
    include(cmake/Licenses.cmake)
endif()
add_subdirectory(src)

if(NOT DAW_DSP_ONLY)
    add_subdirectory(tools/sounds)
endif()

if(DAW_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
