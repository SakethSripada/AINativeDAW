file(GLOB_RECURSE devices_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_devices STATIC ${devices_sources})

target_include_directories(daw_devices PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_devices PUBLIC daw_dsp daw_model daw_sampled)
daw_use_precompiled_headers(daw_devices)
