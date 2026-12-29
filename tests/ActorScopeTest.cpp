#include "Check.h"
#include "../tools/bench/frames/ActorScope.h"

int main() {
    using namespace obng::bench::heap;
    Section("Nested actor attribution");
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
