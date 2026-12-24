add_executable(daw-headless main.cpp)
target_link_libraries(daw-headless PRIVATE daw_mcp daw_engine daw_plugins)
daw_use_precompiled_headers(daw-headless)
