file(GLOB_RECURSE plugins_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_plugins STATIC ${plugins_sources})

target_include_directories(daw_plugins PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_include_directories(daw_plugins SYSTEM PRIVATE ${clap_SOURCE_DIR}/include)
target_link_libraries(daw_plugins PUBLIC daw_model)
daw_use_precompiled_headers(daw_plugins)
