add_library(daw_engine STATIC
    AudioDevice.cpp
    AudioDevice.h
    EngineHost.cpp
    EngineHost.h
    Export.cpp
    Export.h
    OutputLoudness.cpp
    OutputLoudness.h
    ProjectFile.cpp
    ProjectFile.h
    Transport.cpp
    Transport.h)

target_include_directories(daw_engine PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_engine PUBLIC daw_model daw_dsp PRIVATE daw_devices)
daw_use_precompiled_headers(daw_engine)
