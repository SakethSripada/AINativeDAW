file(GLOB_RECURSE recording_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_recording STATIC ${recording_sources})

target_include_directories(daw_recording PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_recording PUBLIC daw_commands daw_engine)
daw_use_precompiled_headers(daw_recording)
