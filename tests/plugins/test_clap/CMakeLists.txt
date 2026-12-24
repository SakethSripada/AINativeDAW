# CLAP plugins in one plain file, to test hosting without a framework in between.
add_library(daw_test_clap MODULE TestClap.cpp)
target_include_directories(daw_test_clap SYSTEM PRIVATE ${clap_SOURCE_DIR}/include)
set_target_properties(daw_test_clap PROPERTIES PREFIX "" OUTPUT_NAME "Test Set" SUFFIX ".clap" CXX_VISIBILITY_PRESET hidden)

# On a Mac a CLAP plugin is a bundle.
if(APPLE)
    set_target_properties(daw_test_clap PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION clap MACOSX_BUNDLE_GUI_IDENTIFIER com.example.testset)
endif()
