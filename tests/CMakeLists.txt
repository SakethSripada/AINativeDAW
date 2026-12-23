include(Catch)

add_subdirectory(dsp)
add_subdirectory(notation)

if(DAW_DSP_ONLY)
    return()
endif()

add_subdirectory(plugins/test_plugin)

add_executable(daw_tests
    main.cpp
    EngineFixture.h
    engine_smoke_test.cpp
    patterns_test.cpp
    commands/gesture_test.cpp
    commands/script_test.cpp
    commands/session_test.cpp
    devices/device_plugin_test.cpp
    engine/project_file_test.cpp
    plugins/plugin_test.cpp)

target_include_directories(daw_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(daw_tests PRIVATE daw_commands daw_devices daw_engine Catch2::Catch2)

add_dependencies(daw_tests daw_test_plugin_VST3)
target_compile_definitions(daw_tests PRIVATE
    DAW_TEST_PLUGIN_FOLDER="$<TARGET_FILE_DIR:daw_test_plugin_VST3>/../../..")

daw_use_precompiled_headers(daw_tests)
catch_discover_tests(daw_tests)

add_subdirectory(ui)
