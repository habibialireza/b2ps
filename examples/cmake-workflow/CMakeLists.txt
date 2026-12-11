cmake_minimum_required(VERSION 3.16)
project(b2ps_workflow_probe LANGUAGES CXX)

add_executable(workflow_probe probe.cpp)
target_compile_features(workflow_probe PRIVATE cxx_std_17)

enable_testing()
add_test(NAME workflow-probe COMMAND workflow_probe
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
