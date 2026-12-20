cmake_minimum_required(VERSION 3.16)
project(Sirius VERSION 1.4 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SIRIUS_STRICT "Treat warnings as errors" OFF)
option(SIRIUS_BENCHMARKS "Build optional benchmarks" OFF)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
    if(SIRIUS_STRICT)
        add_compile_options(-Werror)
    endif()
endif()

add_library(sirius_core STATIC
    src/core.cpp src/bPlusTree.cpp src/binaryStorage.cpp)
target_include_directories(sirius_core PUBLIC include)

add_executable(sirius
    src/main.cpp src/session.cpp src/databaseManager.cpp src/error.cpp
    src/helper.cpp src/parser.cpp src/queryExecutor.cpp src/tokenizer.cpp)
target_link_libraries(sirius PRIVATE sirius_core)

if(SIRIUS_BENCHMARKS)
    add_executable(sirius_benchmark benchmarks/search.cpp)
    add_executable(sirius_bplus_benchmark benchmarks/range.cpp)
    target_link_libraries(sirius_benchmark PRIVATE sirius_core)
    target_link_libraries(sirius_bplus_benchmark PRIVATE sirius_core)
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        foreach(suite regression features advanced)
            add_test(NAME ${suite} COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/${suite}.py $<TARGET_FILE:sirius>)
        endforeach()
        foreach(demo Demo.sirius Advanced.sql)
            add_test(NAME ${demo} COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/regression.py $<TARGET_FILE:sirius>
                ${CMAKE_CURRENT_SOURCE_DIR}/${demo})
        endforeach()
    else()
        message(STATUS "Python 3 not found: regression tests disabled")
    endif()
endif()
