file(GLOB_RECURSE modulation_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_modulation STATIC ${modulation_sources})

target_include_directories(daw_modulation PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_modulation PUBLIC daw_dsp daw_devices daw_model)
daw_use_precompiled_headers(daw_modulation)
