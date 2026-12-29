// Execute 0x00603500 with synthetic process and scene ports and the complete
// 0x0054B010 from the isolated EXE. Exercise its real six matrix products.
#include "Check.h"
#include "ExeImage.h"
#include "TrackingBonesBridge.h"

#include <array>
#include <csignal>
#include <string>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
namespace t = obng::plugin::tracking;
namespace image = obng::tests::exe_image;
using H = t::Handle;
using Result = t::Plan::Result;
static_assert(sizeof(void*) == sizeof(H));

template<class T>
H Addr(T p) { return reinterpret_cast<H>(p); }

H seen[t::Count]{}, missing[t::Count]{};
H processTable[64], nodeTable[32], process = Addr(processTable), actor[64];
struct Node {
	H vptr = Addr(nodeTable), unused[6]{}, parent = 0, pad[4]{};
	float rotation[9]{1,0,0,0,1,0,0,0,1};
};
static_assert(offsetof(Node,parent) == 0x1c && offsetof(Node,rotation) == 0x30);
Node root, nonAccum, spine, head[7], parent, grand;
using Face = std::array<UInt8,0x200>;
alignas(4) Face face{};
H answers[3], lookups, updates, turns, yaw;
bool detach;

H __thiscall Level(void*) { return 0; }
H __thiscall Data(void*, H) { return Addr(face.data()); }
H __thiscall Lookup(void* self, const char* name) {
	const H expected[]{Addr(&root),Addr(&nonAccum),Addr(&spine)};
	const char* names[]{"Bip01 NonAccum","Bip01 Spine2","Bip01 Head"};
	if (lookups >= 3 || Addr(self) != expected[lookups] || std::strcmp(name, names[lookups])) std::abort();
	return answers[lookups++];
}
void __thiscall Update(void* self) {
	const H expected[]{Addr(&grand),Addr(&parent),Addr(&nonAccum)};
	if (updates >= 3 || Addr(self) != expected[updates]) std::abort();
	++updates;
	if (detach) nonAccum.parent = 0;
}
void __thiscall Rotate(void* self, H value) {
	if (self != &parent) std::abort();
	yaw = value;
	++turns;
}

void Prepare() {
	processTable[2] = Addr(&Level);
	processTable[0xe8 / 4] = Addr(&Data);
	nodeTable[0x58 / 4] = Addr(&Lookup);
	nodeTable[0x74 / 4] = Addr(&Update);
	actor[0x58 / 4] = Addr(&process);
	actor[0x3c / 4] = Addr(&root);
	answers[0] = Addr(&nonAccum);
	answers[1] = Addr(&spine);
	answers[2] = Addr(head);
	nonAccum.parent = Addr(&parent);
	parent.parent = Addr(&grand);
	spine.parent = Addr(&parent);
	for (int i = 0; i != 6; ++i) head[i].parent = Addr(head+i+1);
	face.fill(0);
	lookups = updates = turns = yaw = 0;
	detach = false;
}

void Actor() {
	using F = void (__thiscall *)(H*, float);
	reinterpret_cast<F>(0x00603500)(actor, 0.02f);
}

bool Track(H node) {
	using F = bool (__thiscall *)(void*, float, H, H);
	return reinterpret_cast<F>(0x0054B010)(face.data(), 0.02f, node, Addr(&nonAccum));
}

void VisibleReset(bool hasHead) {
	Prepare();
	if (!hasHead) answers[2] = 0;
	face[0x1d5] = 1;
	actor[0xe0 / 4] = 1;
	Actor();
	Check(lookups == 3 && !actor[0xe0 / 4] && !face[0x1d5], "normal visibility reset even with an unused null head");
}

template<class Run>
bool OriginalFault(Run run) {
	const pid_t child = fork();
	if (child < 0) return false;
	if (child == 0) {
		rlimit noCore{};
		if (setrlimit(RLIMIT_CORE, &noCore)) _exit(1);
		run();
		_exit(0);
	}
	int status{};
	return waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == SIGSEGV;
}

void Missing(bool original) {
	for (H i = 0; i != 2; ++i) {
		Prepare();
		answers[i] = 0;
		if (original) Check(OriginalFault(&Actor), "original dereferences the failed name lookup");
		else {
			Actor();
			Check(lookups == i+1, "stop at the missing receiver");
		}
	}
	for (int i = 0; i <= 6; ++i) {
		Prepare();
		if (i) head[i-1].parent = 0;
		const H node = i ? Addr(head) : 0;
		if (original) Check(OriginalFault([&] { Track(node); }), "original dereferences the missing head or parent");
		else Check(!Track(node) && face == Face{}, "face returns false without publishing any tracking state");
	}
}

bool Write(H at, const void* p, H n) {
	std::memcpy(reinterpret_cast<void*>(at), p, n);
	return true;
}

bool Protect(int flags) {
	return !mprotect(reinterpret_cast<void*>(image::kTextStart), image::kTextSize, flags);
}

