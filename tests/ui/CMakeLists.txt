file(GLOB ui_test_sources CONFIGURE_DEPENDS *_test.cpp *.h)
add_executable(daw_ui_tests ${ui_test_sources}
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
add_executable(daw_ui_bench bench.cpp DemoSong.h LookPage.h OpenShots.h PaintMarks.h PanelShots.h PartsPage.h ../PendingMessages.cpp ../PendingMessages.h RollShots.h ShellShots.h SongShots.h SoundShots.h TimelineBench.h UiFixture.h)
target_include_directories(daw_ui_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(daw_ui_bench PRIVATE daw_ui)
daw_use_precompiled_headers(daw_ui_bench)
