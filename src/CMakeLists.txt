add_subdirectory(dsp)
add_subdirectory(notation)

if(DAW_DSP_ONLY)
    return()
endif()

add_subdirectory(platform)
add_subdirectory(engine)
add_subdirectory(model)
add_subdirectory(commands)
add_subdirectory(ai)
add_subdirectory(mcp)
add_subdirectory(host)