bool FailureTests(const t::Plan& plan) {
	for (H fail = 1; fail <= t::Count; ++fail) {
		H count = 0;
		auto outcome = plan.Apply([&](H address, const void* p, H n) {
			return ++count != fail && Write(address,p,n);
		});
		if (outcome != Result::WriteFailed || !t::OriginalBody()) return false;
	}
	H attempts = 0;
	Check(plan.Apply([&](H, const void*, H) { return ++attempts == 1; }) == Result::RollbackFailed &&
	      attempts == 3, "rollback failure reported");
	auto invalid = plan;
	invalid.target[t::Head] = 0;
	if (invalid.Apply(&Write) != Result::Refused || !t::OriginalBody()) return false;
	for (H address : {0x00603500u,0x00603615u,0x00603C96u,0x0054B022u,0x0054B179u,0x0054B3DAu}) {
		auto* p = reinterpret_cast<UInt8*>(address);
		*p ^= 1;
		const auto outcome = plan.Apply(&Write);
		*p ^= 1;
		if (outcome != Result::Refused || !t::OriginalBody()) return false;
	}
	return true;
}

bool Install() {
	auto* p = static_cast<UInt8*>(mmap(nullptr, t::kSize, PROT_READ | PROT_WRITE,
	                                  MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
	if (p == MAP_FAILED) return false;
	t::Plan plan;
	Check(!plan.Emit(p,t::kSize-1,Addr(p),0,0), "reject a short stub buffer");
	if (!plan.Emit(p,t::kSize,Addr(p),Addr(seen),Addr(missing)) ||
	    mprotect(p,t::kSize,PROT_READ | PROT_EXEC) || !Protect(PROT_READ | PROT_WRITE)) return false;
	if (!FailureTests(plan) || plan.Apply(&Write) != Result::Installed) return false;
	Check(plan.Apply(&Write) == Result::Refused, "reject a second install");
	return Protect(PROT_READ | PROT_EXEC);
}

void Redirect(H from, H to) {
	const H delta = to - (from + 5);
	const UInt8 jump = 0xe9;
	Write(from, &jump, 1);
	Write(from+1, &delta, 4);
}

bool Tail() {
	// Keep the real stack frame, lookups, virtual updates and return.
	// Bypass unrelated process callbacks and inject one face getter result.
	if (!Protect(PROT_READ | PROT_WRITE)) return false;
	Redirect(0x00603595,0x00603BF8);
	constexpr UInt8 noFace[]{0x33,0xc0,0xc3};
	Write(0x005E12B0,noFace,sizeof(noFace));
	if (!Protect(PROT_READ | PROT_EXEC)) return false;
	Prepare();
	Actor();
	Check(updates == 3, "grandparent, parent and node are updated in order");
	Prepare();
	nonAccum.parent = 0;
	Actor();
	Check(!updates, "missing parent");
	Prepare();
	parent.parent = 0;
	Actor();
	Check(!updates, "missing grandparent");
	Prepare();
	detach = true;
	Actor();
	Check(updates == 1, "parent detached by an update");

	if (!Protect(PROT_READ | PROT_WRITE)) return false;
	Redirect(0x00603C1C,0x00603C81);
	Redirect(0x0047CAF0,Addr(&Rotate));
	if (!Protect(PROT_READ | PROT_EXEC)) return false;
	for (int i = 0; i != 16; ++i) {
		Prepare();
		spine.parent = 0;
		Actor();
		Check(updates == 3 && !turns, "missing rotation target balances both stacks");
	}
	Prepare();
	// The yaw float occupies the former head slot at the tail.
	answers[2] = 0x3f123456;
	Actor();
	Check(updates == 3 && turns == 1 && yaw == answers[2], "rotation receives unchanged stack argument");
	return true;
}

struct Snapshot {
	Face bytes;
	bool ok;
	bool operator==(const Snapshot&) const = default;
};

using Series = std::array<Snapshot,64>;
Series Valid() {
	Series out{};
	for (H i = 0; i < out.size(); ++i) {
		Prepare();
		head[i%7].rotation[0] = (i&1) ? 1.f : -1.f;
		head[i%7].rotation[4] = head[i%7].rotation[0];
		const bool ok = Track(Addr(head));
		out[i] = {face,ok};
		head[i%7].rotation[0] = head[i%7].rotation[4] = 1.f;
	}
	return out;
}
}  // namespace

int main() {
	std::string where;
	if (!image::Map(&where)) {
		std::printf("SKIPPED: expected Steam 1.2.0416 reference at %s\n",where.c_str());
		return 77;
	}
	Section("Tracking in 0x00603500 and 0x0054B010");
	if (!t::OriginalBody()) return 1;
	VisibleReset(false);
	VisibleReset(true);
	const Series baseline = Valid();
	Check(baseline[0].bytes != Face{}, "exercise actual tracking output");
	Missing(true);
	if (!Install()) return 1;
	VisibleReset(false);
	VisibleReset(true);
	Check(baseline == Valid(), "unchanged return and all 512 bytes of face state");
	Missing(false);
	if (!Tail()) return 1;
	Check(seen[t::Head] == 71 && missing[t::Head] == 7, "head access and miss counts");
	Check(missing[t::NonAccum] == 1 && missing[t::Spine] == 1 && missing[t::Ancestors] == 2 &&
	      missing[t::Parent] == 1 && missing[t::Rotation] == 16, "only interrupted paths counted");
	return Failures();
}
