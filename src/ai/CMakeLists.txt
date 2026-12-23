add_library(daw_ai STATIC
    Proposals.cpp
    Proposals.h
    ScriptParts.cpp
    ScriptParts.h)

target_link_libraries(daw_ai PUBLIC daw_commands)
daw_use_precompiled_headers(daw_ai)
