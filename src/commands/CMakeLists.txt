file(GLOB_RECURSE commands_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_commands STATIC ${commands_sources})

target_link_libraries(daw_commands PUBLIC daw_model daw_devices daw_modulation daw_audio daw_library daw_plugins PRIVATE daw_engine)
daw_use_precompiled_headers(daw_commands)
