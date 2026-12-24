include(Catch)

add_subdirectory(dsp)
add_subdirectory(notation)
add_subdirectory(quit)

if(DAW_DSP_ONLY)
    return()
endif()

add_subdirectory(sampled)
add_subdirectory(plugins/test_plugin)
add_subdirectory(plugins/test_clap)
if(APPLE)
    set(daw_test_clap_file "$<TARGET_BUNDLE_DIR:daw_test_clap>")
else()
    set(daw_test_clap_file "$<TARGET_FILE:daw_test_clap>")
endif()
add_subdirectory(plugins/test_lv2)

# The folders with programs of their own are left out: dsp, notation, ui, bench.
file(GLOB test_sources CONFIGURE_DEPENDS *.cpp *.h ai/*.cpp ai/*.h commands/*.cpp commands/*.h devices/*.cpp devices/*.h engine/*.cpp engine/*.h
    library/*.cpp library/*.h mcp/*.cpp mcp/*.h modulation/*.cpp modulation/*.h names/*.cpp plugins/*.cpp plugins/*.h projects/*.cpp recording/*.cpp recording/*.h)
list(FILTER test_sources EXCLUDE REGEX "mcp/server_test.cpp$")
add_executable(daw_tests ${test_sources} ui/PendingMessages.cpp ui/PendingMessages.h)

target_include_directories(daw_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(daw_tests PRIVATE daw_ai daw_commands daw_devices daw_mcp daw_engine daw_recording Catch2::Catch2)

add_dependencies(daw_tests daw_test_plugin_VST3 daw_test_clap daw_test_lv2)
target_compile_definitions(daw_tests PRIVATE
    DAW_TEST_PLUGIN_FOLDER="$<TARGET_FILE_DIR:daw_test_plugin_VST3>/../../.."
    DAW_TEST_CLAP="${daw_test_clap_file}"
    DAW_TEST_LV2="$<TARGET_FILE:daw_test_lv2>"
    DAW_NAMES_DATA="${CMAKE_CURRENT_SOURCE_DIR}/names/data"
    DAW_AGENTS_GUIDE="${PROJECT_SOURCE_DIR}/docs/agents.md")
set_property(SOURCE projects/older_projects_test.cpp PROPERTY COMPILE_DEFINITIONS DAW_PROJECTS_DATA="${CMAKE_CURRENT_SOURCE_DIR}/projects/data")

daw_use_precompiled_headers(daw_tests)
catch_discover_tests(daw_tests)

# A program of its own, because it needs a running message loop.
add_executable(daw_mcp_server_tests mcp/server_test.cpp)
target_link_libraries(daw_mcp_server_tests PRIVATE daw_mcp Catch2::Catch2)
catch_discover_tests(daw_mcp_server_tests)

# The real programs, as a client uses them.
find_package(Python3 COMPONENTS Interpreter)

if(Python3_FOUND)
    # Looks at the source with git, so it can't say anything about an unpacked archive.
    if(EXISTS ${PROJECT_SOURCE_DIR}/.git)
        add_test(NAME american_spelling COMMAND Python3::Interpreter ${PROJECT_SOURCE_DIR}/tools/spelling/american.py --check)
    endif()

    add_test(NAME mcp_end_to_end
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/mcp/end_to_end.py $<TARGET_FILE:daw-headless> $<TARGET_FILE:daw-mcp>)
    set_tests_properties(mcp_end_to_end PROPERTIES TIMEOUT 120)

    add_test(NAME app_crash
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/app/crash_test.py $<TARGET_FILE:AINativeDAW> $<TARGET_FILE:daw-mcp>)
    set_tests_properties(app_crash PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77)

    add_test(NAME app_packed
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/app/packed_test.py $<TARGET_FILE:AINativeDAW> $<TARGET_FILE:daw-mcp>)
    set_tests_properties(app_packed PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77)

    add_test(NAME app_plugins
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/app/plugins_test.py $<TARGET_FILE:AINativeDAW> $<TARGET_FILE:daw-mcp> ${daw_test_clap_file})
    set_tests_properties(app_plugins PROPERTIES TIMEOUT 240 SKIP_RETURN_CODE 77)
endif()
add_subdirectory(ui)

add_executable(daw_playback_bench bench/playback_bench.cpp)
target_link_libraries(daw_playback_bench PRIVATE daw_commands daw_devices daw_engine)

# For whoever makes presets: measures a folder of them.
add_executable(daw_preset_gates presets/main.cpp library/PresetGates.cpp)
target_include_directories(daw_preset_gates PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_preset_gates PRIVATE daw_commands)

# For whoever changes how plugins are hosted: puts installed ones through their paces.
add_executable(daw_plugin_check plugins/check/main.cpp plugins/check/PluginCheck.cpp ui/PendingMessages.cpp)
target_link_libraries(daw_plugin_check PRIVATE daw_ui)
daw_use_precompiled_headers(daw_plugin_check)
