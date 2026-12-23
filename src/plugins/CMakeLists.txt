add_library(daw_plugins STATIC
    PluginLibrary.cpp
    PluginLibrary.h
    PluginParameters.cpp
    PluginParameters.h)

target_include_directories(daw_plugins PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_plugins PUBLIC daw_model)
daw_use_precompiled_headers(daw_plugins)
