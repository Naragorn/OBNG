#include "SceneScope.h"
#include <cassert>
#include <type_traits>

int main() {
    using namespace scenetrace;
    static_assert(!std::is_copy_constructible<Scope>::value, "scopes must unwind once");
    assert(current() == 0);
    {
        Scope grass(405);
        assert(current() == 406);
        {
            Scope first(0);
            assert(current() == 1);
            {
                Scope last(418);
                assert(current() == 419);
                Scope unknown(419);
                assert(current() == 0);
            }
            assert(current() == 1);
        }
        assert(current() == 406);
    }
    assert(current() == 0);
}
