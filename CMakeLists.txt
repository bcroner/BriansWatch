cmake_minimum_required(VERSION 3.20)
project(BriansWatch VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(brianswatch STATIC
    src/bw_clock.c src/bw_heart.c src/bw_steps.c src/bw_input.c src/bw_device.c)
target_include_directories(brianswatch PUBLIC include)
target_compile_options(brianswatch PRIVATE -Wall -Wextra -Wconversion -Wno-sign-conversion)

# Made-up sensor signals. Kept out of the library so a real watch can't link them by accident.
add_library(brianswatch_synth STATIC src/bw_synth.c)
target_link_libraries(brianswatch_synth PUBLIC brianswatch)

enable_testing()
add_executable(test_device tests/test_device.cpp)
target_link_libraries(test_device PRIVATE brianswatch_synth)
add_test(NAME device COMMAND test_device)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME board COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/board.py --check)
endif()
