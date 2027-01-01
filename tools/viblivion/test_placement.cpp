#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "DxsoTranslator.h"
#include "GrassPlacement.h"

int main(int argc, char** argv) {
    assert(argc==2);
    auto* f=std::fopen(argv[1],"rb");
    std::uint32_t header[3];
    assert(f && std::fread(header,12,1,f)==1);
    unsigned found=0;
    for (unsigned i=0;i<header[1];++i) {
        char name[257]{};
        std::uint32_t bytes;
        assert(std::fread(name,256,1,f) && std::fread(&bytes,4,1,f) && bytes && !(bytes%4) && bytes<=262144);
        std::vector<std::uint32_t> code(bytes/4);
        assert(std::fread(code.data(),bytes,1,f));
        if (std::strncmp(name,"GRASS",5)) continue;
        std::string orig,error;
        rhi::vk::DxsoShaderInfo info{};
        assert(rhi::vk::TranslateDxso(code.data(),code.size(),{},orig,info,error));
        auto adjusted=grassplacement::corrected(orig);
        if (std::strcmp(name,"GRASS2030.vso")) {
            assert(adjusted.empty());
            continue;
        }
        ++found;
        const auto at=orig.find("    if (i == 22) return c22_def;\n");
        assert(at!=orig.npos && !adjusted.empty());
        assert(adjusted==orig.substr(0,at)+orig.substr(orig.find('\n',at)+1));
        assert(adjusted.find("if (i == 22)")==orig.npos);
        assert(adjusted.find("const vec4 c22_def")!=orig.npos);
        assert(adjusted.find("return uint(i) < 256u ? vsc.c[i]")!=orig.npos);
        assert(grassplacement::corrected(adjusted).empty());
        orig[at]^=1;
        assert(grassplacement::corrected(orig).empty());
    }
    assert(std::fclose(f)==0 && found==1);
}
