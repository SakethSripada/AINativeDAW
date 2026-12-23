add_library(daw_engine STATIC
    EngineHost.cpp
    EngineHost.h)

target_include_directories(daw_engine PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_engine PUBLIC daw_platform PRIVATE daw_model)
