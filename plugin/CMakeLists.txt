cmake_minimum_required(VERSION 3.20)
project(OBNGPlugin CXX)

# OBNG.dll, the xOBSE plugin that runs the rebuilt functions beside the
# game's own and compares (docs/re-workflow.md, "the gate outside the
# workflow", layer 2). 32-bit, static runtime. The DDS cache uses Windows CNG.
#
#   cmake -S plugin -B build-plugin -G Ninja -DCMAKE_BUILD_TYPE=Release --toolchain plugin/cmake/toolchain-linux-clang-cl.cmake
#   cmake --build build-plugin
# or tools/build-plugin.sh, which runs the tests first and deploys.

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
	message(FATAL_ERROR "Oblivion is 32-bit: configure with a 32-bit toolchain (vcvars32.bat, -A Win32, or plugin/cmake/toolchain-linux-clang-cl.cmake).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/W4 /permissive- /utf-8)
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)

# The rebuilt engine code (header-only logic under src/engine) and the
# plugin's own sources.
add_library(detour STATIC src/CodeWriter.cpp src/EntryDetour.cpp)
target_include_directories(detour PUBLIC src)

add_library(shadow STATIC src/Memory.cpp src/ShadowRecorder.cpp src/ShadowTimeInfo.cpp src/ShadowLoadingMenu.cpp src/RangeWalkGame.cpp src/ShadowRangeWalk.cpp src/RouteRangeWalk.cpp src/RouteStereoDraw.cpp src/Probes.cpp src/OcclusionProbe.cpp src/OcclusionCull.cpp src/OcclusionCullGuard.cpp src/OcclusionCullAct.cpp src/OcclusionCullQuick.cpp src/OcclusionCullStandDown.cpp src/OcclusionCullSeeThrough.cpp src/OcclusionCullDepthTrace.cpp src/SceneOrderCheck.cpp src/SkinnedCensus.cpp src/UnroutedDrawProbe.cpp src/GrassProbe.cpp src/GrassFadeFix.cpp src/FastSqrt.cpp src/FastSceneUpdate.cpp src/FastVolatilePack.cpp src/ActorBatch.cpp src/HeapProbe.cpp src/LockProbe.cpp src/ProcessProbe.cpp src/VoiceProbe.cpp src/ContactDedup.cpp src/FileFindCache.cpp src/PoolPageRelease.cpp src/PoolOrder.cpp src/PoolBatch.cpp src/LooseFileList.cpp src/LooseListing.cpp src/ArchiveLooseCheck.cpp src/TextureLockSkip.cpp src/LoaderWaitProbe.cpp src/BodyTexturePreload.cpp src/SlowCallProbe.cpp src/AnimationPauseBatch.cpp src/AnimationLazyAppend.cpp src/AnimationNameArena.cpp src/FogPassFold.cpp src/PoolScan.cpp src/PassMaskAlternate.cpp src/Lighting30Kind.cpp src/Lighting30Clip.cpp src/Lighting30List.cpp src/Lighting30Specular.cpp src/MusicGraphProbe.cpp src/MusicAsync.cpp src/StepHooks.cpp src/QuestTargetDefer.cpp src/FarGridDefer.cpp src/GridMoveDefer.cpp src/CellEvictionSpread.cpp src/UnloadRefProbe.cpp src/TaskEndProbe.cpp src/FaceGenCacheBudget.cpp src/FaceGenLoad.cpp src/SoundFileCache.cpp src/HangWatch.cpp src/WavFill.cpp src/WavGuard.cpp src/TrackingBones.cpp src/SoundBufferShare.cpp src/StreamCleanupNoWait.cpp src/EquipModelKeep.cpp src/SoundAttachSpread.cpp src/MenuTextureKeep.cpp src/GridMovePauseAhead.cpp src/ArchiveNamesKeep.cpp src/PluginFlushSkip.cpp src/LightAttachSpread.cpp src/GrassAllAround.cpp src/GrassChunkIndex.cpp src/AttachBoundBatch.cpp src/HeadTurnBounds.cpp src/NodeByName.cpp src/TreeLodKeyIndex.cpp src/ScriptRunProbe.cpp src/BodyTexturePremake.cpp src/TaskEndBudget.cpp src/CodePatchProbe.cpp src/VoiceDecode.cpp src/Minimp3Impl.cpp src/ActorCensus.cpp src/ActorFarUpdate.cpp src/ActorFarGlide.cpp src/ReferenceAnimRate.cpp src/CellAnimList.cpp src/CellScriptList.cpp src/TreeNodeCull.cpp src/CullPrefetch.cpp src/CellListAhead.cpp src/CellListFar.cpp src/ActorShadowRest.cpp src/PassListKeep.cpp src/PassListCull.cpp src/ShadowReceiverFilter.cpp src/ActorThreads.cpp src/ScaledTime.cpp src/StereoDrawTimer.cpp src/DrawInstancing.cpp src/DrawInstancingDevice.cpp src/DrawInstancingOnePass.cpp src/GpuPassTimer.cpp src/TimedCalls.cpp src/SoundCommit.cpp src/DeferredSleep.cpp src/CreatureAnimPreload.cpp src/PowerAttackAnimKeep.cpp src/DrawSize.cpp src/WanderSearch.cpp src/WanderGiveUp.cpp src/WanderNearDelay.cpp src/DrawKindCensus.cpp src/WaterReflectionRest.cpp src/TreeUpdateTurns.cpp src/DirectDrawCensus.cpp src/DeviceCallCensus.cpp src/AlphaGeometryIndex.cpp src/TextureUploadAhead.cpp src/CullWarm.cpp src/TimedWrites.cpp src/FastConstantArrange.cpp src/CellScripts.cpp src/FadeNodeExtraData.cpp src/EyeConstantsTrace.cpp src/StereoTwin.cpp src/TopicSort.cpp src/OwnerScanHint.cpp src/FormCastCache.cpp src/MenuFileCache.cpp src/SaveRefIdIndex.cpp src/LoadingBarWait.cpp src/CellEvictSplit.cpp src/ReferenceTeardown.cpp src/TrapListener.cpp src/HorseFade.cpp src/InventoryScriptWalk.cpp src/RiderBlend.cpp src/EditorIdKeys.cpp src/TaskMapGuard.cpp src/CancelWaitProbe.cpp src/HeadCancelNoWait.cpp src/EquipReloadOnce.cpp src/ShadowListByDistance.cpp src/LightListIndex.cpp src/AddressSpaceProbe.cpp src/DistantLodProbe.cpp src/DistantViewUnload.cpp src/LodLists.cpp src/LodMergeLook.cpp src/LodMerge.cpp src/ShaderReplacer.cpp)
target_sources(shadow PRIVATE src/DetectionProbe.cpp src/DetectionCache.cpp src/AllyProbe.cpp src/CombatTrace.cpp src/CombatLookup.cpp src/PeriodicAllies.cpp
                              src/CombatEventTrial.cpp src/CombatEvents.cpp src/CombatStop.cpp)
