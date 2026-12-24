# What a worker reads must still be there when the program ends. Its times fall into different parts of the work.
add_executable(daw_quit_test main.cpp)
target_link_libraries(daw_quit_test PRIVATE daw_dsp)

foreach(milliseconds 0 20 60 100 150 250)
    add_test(NAME "quitting after ${milliseconds} ms of background work" COMMAND daw_quit_test ${milliseconds})
endforeach()
