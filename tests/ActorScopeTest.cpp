#include "Check.h"
#include "../tools/bench/frames/ActorScope.h"

int main() {
    using namespace obng::bench::heap;
    Section("Nested actor attribution");
    constexpr auto who = Focus("FF000BD2", 8);
    Check(who == 0xFF000BD2 && Focus("0012ABCD", 8) == 0x12ABCD, "full reference IDs");
    Check(!Focus(nullptr, 8) && !Focus("00000000", 8) && !Focus("FFFFFFFF", 8) &&
          !Focus("0000000g", 8) && !Focus("0000E a1", 8) && !Focus("FF000BD2", 7) &&
          !Focus("FF000BD2", 9), "reject malformed, reserved or clipped IDs");
    Check(Key(true, who, 30, who) == 30 && Key(true, who + 1, 30, who) == kUnattributed &&
          Key(true, 0, 30, who) == kUnattributed, "return site only within requested scope");
    Form state{};
    Check(Key(true, state, 123) == kUnattributed, "outside an actor");
    {
        ActorScope outer(state, 0x32, 0xFF001234);
        Check(Key(true, state, 123) == 0xFF001234, "dynamic actor retains full ID");
        Check(Key(false, state, 123) == 123, "site mode");
        {
            ActorScope object(state, 0x31, 444);
            ActorScope missing(state, 0x32, 0);
            ActorScope sentinel(state, 0x32, kUnattributed);
            Check(state == 0xFF001234, "non-actor and invalid IDs do not hide outer scope");
            ActorScope creature(state, 0x33, 99);
            Check(state == 99, "nested creature");
        }
        Check(state == 0xFF001234, "restore parent");
    }
    Check(state == 0, "end attribution");
    return Failures();
}
