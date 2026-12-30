#include "Check.h"
#include "GrassAllAroundLogic.h"

#include <cmath>
#include <initializer_list>
#include <limits>

int main() {
	using obng::plugin::grass_all_around::Cone;
	for (float angle : {0.4045f, 0.606f, 1.6f, 2.0f}) {
		Check(Cone(angle) * 2 > std::acos(-1.0), "covers even the opposite heading");
		Check(Cone(Cone(angle)) == Cone(angle), "safe with OBVR");
	}
	Check(Cone(2.0f) == 2.0f, "keep a wider cone");
	Check(std::isnan(Cone(std::numeric_limits<float>::quiet_NaN())), "keep an unordered angle");
	return Failures();
}
