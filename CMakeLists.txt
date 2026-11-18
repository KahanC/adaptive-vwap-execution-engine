cmake_minimum_required(VERSION 3.16)

project(
    AdaptiveVWAPExecutionEngine
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(
    execution_engine
    src/main.cpp
)

target_include_directories(
    execution_engine
    PRIVATE
    ${PROJECT_SOURCE_DIR}/include
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(
        execution_engine
        PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

# Automated testing
include(CTest)

if(BUILD_TESTING)
    add_executable(
        test_engine
        tests/test_engine.cpp
    )

    add_test(
        NAME BasicOrderInvariants
        COMMAND test_engine
    )
endif()
