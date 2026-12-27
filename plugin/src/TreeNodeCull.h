#pragma once
// [Route] OcclusionCullTreeNodes=1 (needs OcclusionCull and OcclusionCullNodes): the occlusion culler's cull walk asks about a
// tree's node as it does about a plain or a fade node, and leaves the whole tree out when its bound is hidden.
//
// Read 2026-12-27: BSTreeNode's slot +0x7C is 0x00563E80 (tes4decomp BSTreeNode.cpp and the instructions): when trees are shown it
// calls NiNode's 0x0070AB40 and does nothing else. The culler knew only NiNode's and BSFadeNode's, so a hidden tree was
// walked, its geometries were registered, and each was left out at its draw. One noted draw below a tree is enough to ask here,
// against two for the other nodes: a distant tree is one billboard, and its walk goes over all of its levels of detail.
//
// Class C, the culler's own: a tree that comes out from behind something may show one frame late, as every node it leaves out.
// OcclusionCullTreeNodesAlternate=1 switches it by summary window for a measurement.
#include "ShadowTimeInfo.h"

namespace obng::plugin {

// Reads its keys from the INI at iniPath.
void InstallTreeNodeCull(const char* iniPath, LogFn log);
void LogTreeNodeCullSummary();

// How many draws, all hidden, make a node with this +0x7C worth a question; 0: the node is not one to leave out.
unsigned CullNodeLeastDraws(UInt32 onVisible);

}  // namespace obng::plugin
