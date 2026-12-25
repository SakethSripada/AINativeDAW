# For whoever makes sound packs. build.py calls it, and it measures finished packs.
add_executable(daw-sounds main.cpp SoundCheck.cpp SoundCheck.h Starters.cpp Starters.h)
target_link_libraries(daw-sounds PRIVATE daw_commands daw_engine)
daw_use_precompiled_headers(daw-sounds)
