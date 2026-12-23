add_subdirectory(dsp)
add_subdirectory(notation)

if(DAW_DSP_ONLY)
    return()
endif()

add_subdirectory(platform)
add_subdirectory(engine)
add_subdirectory(model)
add_subdirectory(devices)
add_subdirectory(plugins)
add_subdirectory(commands)
