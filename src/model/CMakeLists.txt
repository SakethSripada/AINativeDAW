add_library(daw_model STATIC
    Ids.h
    Patterns.cpp
    Patterns.h
    Project.cpp
    Project.h
    Ref.cpp
    Ref.h)

target_include_directories(daw_model PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_model PUBLIC daw_platform daw_notation)
