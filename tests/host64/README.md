# Portable logic on a 64-bit host

Run these tests from the repository root in a separate build directory.
They use the existing test cases and simulated ports with native C++
pointers. The engine identities passed through those ports are still
32-bit handles. The tests run without Oblivion.exe or a game slot.

```sh
cmake -S tests/host64 -B build-engine/host64 -G Ninja -DCMAKE_CXX_COMPILER=g++
cmake --build build-engine/host64 --parallel 4
ctest --test-dir build-engine/host64 --output-on-failure --parallel 3
```

The two 32-bit projects in [tests](../CMakeLists.txt) and
[plugin/tests](../../plugin/tests/CMakeLists.txt) still check the shipped
ABI and the original instructions. Keep running both. The selected
64-bit tests cover calculations, branch and refusal behavior, threaded
observers, and the diagnostic tools' data structures. They cannot
verify a hook, a 64-bit engine port or any in-game performance claim.

To investigate ownership and undefined behavior on Linux, configure a
fresh directory with GCC and
`-DCMAKE_CXX_FLAGS="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer"`.
For races use a separate directory and
`-DCMAKE_CXX_FLAGS="-O1 -g -fsanitize=thread -fno-omit-frame-pointer"`.
Build the `StepProgressTest` and `CellPlacesTest` targets and run CTest
with `-R '^(StepProgress|CellPlaces)Test$'` for those two concurrent cases.
Keep these builds and tests outside exclusive measurement runs.

When adding a case, include its base name without the `Test.cpp` suffix
in the matching list in [CMakeLists.txt](CMakeLists.txt). Keep tests with
address-specific calls in the 32-bit projects.
