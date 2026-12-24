file(GLOB_RECURSE engine_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_engine STATIC ${engine_sources})

target_include_directories(daw_engine PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_engine PUBLIC daw_model daw_dsp PRIVATE daw_commands daw_library daw_devices daw_sampled daw_modulation)
daw_use_precompiled_headers(daw_engine)
