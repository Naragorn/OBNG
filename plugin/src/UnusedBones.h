#pragma once

// The bones of an actor that nothing hangs on, for the actors' route (FastSceneUpdate.cpp;
// src/engine/scene/UnusedBonesLogic.h):
//
//   [Route] ActorUnusedBones=1: a replaced skeleton's, by the names in OBNG-unused-bones.txt; [Probe] UnusedBones=1
//     only counts them.
//   [Route] ActorUnusedFingers=1: a creature's fingers no part of its body is skinned to, the animation's work on them
//     too; [Probe] UnusedFingersAlternate=1 only in every second summary window, for measuring it inside one run.

#include "RouteSettings.h"
#include "ShadowTimeInfo.h"
#include "engine/scene/SceneUpdateLogic.h"

namespace obng::plugin {
void SetUpUnusedBones(const RouteSettings& settings, LogFn log);
// For an order just built.
void MarkUnusedBones(engine::scene::scene_update::Order* order);
// For an order that still matches, once a call: the engine's bone levels of detail give a finger's animation back.
void KeepFingersAtRest(engine::scene::scene_update::Order* order);
void CountUnusedBones(const engine::scene::scene_update::Order& order);
void LogUnusedBones(LogFn log);
}  // namespace obng::plugin
