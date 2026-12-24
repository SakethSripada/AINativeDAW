# A program of its own, because it counts allocations as the tests of the other devices do.
file(GLOB sampled_test_sources CONFIGURE_DEPENDS *_test.cpp *.h)
add_executable(daw_sampled_tests ${sampled_test_sources} ../dsp/DeviceTests.cpp ../Allocations.cpp)
target_link_libraries(daw_sampled_tests PRIVATE daw_sampled Catch2::Catch2WithMain)
target_include_directories(daw_sampled_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../dsp)
catch_discover_tests(daw_sampled_tests)
