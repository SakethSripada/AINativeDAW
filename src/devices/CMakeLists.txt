add_library(daw_devices STATIC
    Catalog.cpp
    Catalog.h
    DevicePlugin.cpp
    DevicePlugin.h
    NoteInput.cpp
    NoteInput.h
    SampleLoader.cpp
    SampleLoader.h)

target_include_directories(daw_devices PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(daw_devices PUBLIC daw_dsp daw_model)
daw_use_precompiled_headers(daw_devices)
