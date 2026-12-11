cmake_minimum_required(VERSION 3.16)
project(b2ps LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(b2ps_core STATIC b2ps.cpp powershell.cpp)
target_compile_features(b2ps_core PUBLIC cxx_std_17)
target_include_directories(b2ps_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(b2ps main.cpp)
target_link_libraries(b2ps PRIVATE b2ps_core)

include(CTest)
option(B2PS_COMPONENT_TESTS "Enable the Python component tests" OFF)
if(BUILD_TESTING)
    find_package(Catch2 3 CONFIG REQUIRED)
    add_executable(b2ps_unit tests/test_core.cpp)
    target_link_libraries(b2ps_unit PRIVATE b2ps_core Catch2::Catch2WithMain)
    add_test(NAME b2ps.unit COMMAND b2ps_unit)

    if(B2PS_COMPONENT_TESTS)
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        add_test(NAME b2ps.component
            COMMAND "${CMAKE_COMMAND}" -E env "B2PS_TEST_EXECUTABLE=$<TARGET_FILE:b2ps>"
                    "${Python3_EXECUTABLE}" -m unittest discover
                    -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -v)
    endif()
endif()
