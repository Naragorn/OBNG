# The test-only save loader for a game without OBVR (LoadSave.cpp). Built like OBNG.dll:
#   cmake -S tools/release/load-save-plugin -B build-load-save -G Ninja -DCMAKE_BUILD_TYPE=Release \
#     --toolchain plugin/cmake/toolchain-linux-clang-cl.cmake && cmake --build build-load-save
cmake_minimum_required(VERSION 3.20)
project(ObngLoadSave CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
add_library(ObngLoadSave SHARED LoadSave.cpp)
target_compile_definitions(ObngLoadSave PRIVATE _CRT_SECURE_NO_WARNINGS)
