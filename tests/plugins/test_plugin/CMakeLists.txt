juce_add_plugin(daw_test_plugin
    FORMATS VST3
    PRODUCT_NAME "Test Plugin"
    COMPANY_NAME "Test Company"
    BUNDLE_ID "com.example.testplugin"
    PLUGIN_MANUFACTURER_CODE Test
    PLUGIN_CODE Tst1
    VST3_AUTO_MANIFEST FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(daw_test_plugin PRIVATE TestPlugin.cpp)

target_compile_definitions(daw_test_plugin PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(daw_test_plugin
    PRIVATE juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags)
