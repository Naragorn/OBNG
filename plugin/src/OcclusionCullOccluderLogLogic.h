#pragma once

// The pop-in probe's occluder log ([Route] OcclusionCullPopProbeOccluders;
// OcclusionCullPopProbeLogic.h for the probe). The probe's first runs
// (docs/subsystems/occlusion-cull.md, 2026-12-04) found distant objects made
// at a cell change tested hidden in their first two passes and seen by the
// third, with the same bound in all of them and no cover over the whole
// screen: something stood in front of them for those passes only. This names
// the candidates: in the first kLoggedPasses passes after a change every draw
// the culler decides is kept with its left eye's rectangle and its bound's
// nearest depth, and whether the pass's tests had gone out when it was drawn
// (a draw after the tests cannot have hidden one). For a blip seen while left
// out, the draws of the pass whose test hid it that overlap its rectangle and
// stand nearer than its bound are the candidates - the largest overlaps
// named. A cover drawn outside the culler's decisions (the sky, the water,
// a pass the culler does not see) is not in the log: no candidate then says
// that. Pure; OcclusionCullOccluderLogLogicTest.

#include <cstdint>

namespace obng::plugin::occlusion_cull::occluder_log {

constexpr std::uint32_t kLoggedPasses = 4;
constexpr std::uint32_t kDrawsPerPass = 8192;
constexpr std::uint32_t kNamed = 5;

struct Draw {
	std::uint32_t geometry = 0;
	float left = 0.0f;
	float top = 0.0f;
	float right = 0.0f;
	float bottom = 0.0f;
	float depth = 0.0f;           // the bound's nearest
	bool afterTests = false;      // drawn after the pass's tests went out
};

struct Pass {
	std::uint32_t frame = 0;  // 0: unused
	std::uint32_t count = 0;
	std::uint32_t dropped = 0;  // draws past kDrawsPerPass
	Draw draws[kDrawsPerPass];
};

struct Candidate {
	std::uint32_t geometry = 0;
	float overlap = 0.0f;  // of the target's rectangle, 0..1
	float depth = 0.0f;
};

struct Found {
	bool passLogged = false;   // the pass is in the log
	bool targetFound = false;  // the target was drawn (decided) in it
	std::uint32_t considered = 0;  // draws overlapping and nearer, before the tests
	Candidate named[kNamed];
	std::uint32_t namedCount = 0;
	Draw target;
};

inline float Overlap(const Draw& a, const Draw& b) {
	const float l = a.left > b.left ? a.left : b.left;
	const float t = a.top > b.top ? a.top : b.top;
	const float r = a.right < b.right ? a.right : b.right;
	const float bt = a.bottom < b.bottom ? a.bottom : b.bottom;
	if (!(r > l) || !(bt > t)) {
		return 0.0f;
	}
	return (r - l) * (bt - t);
}

class Log {
public:
	// A pass begins; `logged`: it is one of the first passes after a change.
	void Begin(std::uint32_t frame, bool logged) {
		current_ = nullptr;
		if (!logged) {
			return;
		}
		Pass& p = passes_[frame % kLoggedPasses];
		p.frame = frame;
		p.count = 0;
		p.dropped = 0;
		current_ = &p;
	}

	bool Logging() const { return current_ != nullptr; }

	void Add(const Draw& d) {
		if (current_ == nullptr) {
			return;
		}
		if (current_->count >= kDrawsPerPass) {
			++current_->dropped;
			return;
		}
		current_->draws[current_->count++] = d;
	}

	// The candidates that hid `geometry` in pass `frame`.
	Found Occluders(std::uint32_t frame, std::uint32_t geometry) const {
		Found f;
		const Pass& p = passes_[frame % kLoggedPasses];
		if (p.frame != frame || frame == 0) {
			return f;
		}
		f.passLogged = true;
		for (std::uint32_t i = 0; i < p.count; ++i) {
			if (p.draws[i].geometry == geometry) {
				f.target = p.draws[i];
				f.targetFound = true;
				break;
			}
		}
		if (!f.targetFound) {
			return f;
		}
		const float area = (f.target.right - f.target.left) * (f.target.bottom - f.target.top);
		if (!(area > 0.0f)) {
			return f;
		}
		for (std::uint32_t i = 0; i < p.count; ++i) {
			const Draw& d = p.draws[i];
			if (d.geometry == geometry || d.afterTests || !(d.depth < f.target.depth)) {
				continue;
			}
			const float share = Overlap(d, f.target) / area;
			if (!(share > 0.0f)) {
				continue;
			}
			++f.considered;
			Candidate c{d.geometry, share, d.depth};
			Insert(f, c);
		}
		return f;
	}

private:
	static void Insert(Found& f, const Candidate& c) {
		std::uint32_t at = f.namedCount;
		while (at > 0 && f.named[at - 1].overlap < c.overlap) {
			--at;
		}
		if (at >= kNamed) {
			return;
		}
		const std::uint32_t last = f.namedCount < kNamed ? f.namedCount : kNamed - 1;
		for (std::uint32_t i = last; i > at; --i) {
			f.named[i] = f.named[i - 1];
		}
		f.named[at] = c;
		if (f.namedCount < kNamed) {
			++f.namedCount;
		}
	}

	Pass passes_[kLoggedPasses];
	Pass* current_ = nullptr;
};

}  // namespace obng::plugin::occlusion_cull::occluder_log
