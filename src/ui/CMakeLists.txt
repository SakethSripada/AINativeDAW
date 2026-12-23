juce_add_binary_data(daw_ui_data
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES ${PROJECT_SOURCE_DIR}/assets/fonts/IBMPlexSans.ttf)

file(GLOB_RECURSE ui_sources CONFIGURE_DEPENDS *.cpp *.h)
add_library(daw_ui STATIC ${ui_sources})

target_include_directories(daw_ui PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_ui PUBLIC daw_ai daw_commands daw_engine daw_recording PRIVATE daw_ui_data)
daw_use_precompiled_headers(daw_ui)
