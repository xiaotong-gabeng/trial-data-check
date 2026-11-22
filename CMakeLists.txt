cmake_minimum_required(VERSION 3.16)
project(trial_data_check LANGUAGES CXX)

add_executable(trialcheck src/main.cpp)
target_compile_features(trialcheck PRIVATE cxx_std_17)
set_target_properties(trialcheck PROPERTIES CXX_EXTENSIONS OFF)

if(MSVC)
    target_compile_options(trialcheck PRIVATE /W4 /permissive-)
else()
    target_compile_options(trialcheck PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(CTest)
if(BUILD_TESTING)
    add_test(
        NAME trialcheck_cli
        COMMAND "${CMAKE_COMMAND}"
            "-DTOOL=$<TARGET_FILE:trialcheck>"
            "-DSAMPLE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/samples"
            "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/test-fixtures"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.cmake"
    )
endif()
