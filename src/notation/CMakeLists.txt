add_library(daw_notation STATIC
    BarMap.cpp
    BarMap.h
    Curve.cpp
    Curve.h
    NoteParser.cpp
    NotePrinter.cpp
    Notes.h
    Pitch.cpp
    Pitch.h
    Time.cpp
    Time.h)

target_include_directories(daw_notation PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_compile_features(daw_notation PUBLIC cxx_std_20)
