juce_add_gui_app(SpritzDAW
    PRODUCT_NAME "SpritzDAW"
    VERSION ${PROJECT_VERSION}
    BUNDLE_ID org.spritzdaw.app
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Recording needs the microphone."
    DOCUMENT_EXTENSIONS song)

target_sources(SpritzDAW PRIVATE
    Autosave.cpp
    Autosave.h
    CollectFiles.cpp
    CollectFiles.h
    Document.cpp
    Document.h
    Main.cpp
    MainWindow.cpp
    MainWindow.h
    MainWindowFiles.cpp
    RecentSongs.cpp
    RecentSongs.h
    SettingsStore.cpp
    SettingsStore.h
    Starter.cpp
    Starter.h
    ToolWindow.h)

target_compile_definitions(SpritzDAW PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:SpritzDAW,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:SpritzDAW,JUCE_VERSION>")

target_link_libraries(SpritzDAW PRIVATE daw_ui daw_mcp daw_plugins)
daw_use_precompiled_headers(SpritzDAW)
daw_add_sounds(SpritzDAW)
