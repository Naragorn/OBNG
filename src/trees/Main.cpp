#include "Billboard.h"
#include <fstream>
#include <iostream>

using namespace trees;
Bytes readFile(const char* path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    auto n = in.tellg();
    check(n > 0 && n <= (64 << 20), "bad input length");
    Bytes bytes(static_cast<size_t>(n));
    in.seekg(0);
    check(bool(in.read(reinterpret_cast<char*>(bytes.data()), n)), "input read failed");
    return bytes;
}

int main(int argc, char** argv) try {
    check(argc == 7, "obng-trees GEOMETRY BARK LEAVES HEIGHT SIDE OUTPUT");
    int side = std::stoi(argv[5]);
    check(side == 128 || side == 256 || side == 512, "expected 128, 256 or 512");
    auto data = readFile(argv[1]);
    Header header;
    check(data.size() >= sizeof(header) && !std::memcmp(data.data(), "OTG1", 4), "bad geometry");
    std::memcpy(&header, data.data(), sizeof(header));
    size_t n = size_t(header.wood)+header.foliage;
    check(n > 0 && n <= 640000 && data.size() == sizeof(header)+n*sizeof(Triangle), "bad triangle count");
    std::vector<Triangle> mesh(n);
    std::memcpy(mesh.data(), data.data()+sizeof(header), n*sizeof(Triangle));
    Target target(frame(mesh, std::stof(argv[4]), side*4));
    auto pass = [&](unsigned start, unsigned count, const char* path, bool foliage) {
        if (!count) return;
        Texture tex(readFile(path));
        for (const auto& tri : std::span(mesh).subspan(start,count)) target.draw(tri, tex, foliage);
    };
    pass(0, header.wood, argv[2], false);
    pass(header.wood, header.foliage, argv[3], true);
    reduce(target.pixels, side*4);
    reduce(target.pixels, side*2);
    auto bytes = encodeTree(target.pixels, side);
    std::ofstream out(argv[6], std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    out.close();
    check(bool(out), "DDS write failed");
    return 0;
} catch (const std::exception& e) {
    std::cerr << "obng-trees: " << e.what() << '\n';
    return 1;
}
