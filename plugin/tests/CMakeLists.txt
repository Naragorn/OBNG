cmake_minimum_required(VERSION 3.20)

# The plugin's tests on their own, built natively but 32-bit, for working on
# Linux: none of them needs Windows, and the DLL build (clang-cl against
# xwin's winsysroot) makes Windows executables that cannot run here.
#
#   cmake -S plugin/tests -B build-plugin-tests -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_FLAGS=-m32
#   cmake --build build-plugin-tests && ctest --test-dir build-plugin-tests --output-on-failure

project(OBNGPluginTests LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
	message(FATAL_ERROR "The tests must be built 32-bit (clang++ with -m32): the mirrored engine structures hold for that pointer size.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
enable_testing()

add_executable(ShadowLogicTest ShadowLogicTest.cpp)
target_include_directories(ShadowLogicTest PRIVATE ../src ../../src ../../tests)
target_compile_options(ShadowLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME ShadowLogicTest COMMAND ShadowLogicTest)

add_executable(ProbeLogicTest ProbeLogicTest.cpp)
target_include_directories(ProbeLogicTest PRIVATE ../src ../../tests)
target_compile_options(ProbeLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME ProbeLogicTest COMMAND ProbeLogicTest)

add_executable(LogKeepLogicTest LogKeepLogicTest.cpp)
target_include_directories(LogKeepLogicTest PRIVATE ../src ../../tests)
target_compile_options(LogKeepLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME LogKeepLogicTest COMMAND LogKeepLogicTest)

add_executable(TimedCallLogicTest TimedCallLogicTest.cpp)
target_include_directories(TimedCallLogicTest PRIVATE ../src ../../tests)
target_compile_options(TimedCallLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME TimedCallLogicTest COMMAND TimedCallLogicTest)

add_executable(CombatActorPortTest CombatActorPortTest.cpp)
target_include_directories(CombatActorPortTest PRIVATE ../src)
target_compile_options(CombatActorPortTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME CombatActorPortTest COMMAND CombatActorPortTest)

add_executable(ActorCensusLogicTest ActorCensusLogicTest.cpp)
target_include_directories(ActorCensusLogicTest PRIVATE ../src ../../tests)
target_compile_options(ActorCensusLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME ActorCensusLogicTest COMMAND ActorCensusLogicTest)

add_executable(PluginEntryTest PluginEntryTest.cpp ../src/PluginEntry.cpp)
target_include_directories(PluginEntryTest PRIVATE ../src ../../tests)
target_compile_options(PluginEntryTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME PluginEntryTest COMMAND PluginEntryTest)

add_executable(EntryDetourTest EntryDetourTest.cpp ../src/CodeWriter.cpp ../src/EntryDetour.cpp)
target_include_directories(EntryDetourTest PRIVATE ../src)
target_compile_options(EntryDetourTest PRIVATE -Wall -Wextra)
add_test(NAME EntryDetourTest COMMAND EntryDetourTest)

add_executable(ShadowRangeWalkLogicTest ShadowRangeWalkLogicTest.cpp)
target_include_directories(ShadowRangeWalkLogicTest PRIVATE ../src ../../src ../../tests)
target_compile_options(ShadowRangeWalkLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME ShadowRangeWalkLogicTest COMMAND ShadowRangeWalkLogicTest)

add_executable(RouteStereoDrawLogicTest RouteStereoDrawLogicTest.cpp)
target_include_directories(RouteStereoDrawLogicTest PRIVATE ../src ../../src ../../tests)
target_compile_options(RouteStereoDrawLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME RouteStereoDrawLogicTest COMMAND RouteStereoDrawLogicTest)

add_executable(RouteRangeWalkLogicTest RouteRangeWalkLogicTest.cpp)
target_include_directories(RouteRangeWalkLogicTest PRIVATE ../src ../../src ../../tests)
target_compile_options(RouteRangeWalkLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME RouteRangeWalkLogicTest COMMAND RouteRangeWalkLogicTest)

add_executable(StereoEyeSwitchLogicTest StereoEyeSwitchLogicTest.cpp)
target_include_directories(StereoEyeSwitchLogicTest PRIVATE ../src ../../src ../../tests)
target_compile_options(StereoEyeSwitchLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME StereoEyeSwitchLogicTest COMMAND StereoEyeSwitchLogicTest)

add_executable(OcclusionProbeLogicTest OcclusionProbeLogicTest.cpp)
target_include_directories(OcclusionProbeLogicTest PRIVATE ../src ../../tests)
target_compile_options(OcclusionProbeLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME OcclusionProbeLogicTest COMMAND OcclusionProbeLogicTest)

add_executable(OcclusionCullLogicTest OcclusionCullLogicTest.cpp)
target_include_directories(OcclusionCullLogicTest PRIVATE ../src ../../tests)
target_compile_options(OcclusionCullLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME OcclusionCullLogicTest COMMAND OcclusionCullLogicTest)

add_executable(OcclusionCullGuardLogicTest OcclusionCullGuardLogicTest.cpp)
target_include_directories(OcclusionCullGuardLogicTest PRIVATE ../src ../../tests)
target_compile_options(OcclusionCullGuardLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME OcclusionCullGuardLogicTest COMMAND OcclusionCullGuardLogicTest)

add_executable(OcclusionCullSeeThroughLogicTest OcclusionCullSeeThroughLogicTest.cpp)
target_include_directories(OcclusionCullSeeThroughLogicTest PRIVATE ../src ../../tests)
target_compile_options(OcclusionCullSeeThroughLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME OcclusionCullSeeThroughLogicTest COMMAND OcclusionCullSeeThroughLogicTest)

add_executable(OcclusionCullDepthTraceLogicTest OcclusionCullDepthTraceLogicTest.cpp)
target_include_directories(OcclusionCullDepthTraceLogicTest PRIVATE ../src ../../tests)
target_compile_options(OcclusionCullDepthTraceLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME OcclusionCullDepthTraceLogicTest COMMAND OcclusionCullDepthTraceLogicTest)

add_executable(OcclusionCullActLogicTest OcclusionCullActLogicTest.cpp)
target_include_directories(OcclusionCullActLogicTest PRIVATE ../src ../../tests)
target_compile_options(OcclusionCullActLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME OcclusionCullActLogicTest COMMAND OcclusionCullActLogicTest)

add_executable(OcclusionCullQuickLogicTest OcclusionCullQuickLogicTest.cpp)
target_include_directories(OcclusionCullQuickLogicTest PRIVATE ../src ../../tests)
target_compile_options(OcclusionCullQuickLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME OcclusionCullQuickLogicTest COMMAND OcclusionCullQuickLogicTest)

add_executable(OcclusionCullStandDownLogicTest OcclusionCullStandDownLogicTest.cpp)
target_include_directories(OcclusionCullStandDownLogicTest PRIVATE ../src ../../tests)
target_compile_options(OcclusionCullStandDownLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME OcclusionCullStandDownLogicTest COMMAND OcclusionCullStandDownLogicTest)

add_executable(SampledTimerLogicTest SampledTimerLogicTest.cpp)
target_include_directories(SampledTimerLogicTest PRIVATE ../src ../../tests)
target_compile_options(SampledTimerLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME SampledTimerLogicTest COMMAND SampledTimerLogicTest)

add_executable(SoundCommitLogicTest SoundCommitLogicTest.cpp)
target_include_directories(SoundCommitLogicTest PRIVATE ../src ../../tests)
target_compile_options(SoundCommitLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME SoundCommitLogicTest COMMAND SoundCommitLogicTest)

add_executable(DeferredSleepLogicTest DeferredSleepLogicTest.cpp)
target_include_directories(DeferredSleepLogicTest PRIVATE ../src ../../tests)
target_compile_options(DeferredSleepLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME DeferredSleepLogicTest COMMAND DeferredSleepLogicTest)

add_executable(CreatureAnimPreloadLogicTest CreatureAnimPreloadLogicTest.cpp)
target_include_directories(CreatureAnimPreloadLogicTest PRIVATE ../src ../../tests)
target_compile_options(CreatureAnimPreloadLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME CreatureAnimPreloadLogicTest COMMAND CreatureAnimPreloadLogicTest)

add_executable(PowerAttackAnimKeepLogicTest PowerAttackAnimKeepLogicTest.cpp)
target_include_directories(PowerAttackAnimKeepLogicTest PRIVATE ../src ../../tests)
target_compile_options(PowerAttackAnimKeepLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME PowerAttackAnimKeepLogicTest COMMAND PowerAttackAnimKeepLogicTest)

add_executable(DrawSizeLogicTest DrawSizeLogicTest.cpp)
target_include_directories(DrawSizeLogicTest PRIVATE ../src ../../tests)
target_compile_options(DrawSizeLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME DrawSizeLogicTest COMMAND DrawSizeLogicTest)

add_executable(WanderSearchLogicTest WanderSearchLogicTest.cpp)
target_include_directories(WanderSearchLogicTest PRIVATE ../src ../../tests)
target_compile_options(WanderSearchLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME WanderSearchLogicTest COMMAND WanderSearchLogicTest)

add_executable(WanderGiveUpLogicTest WanderGiveUpLogicTest.cpp)
target_include_directories(WanderGiveUpLogicTest PRIVATE ../src ../../tests)
target_compile_options(WanderGiveUpLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME WanderGiveUpLogicTest COMMAND WanderGiveUpLogicTest)
add_executable(WanderNearDelayLogicTest WanderNearDelayLogicTest.cpp)
target_include_directories(WanderNearDelayLogicTest PRIVATE ../src ../../tests)
target_compile_options(WanderNearDelayLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME WanderNearDelayLogicTest COMMAND WanderNearDelayLogicTest)

add_executable(TimedWritesLogicTest TimedWritesLogicTest.cpp)
target_include_directories(TimedWritesLogicTest PRIVATE ../src ../../tests)
target_compile_options(TimedWritesLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME TimedWritesLogicTest COMMAND TimedWritesLogicTest)

add_executable(SkinnedCensusLogicTest SkinnedCensusLogicTest.cpp)
target_include_directories(SkinnedCensusLogicTest PRIVATE ../src ../../tests)
target_compile_options(SkinnedCensusLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME SkinnedCensusLogicTest COMMAND SkinnedCensusLogicTest)

add_executable(CodePatchLogicTest CodePatchLogicTest.cpp)
target_include_directories(CodePatchLogicTest PRIVATE ../src ../../tests)
target_compile_options(CodePatchLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME CodePatchLogicTest COMMAND CodePatchLogicTest)

add_executable(DrawGroupLogicTest DrawGroupLogicTest.cpp)
target_include_directories(DrawGroupLogicTest PRIVATE ../src ../../tests)
target_compile_options(DrawGroupLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME DrawGroupLogicTest COMMAND DrawGroupLogicTest)

add_executable(UnroutedDrawLogicTest UnroutedDrawLogicTest.cpp)
target_include_directories(UnroutedDrawLogicTest PRIVATE ../src ../../tests)
target_compile_options(UnroutedDrawLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME UnroutedDrawLogicTest COMMAND UnroutedDrawLogicTest)

add_executable(GrassProbeLogicTest GrassProbeLogicTest.cpp)
target_include_directories(GrassProbeLogicTest PRIVATE ../src ../../tests)
target_compile_options(GrassProbeLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME GrassProbeLogicTest COMMAND GrassProbeLogicTest)

add_executable(EyeConstantsTraceLogicTest EyeConstantsTraceLogicTest.cpp)
target_include_directories(EyeConstantsTraceLogicTest PRIVATE ../src ../../tests)
target_compile_options(EyeConstantsTraceLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME EyeConstantsTraceLogicTest COMMAND EyeConstantsTraceLogicTest)

add_executable(GrassFadeInstallLogicTest GrassFadeInstallLogicTest.cpp)
target_include_directories(GrassFadeInstallLogicTest PRIVATE ../src ../../tests)
target_compile_options(GrassFadeInstallLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME GrassFadeInstallLogicTest COMMAND GrassFadeInstallLogicTest)

add_executable(GrassFadePatchLogicTest GrassFadePatchLogicTest.cpp)
target_include_directories(GrassFadePatchLogicTest PRIVATE ../src ../../tests)
target_compile_options(GrassFadePatchLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME GrassFadePatchLogicTest COMMAND GrassFadePatchLogicTest)

# Against the installed game's shader package; skipped (77) where there is none.
add_executable(GrassFadePatchPackageTest GrassFadePatchPackageTest.cpp)
target_include_directories(GrassFadePatchPackageTest PRIVATE ../src ../../tests)
target_compile_options(GrassFadePatchPackageTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME GrassFadePatchPackageTest COMMAND GrassFadePatchPackageTest)
set_tests_properties(GrassFadePatchPackageTest PROPERTIES SKIP_RETURN_CODE 77)

add_executable(StereoTwinPatchLogicTest StereoTwinPatchLogicTest.cpp)
target_include_directories(StereoTwinPatchLogicTest PRIVATE ../src ../../tests)
target_compile_options(StereoTwinPatchLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME StereoTwinPatchLogicTest COMMAND StereoTwinPatchLogicTest)

add_executable(StereoTwinPatchPackageTest StereoTwinPatchPackageTest.cpp)
target_include_directories(StereoTwinPatchPackageTest PRIVATE ../src ../../tests)
target_compile_options(StereoTwinPatchPackageTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME StereoTwinPatchPackageTest COMMAND StereoTwinPatchPackageTest)
set_tests_properties(StereoTwinPatchPackageTest PROPERTIES SKIP_RETURN_CODE 77)

add_executable(StereoTwinLogicTest StereoTwinLogicTest.cpp)
target_include_directories(StereoTwinLogicTest PRIVATE ../src ../../tests ../../src)
target_compile_options(StereoTwinLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME StereoTwinLogicTest COMMAND StereoTwinLogicTest)

add_executable(StereoTwinSwitchTest StereoTwinSwitchTest.cpp)
target_include_directories(StereoTwinSwitchTest PRIVATE ../src ../../tests ../../src)
target_compile_options(StereoTwinSwitchTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME StereoTwinSwitchTest COMMAND StereoTwinSwitchTest)

# The CRT square root's dispatch (FastSqrtLogic.h): the decisions, the bytes,
# and the generated code run on the host's x87.
add_executable(FastSqrtLogicTest FastSqrtLogicTest.cpp ../src/CodeWriter.cpp)
target_include_directories(FastSqrtLogicTest PRIVATE ../src ../../tests)
target_compile_options(FastSqrtLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME FastSqrtLogicTest COMMAND FastSqrtLogicTest)

# Against the original's own bytes, mapped from the reference Oblivion.exe
# ($OBNG_ORACLE_EXE or Steam's default); skipped (77) where there is none.
add_executable(FastSqrtOracleTest FastSqrtOracleTest.cpp ../src/CodeWriter.cpp)
target_include_directories(FastSqrtOracleTest PRIVATE ../src ../../tests)
target_compile_options(FastSqrtOracleTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME FastSqrtOracleTest COMMAND FastSqrtOracleTest)
set_tests_properties(FastSqrtOracleTest PROPERTIES SKIP_RETURN_CODE 77)

add_executable(InstanceGroupLogicTest InstanceGroupLogicTest.cpp)
target_include_directories(InstanceGroupLogicTest PRIVATE ../src ../../tests)
target_compile_options(InstanceGroupLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME InstanceGroupLogicTest COMMAND InstanceGroupLogicTest)

add_executable(DrawInstancingLogicTest DrawInstancingLogicTest.cpp)
target_include_directories(DrawInstancingLogicTest PRIVATE ../src ../../tests)
target_compile_options(DrawInstancingLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME DrawInstancingLogicTest COMMAND DrawInstancingLogicTest)

add_executable(ProgramKindMemoLogicTest ProgramKindMemoLogicTest.cpp)
target_include_directories(ProgramKindMemoLogicTest PRIVATE ../src ../../tests)
target_compile_options(ProgramKindMemoLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME ProgramKindMemoLogicTest COMMAND ProgramKindMemoLogicTest)

add_executable(WordHashTest WordHashTest.cpp)
target_include_directories(WordHashTest PRIVATE ../src ../../tests)
target_compile_options(WordHashTest PRIVATE -Wall -Wextra -Werror -O2)  # -O2: it times the hash
add_test(NAME WordHashTest COMMAND WordHashTest)

add_executable(GpuPassTimerLogicTest GpuPassTimerLogicTest.cpp)
target_include_directories(GpuPassTimerLogicTest PRIVATE ../src ../../tests)
target_compile_options(GpuPassTimerLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME GpuPassTimerLogicTest COMMAND GpuPassTimerLogicTest)

add_executable(VoiceProbeLogicTest VoiceProbeLogicTest.cpp)
target_include_directories(VoiceProbeLogicTest PRIVATE ../src ../../tests)
target_compile_options(VoiceProbeLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME VoiceProbeLogicTest COMMAND VoiceProbeLogicTest)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	add_executable(WavGuardOracleTest WavGuardOracleTest.cpp ../src/CodeWriter.cpp)
	target_include_directories(WavGuardOracleTest PRIVATE ../src ../../src ../../tests)
	target_compile_options(WavGuardOracleTest PRIVATE -Wall -Wextra -Werror -mstackrealign)
	add_test(NAME WavGuardOracleTest COMMAND WavGuardOracleTest)
	set_tests_properties(WavGuardOracleTest PROPERTIES SKIP_RETURN_CODE 77)

	add_executable(TrackingBonesOracleTest TrackingBonesOracleTest.cpp ../src/CodeWriter.cpp)
	target_include_directories(TrackingBonesOracleTest PRIVATE ../src ../../src ../../tests)
	target_compile_options(TrackingBonesOracleTest PRIVATE -Wall -Wextra -Werror -mstackrealign)
	add_test(NAME TrackingBonesOracleTest COMMAND TrackingBonesOracleTest)
	set_tests_properties(TrackingBonesOracleTest PROPERTIES SKIP_RETURN_CODE 77)

	add_executable(PaletteRowsOracleTest PaletteRowsOracleTest.cpp ../src/CodeWriter.cpp)
	target_include_directories(PaletteRowsOracleTest PRIVATE ../src ../../src ../../tests)
	target_compile_options(PaletteRowsOracleTest PRIVATE -Wall -Wextra -Werror -mstackrealign -msse2 -mfpmath=sse -ffp-contract=off)
	add_test(NAME PaletteRowsOracleTest COMMAND PaletteRowsOracleTest)
	set_tests_properties(PaletteRowsOracleTest PROPERTIES SKIP_RETURN_CODE 77)

	add_executable(CellPumpCallerOracleTest CellPumpCallerOracleTest.cpp ../src/CodeWriter.cpp ../src/EntryDetour.cpp)
	target_include_directories(CellPumpCallerOracleTest PRIVATE ../src ../../src ../../tests)
	target_compile_options(CellPumpCallerOracleTest PRIVATE -Wall -Wextra -Werror -mstackrealign)
	add_test(NAME CellPumpCallerOracleTest COMMAND CellPumpCallerOracleTest)
	set_tests_properties(CellPumpCallerOracleTest PROPERTIES SKIP_RETURN_CODE 77)

	add_executable(PathPollOracleTest PathPollOracleTest.cpp)
	target_include_directories(PathPollOracleTest PRIVATE ../src ../../src ../../tests)
	target_compile_options(PathPollOracleTest PRIVATE -Wall -Wextra -Werror -mstackrealign -msse2 -mfpmath=sse -ffp-contract=off)
	add_test(NAME PathPollOracleTest COMMAND PathPollOracleTest)
	set_tests_properties(PathPollOracleTest PROPERTIES SKIP_RETURN_CODE 77)

	add_executable(Lighting30ReflectionTest Lighting30ReflectionTest.cpp)
	target_include_directories(Lighting30ReflectionTest PRIVATE ../src ../../tests)
	target_compile_options(Lighting30ReflectionTest PRIVATE -Wall -Wextra -Werror)
	add_test(NAME Lighting30ReflectionTest COMMAND Lighting30ReflectionTest)
endif()

# On Windows with MSVC (vcvars32): cl reads -Wextra as /Wextra and stops, so
# every test takes the plugin's own cl switches instead of the GNU ones above.
# Warnings stay warnings here: -Werror is the clang build's gate on Linux.
if(MSVC)
	get_property(obng_tests DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
	foreach(obng_test IN LISTS obng_tests)
		set_property(TARGET ${obng_test} PROPERTY COMPILE_OPTIONS /W4 /permissive- /utf-8)
		set_property(TARGET ${obng_test} PROPERTY COMPILE_DEFINITIONS _CRT_SECURE_NO_WARNINGS)
		# Linux's 8 MB main stack: the culler's tests keep their buffers on it (1 MB overflows, 0xC00000FD).
		set_property(TARGET ${obng_test} PROPERTY LINK_OPTIONS /STACK:8388608)
	endforeach()
	# The square root's two tests run their code from mmap'd pages (FastSqrtHost.h, sys/mman.h): Linux only.
	set_target_properties(FastSqrtLogicTest FastSqrtOracleTest PROPERTIES EXCLUDE_FROM_ALL TRUE)
	set_tests_properties(FastSqrtLogicTest FastSqrtOracleTest PROPERTIES DISABLED TRUE)
endif()
add_executable(DrawKindCensusLogicTest DrawKindCensusLogicTest.cpp)
target_include_directories(DrawKindCensusLogicTest PRIVATE ../src ../../tests)
target_compile_options(DrawKindCensusLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME DrawKindCensusLogicTest COMMAND DrawKindCensusLogicTest)

add_executable(Lighting30InstancingLogicTest Lighting30InstancingLogicTest.cpp)
target_include_directories(Lighting30InstancingLogicTest PRIVATE ../src ../../tests)
target_compile_options(Lighting30InstancingLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME Lighting30InstancingLogicTest COMMAND Lighting30InstancingLogicTest)

add_executable(DrawInstancingLearnLogicTest DrawInstancingLearnLogicTest.cpp)
target_include_directories(DrawInstancingLearnLogicTest PRIVATE ../src ../../tests)
target_compile_options(DrawInstancingLearnLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME DrawInstancingLearnLogicTest COMMAND DrawInstancingLearnLogicTest)

add_executable(DrawInstancingSplitsLogicTest DrawInstancingSplitsLogicTest.cpp)
target_include_directories(DrawInstancingSplitsLogicTest PRIVATE ../src ../../tests)
target_compile_options(DrawInstancingSplitsLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME DrawInstancingSplitsLogicTest COMMAND DrawInstancingSplitsLogicTest)

add_executable(DeviceCallCensusLogicTest DeviceCallCensusLogicTest.cpp)
target_include_directories(DeviceCallCensusLogicTest PRIVATE ../src ../../tests)
target_compile_options(DeviceCallCensusLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME DeviceCallCensusLogicTest COMMAND DeviceCallCensusLogicTest)

add_executable(AlphaGeometryIndexLogicTest AlphaGeometryIndexLogicTest.cpp)
target_include_directories(AlphaGeometryIndexLogicTest PRIVATE ../src ../../tests)
target_compile_options(AlphaGeometryIndexLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME AlphaGeometryIndexLogicTest COMMAND AlphaGeometryIndexLogicTest)

add_executable(TextureUploadAheadLogicTest TextureUploadAheadLogicTest.cpp)
target_include_directories(TextureUploadAheadLogicTest PRIVATE ../src ../../tests)
target_compile_options(TextureUploadAheadLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME TextureUploadAheadLogicTest COMMAND TextureUploadAheadLogicTest)

add_executable(CullWarmLogicTest CullWarmLogicTest.cpp)
target_include_directories(CullWarmLogicTest PRIVATE ../src ../../tests)
target_compile_options(CullWarmLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME CullWarmLogicTest COMMAND CullWarmLogicTest)

add_executable(TopicSortLogicTest TopicSortLogicTest.cpp)
target_include_directories(TopicSortLogicTest PRIVATE ../src ../../tests)
target_compile_options(TopicSortLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME TopicSortLogicTest COMMAND TopicSortLogicTest)

add_executable(OwnerScanHintLogicTest OwnerScanHintLogicTest.cpp)
target_include_directories(OwnerScanHintLogicTest PRIVATE ../src ../../tests)
target_compile_options(OwnerScanHintLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME OwnerScanHintLogicTest COMMAND OwnerScanHintLogicTest)

add_executable(FormCastCacheLogicTest FormCastCacheLogicTest.cpp)
target_include_directories(FormCastCacheLogicTest PRIVATE ../src ../../tests)
target_compile_options(FormCastCacheLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME FormCastCacheLogicTest COMMAND FormCastCacheLogicTest)
add_executable(MenuFileCacheLogicTest MenuFileCacheLogicTest.cpp)
target_include_directories(MenuFileCacheLogicTest PRIVATE ../src ../../tests)
target_compile_options(MenuFileCacheLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME MenuFileCacheLogicTest COMMAND MenuFileCacheLogicTest)

add_executable(SaveRefIdIndexLogicTest SaveRefIdIndexLogicTest.cpp)
target_include_directories(SaveRefIdIndexLogicTest PRIVATE ../src ../../tests)
target_compile_options(SaveRefIdIndexLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME SaveRefIdIndexLogicTest COMMAND SaveRefIdIndexLogicTest)

add_executable(LoadingBarWaitLogicTest LoadingBarWaitLogicTest.cpp)
target_include_directories(LoadingBarWaitLogicTest PRIVATE ../src ../../tests)
target_compile_options(LoadingBarWaitLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME LoadingBarWaitLogicTest COMMAND LoadingBarWaitLogicTest)
add_executable(CellEvictSplitLogicTest CellEvictSplitLogicTest.cpp)
target_include_directories(CellEvictSplitLogicTest PRIVATE ../src ../../tests)
target_compile_options(CellEvictSplitLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME CellEvictSplitLogicTest COMMAND CellEvictSplitLogicTest)
add_executable(TrapListenerLogicTest TrapListenerLogicTest.cpp)
target_include_directories(TrapListenerLogicTest PRIVATE ../src ../../tests)
target_compile_options(TrapListenerLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME TrapListenerLogicTest COMMAND TrapListenerLogicTest)

add_executable(HorseFadeLogicTest HorseFadeLogicTest.cpp)
target_include_directories(HorseFadeLogicTest PRIVATE ../src ../../tests)
target_compile_options(HorseFadeLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME HorseFadeLogicTest COMMAND HorseFadeLogicTest)

add_executable(InventoryScriptWalkLogicTest InventoryScriptWalkLogicTest.cpp)
target_include_directories(InventoryScriptWalkLogicTest PRIVATE ../src ../../tests)
target_compile_options(InventoryScriptWalkLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME InventoryScriptWalkLogicTest COMMAND InventoryScriptWalkLogicTest)

add_executable(RiderBlendLogicTest RiderBlendLogicTest.cpp)
target_include_directories(RiderBlendLogicTest PRIVATE ../src ../../tests)
target_compile_options(RiderBlendLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME RiderBlendLogicTest COMMAND RiderBlendLogicTest)

add_executable(EditorIdKeysLogicTest EditorIdKeysLogicTest.cpp)
target_include_directories(EditorIdKeysLogicTest PRIVATE ../src ../../tests)
target_compile_options(EditorIdKeysLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME EditorIdKeysLogicTest COMMAND EditorIdKeysLogicTest)

add_executable(InventoryScriptWalkStubTest InventoryScriptWalkStubTest.cpp ../src/CodeWriter.cpp)
target_include_directories(InventoryScriptWalkStubTest PRIVATE ../src ../../tests)
target_compile_options(InventoryScriptWalkStubTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME InventoryScriptWalkStubTest COMMAND InventoryScriptWalkStubTest)
add_executable(TaskMapGuardLogicTest TaskMapGuardLogicTest.cpp)
target_include_directories(TaskMapGuardLogicTest PRIVATE ../src ../../tests)
target_compile_options(TaskMapGuardLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME TaskMapGuardLogicTest COMMAND TaskMapGuardLogicTest)

add_executable(HeadCancelNoWaitLogicTest HeadCancelNoWaitLogicTest.cpp)
target_include_directories(HeadCancelNoWaitLogicTest PRIVATE ../src ../../tests)
target_compile_options(HeadCancelNoWaitLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME HeadCancelNoWaitLogicTest COMMAND HeadCancelNoWaitLogicTest)

add_executable(CancelWaitLogicTest CancelWaitLogicTest.cpp)
target_include_directories(CancelWaitLogicTest PRIVATE ../src ../../tests)
target_compile_options(CancelWaitLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME CancelWaitLogicTest COMMAND CancelWaitLogicTest)

add_executable(LodListLogicTest LodListLogicTest.cpp)
target_include_directories(LodListLogicTest PRIVATE ../src ../../tests)
target_compile_options(LodListLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME LodListLogicTest COMMAND LodListLogicTest)

add_executable(InflateLogicTest InflateLogicTest.cpp)
target_include_directories(InflateLogicTest PRIVATE ../src ../../tests)
target_compile_options(InflateLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME InflateLogicTest COMMAND InflateLogicTest)

add_executable(LodMergeLogicTest LodMergeLogicTest.cpp)
target_include_directories(LodMergeLogicTest PRIVATE ../src ../../tests)
target_compile_options(LodMergeLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME LodMergeLogicTest COMMAND LodMergeLogicTest)

add_executable(UpdateNoticeLogicTest UpdateNoticeLogicTest.cpp)
target_include_directories(UpdateNoticeLogicTest PRIVATE ../src ../../tests)
target_compile_options(UpdateNoticeLogicTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME UpdateNoticeLogicTest COMMAND UpdateNoticeLogicTest)
add_executable(GrassAllAroundTest GrassAllAroundTest.cpp)
target_include_directories(GrassAllAroundTest PRIVATE ../src ../../tests)
target_compile_options(GrassAllAroundTest PRIVATE -Wall -Wextra -Werror)
add_test(NAME GrassAllAroundTest COMMAND GrassAllAroundTest)
