# Plain C++20. Nothing here may include JUCE or Tracktion headers.
file(GLOB_RECURSE DSP_SOURCES CONFIGURE_DEPENDS *.h *.cpp)
add_library(daw_dsp STATIC ${DSP_SOURCES})
target_include_directories(daw_dsp PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_dsp PRIVATE daw_pffft)
target_compile_features(daw_dsp PUBLIC cxx_std_20)

if(NOT MSVC)
    target_compile_options(daw_dsp PRIVATE -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion)

    # Compilers assume by default that programs read errno and floating-point exception flags,
    # which stops them vectorising loops with a condition or square root. Results don't change.
    target_compile_options(daw_dsp PRIVATE -fno-math-errno -fno-trapping-math)
endif()
