# Third-party sources, pinned to exact commits so every build is reproducible.
#
# To build against a local checkout instead of downloading, configure with
#   -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
#   -DFETCHCONTENT_SOURCE_DIR_TRACKTION=/path/to/tracktion_engine

include(FetchContent)

# Our changes to a dependency are kept as a patch, each marked "DAW:" in the source. A
# checkout of your own isn't changed behind your back, so there you apply it yourself.
function(daw_apply_patch name directory patch)
    find_package(Git REQUIRED)
    execute_process(COMMAND ${GIT_EXECUTABLE} apply --reverse --check ${patch}
        WORKING_DIRECTORY ${directory} RESULT_VARIABLE is_missing OUTPUT_QUIET ERROR_QUIET)

    if(NOT is_missing)
        return()
    endif()

    string(TOUPPER ${name} name)
    if(FETCHCONTENT_SOURCE_DIR_${name})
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

# The interface of CLAP plugins. Headers only; its CMake would add an example.
FetchContent_Declare(clap
    GIT_REPOSITORY https://github.com/free-audio/clap.git
    GIT_TAG cd94482ba5941ae410809b6fbaed3bc851044270    # 1.2.9
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)

# FFTPACK license (BSD style). Its own build adds tests and several CPU variants, so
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

# Writes MP3. Only its library is compiled, without the program, the decoder and the assembly.
FetchContent_Declare(lame
    GIT_REPOSITORY https://github.com/rbrito/lame.git
    GIT_TAG 5af1d9d8ae0a1b1ffb8202e19b3e7a1b8712cdf2
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL)

FetchContent_MakeAvailable(lame)
file(GLOB lame_sources ${lame_SOURCE_DIR}/libmp3lame/*.c)
add_library(daw_lame STATIC ${lame_sources})
target_include_directories(daw_lame SYSTEM PUBLIC ${lame_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_LIST_DIR}/lame ${lame_SOURCE_DIR}/libmp3lame ${lame_SOURCE_DIR}/mpglib)
target_compile_definitions(daw_lame PRIVATE HAVE_CONFIG_H $<$<C_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
target_compile_options(daw_lame PRIVATE $<IF:$<C_COMPILER_ID:MSVC>,/w,-w>)

# Plays the recorded instruments. Its CMake asks for these four libraries by tag; a declaration
# that comes first wins, so they are pinned here.
FetchContent_Declare(sfizz
    GIT_REPOSITORY https://github.com/sfztools/sfizz.git
    GIT_TAG 1d74c1e35749106504d20674d7b858ab76d64e52
    SOURCE_SUBDIR none                                  # added below, after our patch
    EXCLUDE_FROM_ALL)

FetchContent_Declare(absl
    GIT_REPOSITORY https://github.com/abseil/abseil-cpp.git
    GIT_TAG 2065f4ded0558c6f89fee67c8e5228feb4eb960e    # 20260817.0
    GIT_SUBMODULES ""
    EXCLUDE_FROM_ALL SYSTEM)

FetchContent_Declare(SIMDE
    GIT_REPOSITORY https://github.com/simd-everywhere/simde.git
    GIT_TAG 71fd833d9666141edcd1d3c109a80e228303d8d7    # 0.8.2
    GIT_SUBMODULES ""
    SOURCE_SUBDIR none
    EXCLUDE_FROM_ALL SYSTEM)

FetchContent_Declare(pugixml
    GIT_REPOSITORY https://github.com/zeux/pugixml.git
    GIT_TAG ee86beb30e4973f5feffe3ce63bfa4fbadf72f38    # 1.15
    GIT_SUBMODULES ""
    EXCLUDE_FROM_ALL SYSTEM)

FetchContent_Declare(WavPack
    GIT_REPOSITORY https://github.com/dbry/WavPack.git
    GIT_TAG 5803634a030e2a11dba602ba057b89cc34486c67    # 5.9.0
    GIT_SUBMODULES ""
    EXCLUDE_FROM_ALL SYSTEM)

set(TE_ADD_EXAMPLES OFF CACHE BOOL "" FORCE)

if(NOT DAW_DSP_ONLY)
    FetchContent_MakeAvailable(JUCE tracktion nlohmann_json asio clap)
    daw_apply_patch(juce ${juce_SOURCE_DIR} ${CMAKE_CURRENT_LIST_DIR}/patches/juce.patch)
    daw_apply_patch(tracktion ${tracktion_SOURCE_DIR} ${CMAKE_CURRENT_LIST_DIR}/patches/tracktion.patch)

    foreach(option ENABLE_LTO SFIZZ_JACK SFIZZ_RENDER SFIZZ_UNRANDOMIZE SFIZZ_SHARED SFIZZ_INSTALL)
        set(${option} OFF CACHE BOOL "" FORCE)
    endforeach()

    set(ABSL_MSVC_STATIC_RUNTIME ON CACHE BOOL "" FORCE)      # as for everything else here
    FetchContent_MakeAvailable(sfizz)
    daw_apply_patch(sfizz ${sfizz_SOURCE_DIR} ${CMAKE_CURRENT_LIST_DIR}/patches/sfizz.patch)
    add_subdirectory(${sfizz_SOURCE_DIR} ${sfizz_BINARY_DIR} EXCLUDE_FROM_ALL SYSTEM)
endif()

if(DAW_BUILD_TESTS)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
endif()
