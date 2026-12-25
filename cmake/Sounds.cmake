# The recorded instruments that come with the application. tools/sounds makes them, and they are kept as one
# archive among the files of a release of this repository, because they are too large for git.
#
#   -DDAW_SOUND_ARCHIVE=<file>    uses an archive on this machine
#   -DDAW_FETCH_SOUNDS=ON         gets it from the release, with GitHub's gh tool, which has to be signed in
#
# Without either the application is built without them. It works, but has no piano. The starter samples are always made.

set(DAW_SOUND_RELEASE sounds-1)
set(DAW_SOUND_SHA256 40265ecfcf19f322e582f8cc67e8ac91cf6efc65bf5052c2b56fb1f82eb346be)

set(DAW_SOUND_ARCHIVE "" CACHE FILEPATH "Archive with the sound packs that go into the application")
option(DAW_FETCH_SOUNDS "Get the sound packs from the release ${DAW_SOUND_RELEASE}" OFF)

set(archive ${DAW_SOUND_ARCHIVE})
set(DAW_SOUND_FOLDER "")

if(DAW_FETCH_SOUNDS AND NOT archive)
    set(archive ${CMAKE_BINARY_DIR}/${DAW_SOUND_RELEASE}.zip)
    set(found "")
    if(EXISTS ${archive})
        file(SHA256 ${archive} found)
    endif()

    if(NOT found STREQUAL DAW_SOUND_SHA256)
        find_program(DAW_GH gh REQUIRED)
        execute_process(COMMAND ${DAW_GH} release download ${DAW_SOUND_RELEASE} --pattern ${DAW_SOUND_RELEASE}.zip --output ${archive} --clobber
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR} COMMAND_ERROR_IS_FATAL ANY)
    endif()
endif()

if(archive)
    # Checks the checksum, and unpacks again only when that changes.
    cmake_path(ABSOLUTE_PATH archive BASE_DIRECTORY ${PROJECT_SOURCE_DIR})
    FetchContent_Declare(daw_sounds URL ${archive} URL_HASH SHA256=${DAW_SOUND_SHA256} DOWNLOAD_NO_PROGRESS ON SOURCE_SUBDIR none)
    FetchContent_MakeAvailable(daw_sounds)
    set(DAW_SOUND_FOLDER ${daw_sounds_SOURCE_DIR})
else()
    message(STATUS "The application is built without recorded instruments; see cmake/Sounds.cmake")
endif()

# Puts the packs where sampled::packsThatCameWith looks: the resources of a bundle, or else beside the program. The starter
# samples are made here, with our own instruments. It is a step of its own, so that linking the program again doesn't repeat it.
function(daw_add_sounds target)
    if(APPLE)
        set(place $<TARGET_BUNDLE_CONTENT_DIR:${target}>/Resources/Sounds)
    else()
        set(place $<TARGET_FILE_DIR:${target}>/Sounds)
    endif()

    set(copy "")
    if(DAW_SOUND_FOLDER)
        set(copy COMMAND ${CMAKE_COMMAND} -E copy_directory ${DAW_SOUND_FOLDER} ${place})
    endif()

    # Not again whenever the tool is linked: its audio only changes with these.
    file(GLOB sources CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/assets/patterns/*/*.pattern ${PROJECT_SOURCE_DIR}/tools/sounds/Starters.cpp)
    set(stamp ${CMAKE_CURRENT_BINARY_DIR}/${DAW_SOUND_SHA256}.stamp)
    add_custom_command(OUTPUT ${stamp}
        COMMAND ${CMAKE_COMMAND} -E rm -rf ${place}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${place}
        ${copy}
        COMMAND daw-sounds starters ${place}
        COMMAND ${CMAKE_COMMAND} -E touch ${stamp}
        DEPENDS ${sources}
        COMMENT "Copying the sound packs and making the starter samples")
    add_custom_target(${target}_sounds DEPENDS ${stamp})
    add_dependencies(${target}_sounds daw-sounds)
    add_dependencies(${target} ${target}_sounds)
endfunction()
