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
    ai/proposals_test.cpp
    commands/automation_test.cpp
    commands/clips_test.cpp
    commands/gesture_test.cpp
    commands/history_test.cpp
    commands/routing_test.cpp
    commands/script_test.cpp
    commands/SessionFixture.h
    commands/section_test.cpp
    commands/session_test.cpp
    devices/device_plugin_test.cpp
    devices/names_test.cpp
    engine/comparison_test.cpp
    engine/export_test.cpp
    engine/mix_analysis_test.cpp
    engine/project_file_test.cpp
    engine/sound_player_test.cpp
    engine/recovery_test.cpp
    library/presets_test.cpp
    library/sounds_test.cpp
    mcp/protocol_test.cpp
    mcp/tools_test.cpp

    plugins/plugin_test.cpp
    recording/recorder_test.cpp)

target_include_directories(daw_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(daw_tests PRIVATE daw_ai daw_commands daw_devices daw_mcp daw_engine daw_recording Catch2::Catch2)

add_dependencies(daw_tests daw_test_plugin_VST3)
target_compile_definitions(daw_tests PRIVATE
    DAW_TEST_PLUGIN_FOLDER="$<TARGET_FILE_DIR:daw_test_plugin_VST3>/../../..")

daw_use_precompiled_headers(daw_tests)
catch_discover_tests(daw_tests)

# A program of its own, because it needs a running message loop.
add_executable(daw_mcp_server_tests mcp/server_test.cpp)
target_link_libraries(daw_mcp_server_tests PRIVATE daw_mcp Catch2::Catch2)
catch_discover_tests(daw_mcp_server_tests)

# The real programs, as a client uses them.
find_package(Python3 COMPONENTS Interpreter)

if(Python3_FOUND)
    add_test(NAME mcp_end_to_end
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/mcp/end_to_end.py $<TARGET_FILE:daw-headless> $<TARGET_FILE:daw-mcp>)
    set_tests_properties(mcp_end_to_end PROPERTIES TIMEOUT 120)

    add_test(NAME app_crash
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/app/crash_test.py $<TARGET_FILE:AINativeDAW> $<TARGET_FILE:daw-mcp>)
    set_tests_properties(app_crash PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77)
endif()
add_subdirectory(ui)

add_executable(daw_playback_bench bench/playback_bench.cpp)
target_link_libraries(daw_playback_bench PRIVATE daw_commands daw_devices daw_engine)
