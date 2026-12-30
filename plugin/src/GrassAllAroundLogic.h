#pragma once

namespace obng::plugin::grass_all_around {

// The engine compares acos(dot) with twice this angle. Leave unordered
// values and an already wider cone alone, as in OBVR's GrassConeFor.
constexpr float Cone(float original) {
	return original < 1.6f ? 1.6f : original;
}

}
