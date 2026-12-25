# JUCE and Tracktion Engine compiled once. Everything else links to this rather
# than to the JUCE modules, which would recompile them for every target.
add_library(daw_platform STATIC)

target_link_libraries(daw_platform
    PRIVATE
        tracktion::tracktion_engine
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags)

target_compile_definitions(daw_platform
    PUBLIC
        JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_LV2=1
        $<$<PLATFORM_ID:Darwin>:JUCE_PLUGINHOST_AU=1>
        $<$<AND:$<PLATFORM_ID:Darwin>,$<BOOL:${DAW_MAC_PAINT_PARTS}>>:JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS=1>
        $<$<PLATFORM_ID:Windows>:JUCE_ASIO=1>
        $<$<PLATFORM_ID:Linux>:JUCE_JACK=1>
        $<$<PLATFORM_ID:Linux>:JUCE_JACK_CLIENT_NAME="SpritzDAW">
        JUCE_MODAL_LOOPS_PERMITTED=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=0
        TRACKTION_ENABLE_TIMESTRETCH_SIGNALSMITH=1
        $<$<CONFIG:Debug>:DEBUG=1>
        $<$<CONFIG:Debug>:_DEBUG=1>
        $<$<NOT:$<CONFIG:Debug>>:NDEBUG=1>
    INTERFACE
        $<TARGET_PROPERTY:daw_platform,COMPILE_DEFINITIONS>)

target_include_directories(daw_platform SYSTEM
    INTERFACE $<TARGET_PROPERTY:daw_platform,INCLUDE_DIRECTORIES>)

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    # JUCE links this for a host of Audio Units only if its own CMake functions set PLUGINHOST_AU.
    target_link_libraries(daw_platform PUBLIC "-framework CoreAudioKit")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # The engine uses atomics wider than the CPU supports natively.
    target_link_libraries(daw_platform PUBLIC atomic)
endif()

# Parsing Tracktion's headers takes most of the time of compiling a small file, so
# targets that use them share one precompiled header.
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/precompiled.cpp "")
add_library(daw_precompiled OBJECT ${CMAKE_CURRENT_BINARY_DIR}/precompiled.cpp)
target_link_libraries(daw_precompiled PRIVATE daw_platform)
target_compile_features(daw_precompiled PRIVATE cxx_std_20)
target_precompile_headers(daw_precompiled PRIVATE <tracktion_engine/tracktion_engine.h>)

function(daw_use_precompiled_headers target)
    target_precompile_headers(${target} REUSE_FROM daw_precompiled)

    # CMake compiles executables with -fPIE, which can't use a header compiled with -fPIC.
    get_target_property(type ${target} TYPE)
    if(type STREQUAL "EXECUTABLE" AND NOT MSVC)
        target_compile_options(${target} PRIVATE -fPIC)
    endif()
endfunction()
