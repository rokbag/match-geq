cmake_minimum_required(VERSION 3.24)
project(MatchGEQ VERSION 0.9.0 LANGUAGES C CXX)

find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
    set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
    message(STATUS "ccache found: ${CCACHE_PROGRAM}")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/sanitizers.cmake)
include(cmake/config.cmake)
include(cmake/ut.cmake)
include(cmake/format.cmake)

# Libraries
add_subdirectory(eq/eq_core)
add_subdirectory(eq/audio_capture)
add_subdirectory(eq/ir_engine)
add_subdirectory(eq/convolver)
add_subdirectory(eq/spectrum_analyzer)
add_subdirectory(eq/file_loader)
add_subdirectory(eq/matching_engine)
add_subdirectory(eq/fft_eq)
add_subdirectory(eq/gui)

# Plugin
add_subdirectory(plugin/MatchGEQ)
