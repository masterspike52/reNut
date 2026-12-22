# Also configurable directly with cmake -S tests -B out/timing, without the SDK or game.
cmake_minimum_required(VERSION 3.25)
project(renut_timing LANGUAGES CXX)

add_executable(renut_physics_tests physics_timing.cpp)
target_compile_features(renut_physics_tests PRIVATE cxx_std_17)
target_include_directories(renut_physics_tests PRIVATE ../src)

if(PROJECT_IS_TOP_LEVEL)
    enable_testing()
    add_test(NAME physics_timing COMMAND renut_physics_tests)
endif()
