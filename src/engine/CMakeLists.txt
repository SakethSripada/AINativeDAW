add_library(daw_engine STATIC
    AudioDevice.cpp
    AudioDevice.h
    Backups.cpp
    Backups.h
    Comparison.cpp
    Comparison.h
    EngineHost.cpp
    EngineHost.h
    Export.cpp
    Export.h
    Exporter.h
    FileWorker.h
    MixAnalysis.cpp
    MixAnalysis.h
    OutputStage.cpp
    OutputStage.h
    ProjectFile.cpp
    ProjectFile.h
    Recovery.cpp
    Recovery.h
    ReversedFiles.cpp
    ReversedFiles.h
    SoundPlayer.cpp
    SoundPlayer.h
    StemTracks.cpp
    StemTracks.h
    TrackTap.h
    Transport.cpp
    Transport.h)

target_include_directories(daw_engine PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_engine PUBLIC daw_model PRIVATE daw_devices daw_dsp)
daw_use_precompiled_headers(daw_engine)
