#include "Check.h"
#include "engine/io/ShapeIndex.h"

#include <string>

int main() {
	using namespace obng::engine::shapes;
	const std::string hash(64, 'b');
	const std::string row = "1000 200 " + hash;
	Index index;
	Check(index.Parse(row + "\r\n2000 400 " + hash + "\n") && index.Size() == 2, "accept exact records");
	Check(!index.Find(1000, 199) && !index.Find(999, 200) && index.Find(1000, 200), "scope by archive offset and size");
	Check(index.Find(1000, 200)->front() == 0xbb, "binary digest");
	Check(!index.Parse(row + "\n" + row) && index.Size() == 0, "duplicate disables index");
	Check(!index.Parse(row + "\n12 14 aa") && !index.Size(), "invalid trailing row leaves no usable entries");
	Check(!index.Parse("1 0 " + hash) && !index.Parse("0 1 " + hash), "zero offset or length refused");
	Check(!index.Parse("1 4294967295 " + hash) && !index.Parse("4294967295 500 " + hash), "size limit and offset overflow");
	Check(!index.Parse("3 8 " + hash + "x") && !index.Parse("3 8 " + std::string(64, 'X')), "malformed digest");
	Check(!index.Parse("") && !index.Parse(std::string(1024 * 1024, 'x')), "empty or oversized index");
	return Failures();
}
