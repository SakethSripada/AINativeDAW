file(GLOB_RECURSE ai_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_ai STATIC ${ai_sources})

target_link_libraries(daw_ai PUBLIC daw_commands)
daw_use_precompiled_headers(daw_ai)
