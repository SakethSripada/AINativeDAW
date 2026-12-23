add_executable(daw_ui_tests
    DemoSong.h
    UiFixture.h
    arrangement_test.cpp
    audio_test.cpp
    automation_test.cpp
    browser_test.cpp
    collect_test.cpp
    devices_test.cpp
    document_test.cpp
    editors_test.cpp
    export_panel_test.cpp
    mixer_test.cpp
    notes_test.cpp
    plugin_window_test.cpp
    recording_test.cpp
    review_test.cpp
    settings_test.cpp
    support_test.cpp
    surface_test.cpp
    starter_test.cpp
    transport_test.cpp
    window_test.cpp
    ../../src/app/CollectFiles.cpp
    ../../src/app/Document.cpp
    ../../src/app/SettingsStore.cpp
    ../../src/app/Starter.cpp
    ../main.cpp)

target_include_directories(daw_ui_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(daw_ui_tests PRIVATE daw_ui Catch2::Catch2)
add_dependencies(daw_ui_tests daw_test_plugin_VST3)
target_compile_definitions(daw_ui_tests PRIVATE
    DAW_TEST_PLUGIN_FOLDER="$<TARGET_FILE_DIR:daw_test_plugin_VST3>/../../..")
daw_use_precompiled_headers(daw_ui_tests)
catch_discover_tests(daw_ui_tests)

# Draws the interface into images and measures how long painting takes.
add_executable(daw_ui_bench bench.cpp DemoSong.h PanelShots.h PartsPage.h ShellShots.h UiFixture.h)
target_include_directories(daw_ui_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(daw_ui_bench PRIVATE daw_ui)
daw_use_precompiled_headers(daw_ui_bench)
