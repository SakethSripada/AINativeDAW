# Recorded instruments. Kept apart from src/dsp, which has to stay free of libraries that read files.
file(GLOB_RECURSE sampled_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_sampled STATIC ${sampled_sources})

target_include_directories(daw_sampled PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_sampled PUBLIC daw_dsp PRIVATE sfizz_static nlohmann_json::nlohmann_json)
target_compile_features(daw_sampled PUBLIC cxx_std_20)

if(NOT MSVC)
    target_compile_options(daw_sampled PRIVATE -Wall -Wextra -Wshadow)
endif()
