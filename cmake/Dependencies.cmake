# Third-party sources, pinned to exact commits so every build is reproducible.
#
# To build against a local checkout instead of downloading, configure with
#   -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
#   -DFETCHCONTENT_SOURCE_DIR_TRACKTION=/path/to/tracktion_engine

include(FetchContent)

# The JUCE commit that this Tracktion Engine revision is developed against.
# Update the two together.
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG f01dd340875e9858201327f703ea0ecea26a1623
    EXCLUDE_FROM_ALL)

FetchContent_Declare(tracktion
    GIT_REPOSITORY https://github.com/Tracktion/tracktion_engine.git
    GIT_TAG f222a3b23ccf4d3ffd4abe1c5eea9ae5e75b76d2
    GIT_SUBMODULES ""
    EXCLUDE_FROM_ALL)

FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.8.1
    GIT_SHALLOW ON
    EXCLUDE_FROM_ALL)

set(TE_ADD_EXAMPLES OFF CACHE BOOL "" FORCE)

if(NOT DAW_DSP_ONLY)
    FetchContent_MakeAvailable(JUCE tracktion)
endif()

if(DAW_BUILD_TESTS)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
endif()
