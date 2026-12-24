# LV2 plugins without a framework in between: a bundle with the code and two files that describe it.
add_library(daw_test_lv2 MODULE TestLv2.cpp)
target_include_directories(daw_test_lv2 SYSTEM PRIVATE ${juce_SOURCE_DIR}/modules/juce_audio_processors_headless/format_types/LV2_SDK/lv2)
set(bundle "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/Test.lv2")
set_target_properties(daw_test_lv2 PROPERTIES PREFIX "" OUTPUT_NAME "test" CXX_VISIBILITY_PRESET hidden LIBRARY_OUTPUT_DIRECTORY "${bundle}")
file(READ manifest.ttl manifest)
file(GENERATE OUTPUT "${bundle}/manifest.ttl" CONTENT "${manifest}")
file(GENERATE OUTPUT "${bundle}/plugins.ttl" INPUT "${CMAKE_CURRENT_SOURCE_DIR}/plugins.ttl")
