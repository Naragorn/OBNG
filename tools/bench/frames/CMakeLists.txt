cmake_minimum_required(VERSION 3.20)
project(OBNGFrames CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Use the same 32-bit Windows toolchain as the plugin")
endif()

set(PLUGIN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../plugin/src")
add_library(OBNGFrames SHARED FrameTrace.cpp "${PLUGIN_DIR}/CodeWriter.cpp" "${PLUGIN_DIR}/Memory.cpp")
target_include_directories(OBNGFrames PRIVATE "${PLUGIN_DIR}" ../../../src)
target_compile_features(OBNGFrames PRIVATE cxx_std_20)
target_compile_options(OBNGFrames PRIVATE /W4 /WX /permissive- /utf-8)
target_compile_definitions(OBNGFrames PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
set_property(TARGET OBNGFrames PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
