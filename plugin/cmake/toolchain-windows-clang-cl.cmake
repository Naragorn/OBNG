# Build OBNG.dll on Windows with clang-cl, the compiler the Linux build uses
# (toolchain-linux-clang-cl.cmake), against Visual Studio's own headers and
# libraries. MSVC's cl itself does not compile the plugin (GNU asm, clang
# builtins), so this is the Windows way to the same DLL.
#
# Needs: LLVM for Windows (winget install LLVM.LLVM: clang-cl, lld-link,
# llvm-lib, llvm-rc in C:\Program Files\LLVM\bin) and the shell of
# vcvars32.bat (Visual Studio 2022 Build Tools), which sets INCLUDE and LIB to
# the 32-bit MSVC and Windows SDK paths.
#   vcvars32.bat
#   cmake -S plugin -B build-plugin-win -G Ninja -DCMAKE_BUILD_TYPE=Release ^
#         --toolchain plugin/cmake/toolchain-windows-clang-cl.cmake
#   cmake --build build-plugin-win

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86)

if(NOT DEFINED ENV{INCLUDE} OR NOT DEFINED ENV{LIB})
	message(FATAL_ERROR "Run vcvars32.bat first: INCLUDE and LIB must name the 32-bit MSVC and Windows SDK paths.")
endif()

set(OBNG_LLVM_BIN "C:/Program Files/LLVM/bin" CACHE PATH "LLVM for Windows' bin folder")
find_program(OBNG_CLANG_CL clang-cl HINTS "${OBNG_LLVM_BIN}" REQUIRED)
find_program(OBNG_LLD_LINK lld-link HINTS "${OBNG_LLVM_BIN}" REQUIRED)
find_program(OBNG_LLVM_LIB llvm-lib HINTS "${OBNG_LLVM_BIN}" REQUIRED)
find_program(OBNG_LLVM_RC llvm-rc HINTS "${OBNG_LLVM_BIN}" REQUIRED)

set(CMAKE_C_COMPILER "${OBNG_CLANG_CL}")
set(CMAKE_CXX_COMPILER "${OBNG_CLANG_CL}")
set(CMAKE_C_COMPILER_TARGET i686-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET i686-pc-windows-msvc)
set(CMAKE_LINKER "${OBNG_LLD_LINK}")
set(CMAKE_AR "${OBNG_LLVM_LIB}")
set(CMAKE_RC_COMPILER "${OBNG_LLVM_RC}")
foreach(kind EXE SHARED MODULE)
	set(CMAKE_${kind}_LINKER_FLAGS_INIT "/manifest:no")
endforeach()
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)
