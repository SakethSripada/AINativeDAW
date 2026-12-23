add_subdirectory(dsp)

if(DAW_DSP_ONLY)
    return()
endif()

add_subdirectory(platform)
add_subdirectory(engine)
add_subdirectory(model)
