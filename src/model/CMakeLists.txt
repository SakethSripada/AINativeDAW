file(GLOB_RECURSE model_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_model STATIC ${model_sources})

target_include_directories(daw_model PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_model PUBLIC daw_platform daw_notation daw_dsp)
daw_use_precompiled_headers(daw_model)
