juce_add_gui_app(AINativeDAW
    PRODUCT_NAME "AINativeDAW"
    VERSION ${PROJECT_VERSION}
    BUNDLE_ID org.ainativedaw.app
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Recording needs the microphone."
    DOCUMENT_EXTENSIONS song)

target_sources(AINativeDAW PRIVATE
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

target_compile_definitions(AINativeDAW PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:AINativeDAW,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:AINativeDAW,JUCE_VERSION>")

target_link_libraries(AINativeDAW PRIVATE daw_ui daw_mcp daw_plugins)
daw_use_precompiled_headers(AINativeDAW)
daw_add_sounds(AINativeDAW)