target_sources(shadow PRIVATE src/AttachBoundReuse.cpp src/AttachWorld.cpp src/PropertyArray.cpp src/BirdSoundProbe.cpp)
target_sources(shadow PRIVATE src/DdsFiles.cpp src/DdsCache.cpp src/AssetOptimizer.cpp)
target_sources(shadow PRIVATE src/BetterCitiesShapes.cpp src/MeshMerge.cpp src/BodyJoin.cpp src/CollisionTree.cpp src/ArchiveInflate.cpp src/UnusedBones.cpp)
target_sources(shadow PRIVATE src/UpdateFetch.cpp src/UpdateNotice.cpp)
# The update notice compares plugin/VERSION's one line with the latest release.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
file(STRINGS VERSION OBNG_VERSION LIMIT_COUNT 1)
set_source_files_properties(src/UpdateNotice.cpp PROPERTIES COMPILE_DEFINITIONS "OBNG_VERSION=\"${OBNG_VERSION}\"")
target_sources(shadow PRIVATE src/SelectedPrefetch.cpp src/DecalTriangle.cpp src/PaletteRows.cpp src/PathQueueProbe.cpp src/PathPoll.cpp)
target_sources(shadow PRIVATE src/TerrainLayer.cpp)
target_sources(shadow PRIVATE src/GrassCache.cpp src/GrassCacheStorage.cpp src/GrassTerrain.cpp src/GrassSweep.cpp src/GrassBound.cpp src/GrassTrim.cpp src/GrassAlpha.cpp src/GrassCompact.cpp)
target_sources(shadow PRIVATE src/NativeCaches.cpp src/HavokStripCache.cpp src/EnableChildIndex.cpp src/StripJoin.cpp)
target_include_directories(shadow PUBLIC src ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_link_libraries(shadow PUBLIC detour bcrypt)

add_library(plugin_entry STATIC src/PluginEntry.cpp)
target_include_directories(plugin_entry PUBLIC src)

add_library(OBNG SHARED src/Plugin.cpp)
target_compile_definitions(OBNG PRIVATE OBNG_BUILDING_DLL)
target_link_libraries(OBNG PRIVATE plugin_entry shadow)
# A link map beside the DLL (OBNG.map): the render sampler's addresses inside OBNG.dll are
# resolved to its functions with it (tools/re/dll-samples.py). It changes nothing in the DLL.
target_link_options(OBNG PRIVATE /MAP:${CMAKE_BINARY_DIR}/OBNG.map)

option(OBNG_DDS_TESTS "Build the Windows DDS worker integration test" OFF)
if(OBNG_DDS_TESTS)
	add_executable(DdsCacheWindowsTest tests/DdsCacheWindowsTest.cpp)
	target_include_directories(DdsCacheWindowsTest PRIVATE ../tests)
	target_link_libraries(DdsCacheWindowsTest PRIVATE shadow)
endif()
