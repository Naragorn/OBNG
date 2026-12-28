#include "Land.h"
#include <fstream>
#include <iostream>

namespace terrain {
void write(const std::string& path, const Bytes& data) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()), data.size());
    out.close();
    check(bool(out), "output write failed");
}

void bake(Cursor packet, const std::string& path) {
    int xCell = packet.get<std::int32_t>(), yCell = packet.get<std::int32_t>();
    check(xCell%32 == 0 && yCell%32 == 0, "unaligned tile");
    auto fallback = rgb(packet.take(3));
    auto nif = packet.blob(), colour = packet.blob(), normal = packet.blob();
    Centres centres;
    centres.fill(INFINITY);
    Heights grid;
    grid.fill(-INFINITY);
    if (!nif.empty()) grid = originalMesh(nif);
    for (int dy : {-Rows, 0, Rows}) {
        for (int dx : {-Rows, 0, Rows}) {
            if (!dx && !dy) continue;
            auto edge = packet.blob();
            if (!edge.empty()) join(grid, originalMesh(edge), dx, dy);
        }
    }
    Image diffuse = colour.empty() ? Image(Side*Side) : original(colour);
    Image normals = normal.empty() ? Image(Side*Side) : original(normal);
    int last = -1, painted = 0;
    while (!packet.data.empty()) {
        int x = packet.get<Byte>(), y = packet.get<Byte>();
        check(x < 34 && y < 34 && y*34+x > last, "bad cell order");
        last = y*34+x;
        Cell cell;
        cell.read({packet.blob()}, fallback);
        int ox = (x-1)*32, oy = (y-1)*32;
        apply(cell, grid, ox, oy);
        if (x && y && x <= 32 && y <= 32) {
            for (int j = Step/2; j < 32; j += Step)
                for (int i = Step/2; i < 32; i += Step)
                    centres[(oy+j)/Step*Rows+(ox+i)/Step] = cell.z[j*33+i];
            cell.paint(diffuse, normals, ox, oy);
            ++painted;
        }
    }
    check(painted == 1024 || (!nif.empty() && !colour.empty() && !normal.empty()), "incomplete tile");
    auto shape = mesh(grid, centres, xCell, yCell);
    check(geometry(shape).count >= Surface+4*Width, "terrain validation failed");
    write(path+".nif", shape);
    write(path+".dds", texture(diffuse, false));
    write(path+"_fn.dds", texture(normals, true));
}
} // namespace terrain

int main(int argc, char** argv) {
    using namespace terrain;
    try {
        check(argc == 3, "usage: obng-landscape PACKET OUTPUT_STEM");
        std::ifstream in(argv[1], std::ios::binary | std::ios::ate);
        auto n = in.tellg();
        check(n > 0 && n <= 128*1024*1024, "invalid packet size");
        Bytes bytes(static_cast<size_t>(n));
        in.seekg(0);
        check(bool(in.read(reinterpret_cast<char*>(bytes.data()), n)), "packet read failed");
        bake({bytes}, argv[2]);
        return 0;
    } catch (const nif::Rejected& e) {
        std::cerr << "Terrain NIF: " << e.reason << '\n';
    } catch (const std::exception& e) {
        std::cerr << "Terrain: " << e.what() << '\n';
    }
    return 1;
}
