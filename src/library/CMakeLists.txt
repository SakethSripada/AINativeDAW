file(GLOB factory_presets CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/assets/presets/*/*.preset)
juce_add_binary_data(daw_factory_presets
    HEADER_NAME FactoryPresets.h
    NAMESPACE FactoryPresets
    SOURCES ${factory_presets})

file(GLOB ready_patterns CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/assets/patterns/*/*.pattern)
juce_add_binary_data(daw_ready_patterns
    HEADER_NAME ReadyPatternFiles.h
    NAMESPACE ReadyPatternFiles
    SOURCES ${ready_patterns})

file(GLOB_RECURSE library_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_library STATIC ${library_sources})

target_include_directories(daw_library PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_library PUBLIC daw_devices PRIVATE daw_modulation daw_factory_presets daw_ready_patterns)
daw_use_precompiled_headers(daw_library)
