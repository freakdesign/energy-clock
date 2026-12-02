cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
set(ENERGY_CLOCK_PROFILE "${CMAKE_CURRENT_LIST_DIR}/energy-profile.example.json"
    CACHE FILEPATH "Energy Clock compile-time profile")
get_filename_component(profile "${ENERGY_CLOCK_PROFILE}" ABSOLUTE
    BASE_DIR "${CMAKE_CURRENT_LIST_DIR}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${profile}"
    "${CMAKE_CURRENT_LIST_DIR}/generate_profile.py"
    "${CMAKE_CURRENT_LIST_DIR}/profile.py"
    "${CMAKE_CURRENT_LIST_DIR}/font-metrics.json")
if(NOT PYTHON)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(PYTHON "${Python3_EXECUTABLE}")
endif()
execute_process(
    COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/generate_profile.py" "${profile}"
            --output "${CMAKE_BINARY_DIR}/generated/panel_profile.h"
    RESULT_VARIABLE profile_result)
if(NOT profile_result EQUAL 0)
    message(FATAL_ERROR "Energy Clock profile generation failed")
endif()
project(energy-clock)
