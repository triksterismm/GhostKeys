cmake_minimum_required(VERSION 3.24)
project(GhostKeys LANGUAGES CXX)

set(VISE_SDK_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sdk/include" CACHE PATH
    "Path to VISE header-only sdk/include")

if(NOT EXISTS "${VISE_SDK_INCLUDE_DIR}/vise.hpp" OR NOT EXISTS "${VISE_SDK_INCLUDE_DIR}/vise_game.hpp")
    message(FATAL_ERROR "Missing VISE SDK headers in ${VISE_SDK_INCLUDE_DIR}")
endif()

add_library(GhostKeys MODULE
    src/plugin.cpp
)

target_include_directories(GhostKeys PRIVATE
    "${VISE_SDK_INCLUDE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_features(GhostKeys PRIVATE cxx_std_20)

set_target_properties(GhostKeys PROPERTIES
    CXX_EXTENSIONS OFF
    PREFIX ""
    OUTPUT_NAME "GhostKeys"
    SUFFIX ".asi"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/out"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/out"
)

if(MSVC)
    # Static CRT (/MT) so the .asi has zero external VC++ Redistributable dependency.
    set_property(TARGET GhostKeys PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_options(GhostKeys PRIVATE /W4 /WX /permissive- /O2 /EHsc /utf-8)
    target_link_options(GhostKeys PRIVATE /OPT:REF /OPT:ICF)
else()
    target_compile_options(GhostKeys PRIVATE -Wall -Wextra -Wpedantic -Werror -O2)
endif()
