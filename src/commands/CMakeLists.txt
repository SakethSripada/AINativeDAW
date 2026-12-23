add_library(daw_commands STATIC
    DeviceCommands.cpp
    DeviceCommands.h
    NoteCommands.cpp
    NoteCommands.h
    NoteFilter.cpp
    NoteFilter.h
    PatternCommands.cpp
    PatternCommands.h
    PluginCommands.cpp
    PluginCommands.h
    PresetCommands.cpp
    PresetCommands.h
    Properties.cpp
    Properties.h
    Query.cpp
    Query.h
    Registry.cpp
    Registry.h
    Script.cpp
    Script.h
    ScriptRunner.cpp
    ScriptRunner.h
    Selection.cpp
    Selection.h
    Session.cpp
    Session.h
    SongCommands.cpp
    SongCommands.h
    TrackCommands.cpp
    TrackCommands.h
    Transaction.cpp
    Transaction.h
    Values.cpp
    Values.h)

target_link_libraries(daw_commands PUBLIC daw_model daw_devices daw_library daw_plugins)
daw_use_precompiled_headers(daw_commands)
