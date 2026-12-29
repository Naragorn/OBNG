cmake_minimum_required(VERSION 3.20)
project(OBNGHostLogic LANGUAGES CXX)

# Keep the layout, calling convention and original instruction tests in
# their existing 32-bit projects. This project has no EXE or DLL input.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use a 64-bit C++ compiler for the standalone host tests.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Threads REQUIRED)
enable_testing()
get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

function(host_tests tree)
    foreach(name IN LISTS ARGN)
        add_executable(${name}Test "${root}/${tree}/${name}Test.cpp")
        target_include_directories(${name}Test PRIVATE "${root}/src" "${root}/tests" "${root}/plugin/src")
        target_link_libraries(${name}Test PRIVATE Threads::Threads)
        if(MSVC)
            target_compile_options(${name}Test PRIVATE /W4 /WX /fp:strict)
        else()
            target_compile_options(${name}Test PRIVATE -Wall -Wextra -Werror -ffp-contract=off)
        endif()
        add_test(NAME ${name}Test COMMAND ${name}Test)
    endforeach()
endfunction()

# Opt in only logic and fake-port tests. Globbing would admit 32-bit
# oracle calls and installer tests that require the game image layout.
host_tests(tests
    BoundPrefix CellEvictionSpreadLogic CellListAheadLogic CellPlaces
    DecalTriangleLogic GrassSweep Inflate MusicGraphStart PaletteRowsLogic
    PathPollLogic PathQueueLogic PoolBatchLogic PoolOrderLogic SceneBoundRoot
    SelectedPrefetchLogic SoundOpenLogic SoundReadLogic StepProgress WavGuardLogic
    ActorScope ArenaLogic HeapLive OwnerTrace RootHistory
)
host_tests(plugin/tests
    DeferredSleepLogic DrawInstancingLogic EyeConstantsTraceLogic
    GpuPassTimerLogic PluginEntry ProbeLogic
)
target_sources(PluginEntryTest PRIVATE "${root}/plugin/src/PluginEntry.cpp")
