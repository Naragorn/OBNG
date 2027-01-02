#include "GrassDepth.h"
#include <cassert>
#include <fstream>
#include <iterator>

int main(int argc,char** argv) {
    using namespace grassdepth;
    State state{true,true,true,true,true,false,false,false,false,true};
    assert(supported(state));
    for (auto member : {&State::indexed,&State::module,&State::single,&State::lessEqual,
                        &State::writes,&State::bias,&State::stencil,&State::query,&State::stereo,&State::rgb}) {
        auto wrong=state;
        wrong.*member=!(state.*member);
        assert(!supported(wrong));
    }
    assert(build("").empty());
    if (argc==2) {
        // Optional internal fixture from the private package translator.
        std::ifstream input(argv[1]);
        std::string source(std::istreambuf_iterator<char>{input},{});
        if (source.size()==3129 && source.back()=='\n') source.pop_back();
        const auto depth=build(source);
        const auto exact=build(source,true);
        assert(exact.find("r0.w != 1.0")==exact.npos && exact.find("d3d_alpha_test(r0.w)")!=exact.npos);
        const auto sample=depth.find("texture(s0,");
        assert(sample<depth.find("r0.w != 1.0") && depth.find("r0.w != 1.0")<depth.find("d3d_alpha_test(r0.w)"));
        assert(depth.find("texture(",sample+1)==depth.npos && depth.find("t5.w")!=depth.npos);
        source[1]^=1;
        assert(build(source).empty() && build(depth).empty());
    }
}
