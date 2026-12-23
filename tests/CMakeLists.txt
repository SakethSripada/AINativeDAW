include(Catch)

add_subdirectory(dsp)

if(DAW_DSP_ONLY)
    return()
endif()

add_executable(daw_tests
    main.cpp
    engine_smoke_test.cpp
    patterns_test.cpp)

target_link_libraries(daw_tests PRIVATE daw_engine daw_model Catch2::Catch2)

catch_discover_tests(daw_tests)
