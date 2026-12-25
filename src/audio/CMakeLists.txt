file(GLOB_RECURSE audio_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_audio STATIC ${audio_sources})

target_include_directories(daw_audio PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_audio PUBLIC daw_model daw_dsp PRIVATE daw_lame)
daw_use_precompiled_headers(daw_audio)
