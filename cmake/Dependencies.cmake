# Third-party sources, pinned to exact commits so every build is reproducible.
#
# To build against a local checkout instead of downloading, configure with
#   -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
#   -DFETCHCONTENT_SOURCE_DIR_TRACKTION=/path/to/tracktion_engine

include(FetchContent)

# Our changes to a dependency are kept as a patch, each marked "DAW:" in the source. A
# checkout of your own isn't changed behind your back, so there you apply it yourself.
function(daw_apply_patch directory patch)
    find_package(Git REQUIRED)
    execute_process(COMMAND ${GIT_EXECUTABLE} apply --reverse --check ${patch}
        WORKING_DIRECTORY ${directory} RESULT_VARIABLE is_missing OUTPUT_QUIET ERROR_QUIET)

    if(NOT is_missing)
        return()
    endif()

    if(FETCHCONTENT_SOURCE_DIR_TRACKTION)
        message(FATAL_ERROR "Apply the patch first: git -C ${directory} apply ${patch}")
    endif()

    execute_process(COMMAND ${GIT_EXECUTABLE} apply ${patch}
        WORKING_DIRECTORY ${directory} COMMAND_ERROR_IS_FATAL ANY)
endfunction()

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

FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG 55f93686c01528224f448c19128836e7df245f72    # 3.12.0
    EXCLUDE_FROM_ALL)

# Headers only, and it has no CMake project to add.
FetchContent_Declare(asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG 231cb29bab30f82712fcd54faaea42424cc6e710    # 1.36.0
    EXCLUDE_FROM_ALL)

# FFTPACK licence (BSD style). Its own build adds tests and several CPU variants, so
# SOURCE_SUBDIR points nowhere and the two files needed are compiled below.
FetchContent_Declare(pffft
    GIT_REPOSITORY https://github.com/marton78/pffft.git
    GIT_TAG c136dfb36314058c8e2fcbca5cd5a113b083ea26
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)

FetchContent_MakeAvailable(pffft)
add_library(daw_pffft STATIC ${pffft_SOURCE_DIR}/src/pffft.c ${pffft_SOURCE_DIR}/src/pffft_common.c)
target_include_directories(daw_pffft SYSTEM PUBLIC ${pffft_SOURCE_DIR}/include
    PRIVATE ${pffft_SOURCE_DIR}/include/pffft)
target_compile_definitions(daw_pffft
    PUBLIC PFFFT_STATIC_DEFINE
    PRIVATE PFFFT_COMMON_NO_DOUBLE PFFFT_DISABLE_WIDE _USE_MATH_DEFINES)

set(TE_ADD_EXAMPLES OFF CACHE BOOL "" FORCE)

if(NOT DAW_DSP_ONLY)
    FetchContent_MakeAvailable(JUCE tracktion nlohmann_json asio)
    daw_apply_patch(${tracktion_SOURCE_DIR} ${CMAKE_CURRENT_LIST_DIR}/patches/tracktion.patch)
endif()

if(DAW_BUILD_TESTS)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
endif()
