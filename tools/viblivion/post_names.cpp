// Join worker module IDs to the private package. Some programs share
// generated source. Keep all names and do not infer identity from one.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "DxsoTranslator.h"

static std::uint64_t moduleHash(const std::string& text) {
    std::uint64_t h=1469598103934665603ull;
    for (unsigned char c : text) h=(h^c)*1099511628211ull;
    return h;
}

static bool inspect(std::FILE* f) {
    std::uint32_t header[3];
    if (std::fread(header,12,1,f)!=1 || !header[1] || header[1]>65535) return false;
    for (unsigned i=0;i<header[1];++i) {
        char name[257]{};
        std::uint32_t size;
        if (std::fread(name,256,1,f)!=1 || std::fread(&size,4,1,f)!=1 ||
            !size || size>262144 || size%4 || std::strpbrk(name,"\r\n,")) return false;
        std::vector<std::uint32_t> bytes(size/4);
        if (std::fread(bytes.data(),size,1,f)!=1) return false;
        if (bytes[0]>>16!=0xffff) continue;
        rhi::vk::DxsoShaderInfo info{};
        std::string glsl,error;
        if (!rhi::vk::TranslateDxso(bytes.data(),bytes.size(),{},glsl,info,error)) {
            std::fprintf(stderr,"untranslated pixel program %s\n",name);
            return false;
        }
        std::printf("%016llx,%s,%u,%zu\n",static_cast<unsigned long long>(moduleHash(glsl)),name,size,glsl.size());
    }
    return std::feof(f)==0 && !std::ferror(f);
}

int main(int argc,char** argv) {
    if (argc!=2) return 1;
    auto* f=std::fopen(argv[1],"rb");
    if (!f) return 1;
    std::puts("hash,name,bytes,source_size");
    const auto valid=inspect(f);
    return std::fclose(f)==0 && valid ? 0 : 1;
}
