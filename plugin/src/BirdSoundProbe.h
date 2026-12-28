#pragma once

#include <intrin.h>

namespace obng::plugin::bird_probe {

using Ticks = unsigned __int64;

struct Times {
	Ticks pick{}, open{}, create{}, copy{};
	const char* source = "none";
};

inline thread_local Times* current = nullptr;

// Only sample the calling thread, and only inside a bird sound request.
class Timer {
public:
	explicit Timer(Ticks Times::*field) : out_(current ? &(current->*field) : nullptr), start_(out_ ? __rdtsc() : 0) {}
	~Timer() {
		if (out_) *out_ += __rdtsc() - start_;
	}
private:
	Ticks* out_;
	Ticks start_;
};

}  // namespace obng::plugin::bird_probe
