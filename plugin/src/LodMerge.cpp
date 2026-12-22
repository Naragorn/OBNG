#include "LodMerge.h"

#include <windows.h>

#include <cstring>
#include <deque>
#include <vector>

#include "LodMergeLogic.h"
#include "Memory.h"
#include "StepHooks.h"

namespace obng::plugin {

namespace {

namespace lm = lod_merge;

// Read in the reconstructed source (tes4decomp-public, PC1.2.1 markers) and in the shipped bytes (entries below,
// taken from Oblivion.exe 1.2.0416 on 2026-12-18). The distant grid: TES 0x00B333A0, grid +0x04, interior +0x34,
// dimension +0x0C, slots +0x10 (0x10 bytes, node +0x04). NiAVObject (xOBSE NiObjects.h): controller +0x0C, flags
// +0x18 (bit 0 app-culled), parent +0x1C, world rotation +0x64, translation +0x88, scale +0x94, properties +0x98
// (NiTListBase: first node +0x04; node next +0x00, data +0x08). NiNode children +0xAC (NiTArray: base +0x04, used
// size +0x0A). NiGeometry: skin +0xB8, data +0xB4, shader +0xBC. NiGeometryData: vertices +0x08, points +0x1C,
// normals +0x20, colours +0x24, uvs +0x28, format +0x2C (uv sets in bits 0..5, NBT in 12..15). NiTriShapeData:
// triangles +0x40, list +0x48. NiTriStripsData: strips +0x44, lengths +0x48, points +0x4C.
constexpr UInt32 kTesPointer = 0x00B333A0;

struct Entry {
	UInt32 address;
	UInt8 bytes[8];
	const char* name;
};
const Entry kEntries[] = {
	{0x00401F00, {0x8B, 0x44, 0x24, 0x04, 0x6A, 0x01, 0x50, 0xB9}, "operator new"},
	{0x004A0F30, {0x6A, 0xFF, 0x68, 0x88, 0xAE, 0x9C, 0x00, 0x64}, "BSFadeNode::BSFadeNode"},
	{0x0071FB40, {0x8B, 0x44, 0x24, 0x20, 0x8B, 0x54, 0x24, 0x18}, "NiTriShapeData::NiTriShapeData"},
	{0x00717570, {0x8B, 0x44, 0x24, 0x04, 0x56, 0x50, 0x8B, 0xF1}, "NiTriShape::NiTriShape(data)"},
	{0x00700900, {0x6A, 0xFF, 0x68, 0xE8, 0x93, 0x9C, 0x00, 0x64}, "NiObject::Clone"},
	{0x00405680, {0x6A, 0xFF, 0x68, 0x28, 0x9F, 0x9A, 0x00, 0x64}, "NiAVObject::AttachProperty"},
	{0x0070AF00, {0x6A, 0xFF, 0x68, 0x40, 0x99, 0x9C, 0x00, 0x64}, "NiNode::AttachChild"},
	{0x0070B120, {0x6A, 0xFF, 0x68, 0x98, 0x7C, 0x9C, 0x00, 0x64}, "NiNode::DetachChild"},
	{0x00707370, {0xD9, 0x44, 0x24, 0x04, 0x56, 0x8B, 0xF1, 0x8B}, "NiAVObject::Update"},
	{0x00707610, {0x6A, 0xFF, 0x68, 0x7B, 0x96, 0x9C, 0x00, 0x64}, "NiAVObject::UpdateProperties"},
	{0x00483590, {0x56, 0x8B, 0x74, 0x24, 0x08, 0x85, 0xF6, 0x74}, "GridDistantArray::InitLODFadeNodeRange"},
	{0x007B8940, {0x56, 0x8B, 0x74, 0x24, 0x08, 0x85, 0xF6, 0x74}, "BSShaderManager::PrepareObject"},
	{0x007D93E0, {0x56, 0x8B, 0x74, 0x24, 0x08, 0x8B, 0x06, 0x8B}, "BSShaderPPLightingProperty::SetFlagRecurse"},
	{0x007DA220, {0x6A, 0xFF, 0x68, 0x5E, 0xEF, 0x9C, 0x00, 0x64}, "BSShaderPPLightingProperty::SetupGeometry"},
	{0x00864400, {0x53, 0x56, 0x8B, 0x74, 0x24, 0x0C, 0x56, 0xE8}, "Lighting30ShaderProperty::SetupGeometry"},
};

using NewFn = UInt32(__cdecl*)(UInt32 size);
using CtorFn = UInt32(__thiscall*)(UInt32 self);
using DataCtorFn = UInt32(__thiscall*)(UInt32 self, UInt16 vertices, const void* points, const void* normals, const void* colours,
                                       const void* uvs, UInt16 uvSets, UInt32 nbt, UInt16 triangles, void* list);
using ShapeCtorFn = UInt32(__thiscall*)(UInt32 self, UInt32 data);
using AttachPropertyFn = void(__thiscall*)(UInt32 self, UInt32 property);
using AttachChildFn = void(__thiscall*)(UInt32 self, UInt32 child, bool firstFree);
using DetachChildFn = UInt32*(__thiscall*)(UInt32 self, UInt32* out, UInt32 child);
using UpdateFn = void(__thiscall*)(UInt32 self, float time, bool controllers);
using PrepareFn = bool(__cdecl*)(UInt32 object, UInt32 index, bool faceGen, bool skipPreCache);
using FlagFn = void(__cdecl*)(UInt32 object, UInt32 flags, bool set);
using RangeFn = void(__cdecl*)(UInt32 node);
using SetupFn = bool(__thiscall*)(UInt32 self, UInt32 geometry);

LogFn g_log = nullptr;
UInt32 g_settleMs = 2000;
// Why copies stay as they are, counted on the main thread (logged with the merges).
enum Refusal { kCulled, kAnimated, kKind, kSkinOrData, kStoredFrames, kProperty, kNoShader, kRefusals };
UInt32 g_refused[kRefusals] = {};
UInt32 g_looked = 0;

UInt32 At(UInt32 a) { return *reinterpret_cast<const UInt32*>(a); }
UInt16 At16(UInt32 a) { return *reinterpret_cast<const UInt16*>(a); }
float AtF(UInt32 a) { return *reinterpret_cast<const float*>(a); }

const char* Rtti(UInt32 object) {
	using Fn = UInt32(__thiscall*)(UInt32);
	const UInt32 rtti = reinterpret_cast<Fn>(At(At(object) + 0x04))(object);
	return rtti != 0 ? reinterpret_cast<const char*>(At(rtti)) : "";
}
bool Is(UInt32 object, const char* name) { return std::strcmp(Rtti(object), name) == 0; }
UInt32 PropertyType(UInt32 property) {
	using Fn = UInt32(__thiscall*)(UInt32);
	return reinterpret_cast<Fn>(At(At(property) + 0x4C))(property);
}

void IncRef(UInt32 object) { InterlockedIncrement(reinterpret_cast<volatile LONG*>(object + 4)); }
// Main thread only: the last release runs the object's deleting destructor (vtable +0x00, argument 1).
void DecRef(UInt32 object) {
	if (object != 0 && InterlockedDecrement(reinterpret_cast<volatile LONG*>(object + 4)) == 0) {
		using Fn = void(__thiscall*)(UInt32, UInt32);
		reinterpret_cast<Fn>(At(At(object)))(object, 1);
	}
}

// Worker: a reference dropped off the main thread. Only the source's tangent space comes here, which its own property
// still holds, so this never ends it; if it did, its destructor only frees two arrays.
void ReleaseOffMain(UInt32 object) {
	if (object != 0 && InterlockedDecrement(reinterpret_cast<volatile LONG*>(object + 4)) == 0) {
		using Fn = void(__thiscall*)(UInt32, UInt32);
		reinterpret_cast<Fn>(At(At(object)))(object, 1);
	}
}

lm::Transform WorldOf(UInt32 object) {
	lm::Transform x;
	std::memcpy(x.r, reinterpret_cast<const void*>(object + 0x64), sizeof(x.r));
	std::memcpy(x.t, reinterpret_cast<const void*>(object + 0x88), sizeof(x.t));
	x.s = AtF(object + 0x94);
	return x;
}

// A copy's shape, picked on the main thread: what is read later and what must match to share a merged shape.
struct Piece {
	UInt32 geometry;
	lm::Transform place;
	std::vector<UInt32> key;
};

struct Job {
	UInt32 slot = 0, node = 0;
	std::vector<UInt32> children;  // the copies merged, each held by a reference
	std::vector<Piece> pieces;
	UInt32 root = 0;               // the merged BSFadeNode, held by a reference; 0 when nothing came of it
	UInt32 groups = 0, vertices = 0, shapes = 0;
	double buildMs = 0;
};

// The key of a property: its type and what decides its look. The shader property: its class, flags (+0x1C) and
// texture sets (count +0xB8, diffuse +0xBC, normal +0xC0, glow +0xC4: tes4decomp BSShaderProperty.h); the material:
// its colours, gloss and alpha (+0x1C..+0x53); anything else its first dword (+0x18, the flags).
bool KeyOfProperty(UInt32 p, std::vector<UInt32>& key) {
	if (At(p + 0x0C) != 0) {
		return false;  // animated
	}
	const UInt32 type = PropertyType(p);
	key.push_back(type);
	if (type == 4) {
		if (lm::SetupForLighting(At(p)) == 0) {
			return false;
		}
		key.push_back(At(p));
		key.push_back(At(p + 0x1C));
		const UInt16 count = At16(p + 0xB8);
		key.push_back(count);
		for (UInt32 array = 0xBC; array <= 0xC4; array += 4) {
			const UInt32 base = At(p + array);
			for (UInt16 i = 0; i < count; ++i) {
				key.push_back(base != 0 ? At(base + i * 4) : 0);
			}
		}
	} else if (type == 2) {
		for (UInt32 at = 0x1C; at < 0x54; at += 4) {
			key.push_back(At(p + at));
		}
	} else {
		key.push_back(At(p + 0x18));
	}
	return true;
}

// Whether a shape can be merged, with its key: no skin, no animation, triangle data with points, no stored NBT
// frames, a shader and one of the two lighting properties (lm::SetupForLighting).
bool KeyOfGeometry(UInt32 g, std::vector<UInt32>& key) {
	const UInt32 data = At(g + 0xB4);
	if (At(g + 0xB8) != 0 || data == 0 || At(data + 0x1C) == 0 || At(g + 0xBC) == 0) {
		++g_refused[kSkinOrData];
		return false;
	}
	const bool strips = Is(data, "NiTriStripsData");
	if (!strips && !Is(data, "NiTriShapeData")) {
		++g_refused[kKind];
		return false;
	}
	const UInt16 format = At16(data + 0x2C);
	if ((format >> 12) != 0) {
		++g_refused[kStoredFrames];
		return false;
	}
	key.push_back(At(g + 0xBC));
	key.push_back(format & 0x3F);
	key.push_back(At(data + 0x20) != 0 ? 1u : 0u);
	key.push_back(At(data + 0x24) != 0 ? 1u : 0u);
	bool shader = false;
	for (UInt32 node = At(g + 0x98 + 0x04); node != 0; node = At(node)) {
		const UInt32 p = At(node + 0x08);
		if (p == 0) {
			continue;
		}
		if (!KeyOfProperty(p, key)) {
			++g_refused[kProperty];
			return false;
		}
		shader = shader || PropertyType(p) == 4;
	}
	if (!shader) {
		++g_refused[kNoShader];
	}
	return shader;
}

// Collects a copy's shapes; false when anything under it is of a kind the merge leaves alone.
bool Collect(UInt32 object, const lm::Transform& nodeWorld, std::vector<Piece>& out, int depth) {
	if ((At16(object + 0x18) & 1) != 0) {
		++g_refused[kCulled];
		return false;
	}
	if (At(object + 0x0C) != 0 || depth > 4) {
		++g_refused[kAnimated];
		return false;
	}
	if (Is(object, "NiTriShape") || Is(object, "NiTriStrips")) {
		Piece piece{object, lm::Relative(nodeWorld, WorldOf(object)), {}};
		if (!KeyOfGeometry(object, piece.key)) {
			return false;
		}
		out.push_back(std::move(piece));
		return true;
	}
	if (!Is(object, "BSFadeNode") && !Is(object, "NiNode")) {
		++g_refused[kKind];
		return false;
	}
	const UInt32 base = At(object + 0xAC + 0x04);
	for (UInt16 i = 0, n = At16(object + 0xAC + 0x0A); i < n && base != 0; ++i) {
		const UInt32 child = At(base + i * 4);
		if (child != 0 && !Collect(child, nodeWorld, out, depth + 1)) {
			return false;
		}
	}
	return true;
}

// Main thread: the copies of a cell node that can be merged, each with its shapes. Null when fewer than two.
Job* Snapshot(UInt32 slot, UInt32 node) {
	Job* job = new Job;
	job->slot = slot;
	job->node = node;
	const lm::Transform world = WorldOf(node);
	const UInt32 base = At(node + 0xAC + 0x04);
	for (UInt16 i = 0, n = At16(node + 0xAC + 0x0A); i < n && base != 0; ++i) {
		const UInt32 child = At(base + i * 4);
		std::vector<Piece> pieces;
		if (child == 0 || !Collect(child, world, pieces, 0) || pieces.empty()) {
			continue;
		}
		job->children.push_back(child);
		for (Piece& p : pieces) {
			job->pieces.push_back(std::move(p));
		}
	}
	if (job->children.size() < 2) {
		delete job;
		return nullptr;
	}
	IncRef(node);
	for (const UInt32 child : job->children) {
		IncRef(child);
	}
	return job;
}

// Worker: a shape's arrays as the logic reads them. The triangle list is copied (strips are turned into it).
lm::Source SourceOf(const Piece& piece) {
	lm::Source s;
	const UInt32 data = At(piece.geometry + 0xB4);
	s.vertices = At16(data + 0x08);
	s.points = reinterpret_cast<const float*>(At(data + 0x1C));
	s.normals = reinterpret_cast<const float*>(At(data + 0x20));
	s.colours = reinterpret_cast<const float*>(At(data + 0x24));
	s.uvs = reinterpret_cast<const float*>(At(data + 0x28));
	s.uvSets = static_cast<UInt16>(At16(data + 0x2C) & 0x3F);
	if (s.uvs == nullptr) {
		s.uvSets = 0;
	}
	if (Is(data, "NiTriStripsData")) {
		const auto* lengths = reinterpret_cast<const UInt16*>(At(data + 0x48));
		const auto* points = reinterpret_cast<const UInt16*>(At(data + 0x4C));
		if (lengths != nullptr && points != nullptr) {
			s.triangles = lm::StripsToTriangles(lengths, At16(data + 0x44), points);
		}
	} else {
		const auto* list = reinterpret_cast<const UInt16*>(At(data + 0x48));
		if (list != nullptr) {
			s.triangles.assign(list, list + At16(data + 0x40) * 3);
		}
	}
	if (!lm::TrianglesInRange(s.triangles, s.vertices)) {
		s.triangles.clear();
	}
	s.place = piece.place;
	s.key = piece.key;
	return s;
}

void* EngineCopy(const void* from, std::size_t bytes) {
	if (bytes == 0) {
		return nullptr;
	}
	void* to = reinterpret_cast<void*>(static_cast<std::uintptr_t>(reinterpret_cast<NewFn>(0x00401F00)(static_cast<UInt32>(bytes))));
	std::memcpy(to, from, bytes);
	return to;
}

// Worker: one merged shape in the engine's own objects - NiTriShapeData over arrays from the engine's heap (its
// destructor frees them), an NiTriShape over it, the first source's flags, a clone of each of its properties and its
// shader (a reference), as the engine's clone of a placed copy carries them.
UInt32 BuildShape(const lm::Merged& m, UInt32 source) {
	const UInt16 vertices = static_cast<UInt16>(m.points.size() / 3);
	const UInt16 triangles = static_cast<UInt16>(m.triangles.size() / 3);
	void* points = EngineCopy(m.points.data(), m.points.size() * 4);
	void* normals = EngineCopy(m.normals.data(), m.normals.size() * 4);
	void* colours = EngineCopy(m.colours.data(), m.colours.size() * 4);
	void* uvs = EngineCopy(m.uvs.data(), m.uvs.size() * 4);
	void* list = EngineCopy(m.triangles.data(), m.triangles.size() * 2);
	const UInt32 data = reinterpret_cast<NewFn>(0x00401F00)(0x58);
	reinterpret_cast<DataCtorFn>(0x0071FB40)(data, vertices, points, normals, colours, uvs, uvs != nullptr ? m.uvSets : 0, 0, triangles, list);
	const UInt32 shape = reinterpret_cast<NewFn>(0x00401F00)(0xC0);
	reinterpret_cast<ShapeCtorFn>(0x00717570)(shape, data);
	*reinterpret_cast<UInt16*>(shape + 0x18) = static_cast<UInt16>(At16(source + 0x18) & ~1u);
	for (UInt32 node = At(source + 0x98 + 0x04); node != 0; node = At(node)) {
		const UInt32 p = At(node + 0x08);
		if (p == 0) {
			continue;
		}
		const UInt32 clone = reinterpret_cast<CtorFn>(0x00700900)(p);
		if (PropertyType(clone) == 4) {
			// The shader property holds the tangent space of its geometry's vertices (spTangentSpaceData +0xD4,
			// tes4decomp BSShaderProperty.h); the clone's is the source's, for other vertices. Dropped here, the
			// property's SetupGeometry makes one for the merged shape (CreateTangentSpaceSimple).
			const UInt32 tangents = At(clone + 0xD4);
			*reinterpret_cast<UInt32*>(clone + 0xD4) = 0;
			ReleaseOffMain(tangents);
		}
		reinterpret_cast<AttachPropertyFn>(0x00405680)(shape, clone);
	}
	const UInt32 shader = At(source + 0xBC);
	IncRef(shader);
	*reinterpret_cast<UInt32*>(shape + 0xBC) = shader;
	// The property's own setup (lm::SetupForLighting), which PrepareObject's path for a shape that has a shader skips: the
	// tangent space of the merged vertices and the additional geometry data (its streams) the draw packs from. The
	// engine's copies share their model's, made when the model was prepared.
	for (UInt32 node = At(shape + 0x98 + 0x04); node != 0; node = At(node)) {
		const UInt32 p = At(node + 0x08);
		if (p != 0 && PropertyType(p) == 4) {
			reinterpret_cast<SetupFn>(lm::SetupForLighting(At(p)))(p, shape);
		}
	}
	return shape;
}

// Worker: the merged BSFadeNode of a job, prepared for drawing the way QueuedDistantLOD::BuildDistantLOD prepares a
// copy (the distant fade range, PrepareObject(1, 1, 0), the distant flag 0x2000), all off the scene graph.
void Build(Job& job) {
	LARGE_INTEGER t0, t1, f;
	QueryPerformanceCounter(&t0);
	std::vector<lm::Source> sources;
	sources.reserve(job.pieces.size());
	for (const Piece& p : job.pieces) {
		sources.push_back(SourceOf(p));
	}
	const std::vector<lm::Group> groups = lm::GroupSources(sources);
	UInt32 taken = 0, drawn = 0;
	for (const lm::Group& g : groups) {
		taken += static_cast<UInt32>(g.sources.size());
	}
	for (const lm::Source& s : sources) {
		drawn += s.vertices != 0 && !s.triangles.empty() ? 1u : 0u;  // a shape without triangles draws nothing
	}
	if (groups.empty() || taken != drawn) {
		job.root = 0;  // a shape the merge cannot take would vanish with its copy: leave the cell as it is
		return;
	}
	const UInt32 root = reinterpret_cast<NewFn>(0x00401F00)(0xF0);
	reinterpret_cast<CtorFn>(0x004A0F30)(root);
	IncRef(root);
	for (const lm::Group& g : groups) {
		const lm::Merged m = lm::MergeGroup(sources, g);
		reinterpret_cast<AttachChildFn>(0x0070AF00)(root, BuildShape(m, job.pieces[g.sources.front()].geometry), false);
		job.vertices += g.vertices;
	}
	reinterpret_cast<RangeFn>(0x00483590)(root);
	reinterpret_cast<PrepareFn>(0x007B8940)(root, 1, true, false);
	reinterpret_cast<FlagFn>(0x007D93E0)(root, 0x2000, true);
	job.root = root;
	job.groups = static_cast<UInt32>(groups.size());
	job.shapes = static_cast<UInt32>(sources.size());
	QueryPerformanceCounter(&t1);
	QueryPerformanceFrequency(&f);
	job.buildMs = 1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(f.QuadPart);
}

// The worker thread and its two queues.
SRWLOCK g_lock = SRWLOCK_INIT;
CONDITION_VARIABLE g_wake = CONDITION_VARIABLE_INIT;
std::deque<Job*> g_todo, g_done;

DWORD WINAPI Worker(LPVOID) {
	for (;;) {
		AcquireSRWLockExclusive(&g_lock);
		while (g_todo.empty()) {
			SleepConditionVariableSRW(&g_wake, &g_lock, INFINITE, 0);
		}
		Job* job = g_todo.front();
		g_todo.pop_front();
		ReleaseSRWLockExclusive(&g_lock);
		Build(*job);
		AcquireSRWLockExclusive(&g_lock);
		g_done.push_back(job);
		ReleaseSRWLockExclusive(&g_lock);
	}
}

std::vector<lm::NodeState> g_states;
// At most this many cells are picked in one scan (ten scans a second): a pick walks one cell's copies on the main
// thread.
constexpr UInt32 kJobsPerScan = 8;
double g_pickMs = 0, g_pickWorstMs = 0;
UInt32 g_merges = 0, g_copies = 0, g_shapesBefore = 0, g_shapesAfter = 0, g_dropped = 0;
double g_buildMs = 0, g_buildWorstMs = 0, g_swapMs = 0, g_swapWorstMs = 0;

bool StillThere(const Job& job) {
	for (const UInt32 child : job.children) {
		if (At(child + 0x1C) != job.node) {
			return false;
		}
	}
	return true;
}

// Main thread: puts a finished merge in place of its copies, when they are all still where they were.
void Swap(Job& job) {
	LARGE_INTEGER t0, t1, f;
	QueryPerformanceCounter(&t0);
	lm::NodeState* state = job.slot < g_states.size() && g_states[job.slot].node == job.node ? &g_states[job.slot] : nullptr;
	if (job.root != 0 && StillThere(job)) {
		reinterpret_cast<AttachChildFn>(0x0070AF00)(job.node, job.root, true);
		for (const UInt32 child : job.children) {
			UInt32 out = 0;
			reinterpret_cast<DetachChildFn>(0x0070B120)(job.node, &out, child);
			DecRef(out);
		}
		reinterpret_cast<UpdateFn>(0x00707370)(job.root, 0.0f, false);
		reinterpret_cast<CtorFn>(0x00707610)(job.root);
		++g_merges;
		g_copies += static_cast<UInt32>(job.children.size());
		g_shapesBefore += job.shapes;
		g_shapesAfter += job.groups;
		g_buildMs += job.buildMs;
		g_buildWorstMs = job.buildMs > g_buildWorstMs ? job.buildMs : g_buildWorstMs;
	} else {
		++g_dropped;
	}
	DecRef(job.root);
	for (const UInt32 child : job.children) {
		DecRef(child);
	}
	if (state != nullptr) {
		state->pending = false;
		state->count = At16(job.node + 0xAC + 0x0C);
		state->countAfterMerge = state->count;
	}
	DecRef(job.node);
	QueryPerformanceCounter(&t1);
	QueryPerformanceFrequency(&f);
	const double ms = 1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(f.QuadPart);
	g_swapMs += ms;
	g_swapWorstMs = ms > g_swapWorstMs ? ms : g_swapWorstMs;
}

void Report() {
	if (g_merges == 0 || (g_merges > 5 && g_merges % 100 != 0)) {
		return;
	}
	g_log("LodMerge: %u cells merged (%u left as they were) - %u copies with %u shapes became %u shapes; the worker took %.2f ms a cell "
	      "(worst %.2f); on the main thread the pick %.3f ms (worst %.3f), the swap %.3f ms (worst %.3f)",
	      g_merges, g_dropped, g_copies, g_shapesBefore, g_shapesAfter, g_buildMs / g_merges, g_buildWorstMs, g_pickMs / (g_looked ? g_looked : 1),
	      g_pickWorstMs, g_swapMs / (g_merges + g_dropped), g_swapWorstMs);
}

void TakeFinished() {
	for (;;) {
		AcquireSRWLockExclusive(&g_lock);
		Job* job = nullptr;
		if (!g_done.empty()) {
			job = g_done.front();
			g_done.pop_front();
		}
		ReleaseSRWLockExclusive(&g_lock);
		if (job == nullptr) {
			return;
		}
		const UInt32 before = g_merges;
		Swap(*job);
		delete job;
		if (g_merges != before) {
			Report();
		}
	}
}

// Main thread, five times a second: watches every slot's node and hands one settled cell at a time to the worker.
void Scan(UInt32 grid) {
	const UInt32 slots = At(grid + 0x10);
	const UInt32 n = slots != 0 ? At(grid + 0x0C) * At(grid + 0x0C) : 0;
	if (g_states.size() != n) {
		g_states.assign(n, lm::NodeState{});
	}
	const UInt32 now = GetTickCount();
	UInt32 queued = 0;
	LARGE_INTEGER t0, t1, f;
	for (UInt32 i = 0; i < n; ++i) {
		const UInt32 node = At(slots + i * 0x10 + 0x04);
		lm::NodeState& s = g_states[i];
		lm::Observe(s, node, node != 0 ? At16(node + 0xAC + 0x0C) : 0, now);
		if (node == 0 || queued >= kJobsPerScan || !lm::ReadyToMerge(s, now, g_settleMs, s.count)) {
			continue;
		}
		QueryPerformanceCounter(&t0);
		Job* job = Snapshot(i, node);
		QueryPerformanceCounter(&t1);
		QueryPerformanceFrequency(&f);
		const double ms = 1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(f.QuadPart);
		g_pickMs += ms;
		g_pickWorstMs = ms > g_pickWorstMs ? ms : g_pickWorstMs;
		++g_looked;
		if (job == nullptr) {
			s.countAfterMerge = s.count;
			continue;
		}
		s.pending = true;
		++queued;
		AcquireSRWLockExclusive(&g_lock);
		g_todo.push_back(job);
		ReleaseSRWLockExclusive(&g_lock);
		WakeConditionVariable(&g_wake);
	}
}

DWORD g_nextScan = 0, g_nextStatus = 0;
UInt32 g_lastLooked = 0;

// Every ten seconds when cells were looked at: how many, and why copies stayed as they were.
void Status(DWORD now) {
	if (static_cast<LONG>(now - g_nextStatus) < 0 || g_looked == g_lastLooked) {
		return;
	}
	g_nextStatus = now + 10000;
	g_lastLooked = g_looked;
	g_log("LodMerge: %u cells looked at, %u merged, %u left as they were; copies kept for: culled %u, animated %u, other kind %u, "
	      "skin or no data %u, stored frames %u, property %u, no shader %u",
	      g_looked, g_merges, g_dropped, g_refused[kCulled], g_refused[kAnimated], g_refused[kKind], g_refused[kSkinOrData],
	      g_refused[kStoredFrames], g_refused[kProperty], g_refused[kNoShader]);
}

void BeforeStep() {
	TakeFinished();
	const DWORD now = GetTickCount();
	if (static_cast<LONG>(now - g_nextScan) < 0) {
		return;
	}
	g_nextScan = now + 100;
	Status(now);
	const UInt32 tes = At(kTesPointer);
	if (tes == 0 || At(tes + 0x34) != 0 || At(tes + 0x04) == 0) {
		return;
	}
	AcquireSRWLockShared(&g_lock);
	const bool busy = g_todo.size() >= kJobsPerScan;
	ReleaseSRWLockShared(&g_lock);
	if (!busy) {
		Scan(At(tes + 0x04));
	}
}

}  // namespace

void InstallLodMerge(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr || GetPrivateProfileIntA("Route", "LodMerge", 0, iniPath) == 0) {
		return;
	}
	s_done = true;
	for (const Entry& e : kEntries) {
		// Only called, never patched: an entry another detour holds (a jump, as OBNG's own probes put on Update) is
		// still the function every other caller reaches.
		const bool held = *reinterpret_cast<const UInt8*>(e.address) == 0xE9;
		if (!held && !Verify(e.address, e.bytes, sizeof(e.bytes))) {
			log("LodMerge: off - %s at 0x%08X is not the game's own", e.name, e.address);
			return;
		}
	}
	g_log = log;
	g_settleMs = static_cast<UInt32>(GetPrivateProfileIntA("Route", "LodMergeSettleMs", 2000, iniPath));
	HANDLE thread = CreateThread(nullptr, 0, &Worker, nullptr, 0, nullptr);
	if (thread == nullptr) {
		log("LodMerge: off - no worker thread");
		return;
	}
	CloseHandle(thread);
	if (AddStepHook(&BeforeStep, "the distant cells' merge", log)) {
		log("LodMerge: on - a distant cell's copies are merged into one shape per look once it has settled for %u ms", g_settleMs);
	}
}

}  // namespace obng::plugin
