#include <algorithm>
#include <cmath>
#include <limits>

#include "Check.h"
#include "engine/render/GrassEmpty.h"

namespace {
using namespace obng::engine::render::grass_empty;
using obng::engine::render::grass_cache::Density;

void Route() {
	Section("Route combinations");
	Check(Select(0, false, true) == Mode::Off && Select(3, false, true) == Mode::Off, "off and unsupported");
	Check(Select(1, false, true) == Mode::Compare && Select(1, true, true) == Mode::Compare, "original in comparison mode");
	Check(Select(2, false, true) == Mode::Skip && Select(2, true, true) == Mode::Compare, "recording keeps original calls");
	Check(Select(1, false, false) == Mode::Off && Select(2, true, false) == Mode::Off &&
	      Select(2, false, false) == Mode::Off, "refuse a changed sampler");
}

void Eligibility() {
	Section("No inference from previous outcomes");
	Density values{};
	Check(AllZero(values), "nine exact zero weights");
	bool rejected = true;
	for (float nonzero : {0.01f, -0.0f, std::numeric_limits<float>::denorm_min(), -1.f,
	                      std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
		for (auto& sample : values) {
			sample = nonzero;
			rejected &= !AllZero(values);
			sample = 0;
		}
	}
	Check(rejected, "one changed bit anywhere takes the original path");
	Check(AllZero(values), "no previous sample is kept");
	Check(Bounded(2, 80, 35, 0x007f) && Bounded(2, 64, 80, 0x037f), "cap or model spacing can limit the grid");
	Check(!Bounded(2, 64, 35, 0x007f) && !Bounded(2, 73, 73, 0x007f) &&
	      Bounded(2, 74, 73, 0x007f) && Bounded(2, 73, 74, 0x007f), "eight, seven and six samples");
	Check(!Bounded(2, 80, 0, 0x007f) && !Bounded(2, 0, 80, 0x007f) &&
	      !Bounded(2, 513, 80, 0x007f) && !Bounded(2, 80, 513, 0x007f) &&
	      !Bounded(2, 80, std::numeric_limits<float>::quiet_NaN(), 0x007f) &&
	      !Bounded(3, 80, 80, 0x007f), "undefined or unsupported grids fall back");
	Check(!Bounded(2, 80, 32, 0x077f) && !Bounded(2, 80, 32, 0x0b7f) &&
	      !Bounded(2, 80, 32, 0x0f7f) && !Bounded(2, 80, 32, 0x037e), "rounding or exception mask changed");
}

bool Inside(Word count) {
	const float step = 3.0f / float(count);
	for (Word i = 0; i < count; ++i) {
		const float sample = float(i) * step;
		const float index = std::nearbyint(sample);
		if (index < 0 || index > 2) return false;
	}
	return true;
}

void Footprint() {
	Section("Check the bound against independently sampled grids");
	Check(Inside(6) && !Inside(7) && !Inside(8), "last coordinate 2.5 rounds to two, a denser grid can reach three");
	bool safe = true;
	for (Word evaluation : {1u, 2u, 4u, 8u}) {
		const Word extent = evaluation * 256;
		for (Word minimum = 1; minimum <= extent; ++minimum) {
			for (Word spacing = 1; spacing <= extent; ++spacing) {
				if (!Bounded(evaluation, minimum, float(spacing), 0x037f)) continue;
				const Word actual = std::min(extent / minimum, Word(float(extent) / float(spacing)));
				if (!actual || !Inside(actual)) {
					safe = false;
					break;
				}
			}
		}
	}
	Check(safe, "every admitted integer cap and spacing samples only indices 0 to 2");
}
}  // namespace

int main() {
	Route();
	Eligibility();
	Footprint();
	return Failures();
}
