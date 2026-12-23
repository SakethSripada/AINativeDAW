add_library(daw_model STATIC
    AudioClips.cpp
    AudioClips.h
    Clips.cpp
    Clips.h
    Ids.h
    MusicalKey.cpp
    MusicalKey.h
    NoteExpression.h
    Patterns.cpp
    Patterns.h
    Project.cpp
    Project.h
    Ref.cpp
    Ref.h
    Sections.cpp
    Sections.h)

target_include_directories(daw_model PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_model PUBLIC daw_platform daw_notation)
daw_use_precompiled_headers(daw_model)
