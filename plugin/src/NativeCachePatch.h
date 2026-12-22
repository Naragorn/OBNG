#pragma once
#include "Memory.h"

#include <array>
#include <cstring>

namespace obng::plugin::native {
struct Call {
	UInt32 site, original;
	const void* hook;

	std::array<UInt8,5> Code(UInt32 destination) const {
		std::array<UInt8,5> code{0xe8};
		const UInt32 relative = destination - (site + 5);
		std::memcpy(code.data() + 1, &relative, 4);
		return code;
	}
	bool Matches() const { return Verify(site, Code(original).data(), 5); }
	bool Write(bool enable) const {
		return SafeWrite(site, Code(enable ? reinterpret_cast<UInt32>(hook) : original).data(), 5);
	}
};

template<std::size_t N>
bool InstallCalls(const Call (&calls)[N]) {
	for (const auto& c : calls) if (!c.Matches()) return false;
	for (std::size_t i = 0; i < N; ++i) {
		if (calls[i].Write(true)) continue;
		while (i) calls[--i].Write(false);
		return false;
	}
	return true;
}

template<std::size_t N>
bool Jump(UInt32 site, const UInt8 (&expected)[N], const void* hook) {
	static_assert(N >= 5);
	if (!Verify(site, expected, N)) return false;
	std::array<UInt8,N> code;
	code.fill(0x90);
	code[0] = 0xe9;
	const UInt32 relative = reinterpret_cast<UInt32>(hook) - (site + 5);
	std::memcpy(code.data() + 1, &relative, 4);
	return SafeWrite(site, code.data(), N);
}
}  // namespace obng::plugin::native
