#include "TreeNodeCull.h"

#include <windows.h>

namespace obng::plugin {

namespace {

constexpr UInt32 kNiNodeOnVisible = 0x0070AB40;      // NiNode's body of slot +0x7C (read, re/functions/0x007C78D0.md C2)
constexpr UInt32 kBSFadeNodeOnVisible = 0x004A0920;  // BSFadeNode's (knowledge/culling-and-draw-setup.md)
constexpr UInt32 kBSTreeNodeOnVisible = 0x00563E80;  // BSTreeNode's; one vtable holds it, at 0x00A658D0

LogFn g_log = nullptr;
bool g_installed = false;
bool g_alternate = false;
unsigned g_treeLeast = 0;  // 0: trees are not asked about
unsigned __int64 g_trees = 0;

}  // namespace

unsigned CullNodeLeastDraws(UInt32 onVisible) {
	if (onVisible == kNiNodeOnVisible || onVisible == kBSFadeNodeOnVisible) { return 2; }
	if (onVisible != kBSTreeNodeOnVisible) { return 0; }
	++g_trees;
	return g_treeLeast;
}

void InstallTreeNodeCull(const char* iniPath, LogFn log) {
	if (g_installed || GetPrivateProfileIntA("Route", "OcclusionCullTreeNodes", 0, iniPath) == 0) { return; }
	g_log = log;
	g_installed = true;
	g_treeLeast = 1;
	g_alternate = GetPrivateProfileIntA("Route", "OcclusionCullTreeNodesAlternate", 0, iniPath) != 0;
	log("Route: occlusion cull tree nodes - a tree whose bound is hidden is left out at the cull walk%s",
	    g_alternate ? "; alternating: only in every second summary window" : "");
}

void LogTreeNodeCullSummary() {
	if (!g_installed) { return; }
	g_log("Route: occlusion cull tree nodes (%s in this window) - %llu trees met in the cull walks", g_treeLeast != 0 ? "on" : "off", g_trees);
	g_trees = 0;
	if (g_alternate) { g_treeLeast = g_treeLeast != 0 ? 0 : 1; }
}

}  // namespace obng::plugin
