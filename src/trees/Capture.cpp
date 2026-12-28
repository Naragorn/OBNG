// One-shot xOBSE port for a private OBVR harness slot. No installed game objects
// or functions are patched. See knowledge/distant-view.md for the call sites.
#include "Geometry.h"
#include <windows.h>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace {
using namespace trees;
using U = std::uint32_t;
using H = std::uint16_t;
using B = std::uint8_t;
static_assert(sizeof(void*) == 4);

struct Api {
    U version, game, editor, inEditor, unused[2];
    void* (*query)(U);
    U (*handle)();
};
struct Info { U version; const char* name; U build; };
struct Message { const char* sender; U type, length; void* data; };
struct Messages { U version; bool (*listen)(U, const char*, void (*)(Message*)); };
static_assert(offsetof(Api, query) == 24 && offsetof(Message, type) == 4);

struct Branches {
    U level;
    H count, pad;
    const H* lengths;
    const H** strips;
    H vertices, pad2;
    U colour;
    const float* normals;
    U tangent[2];
    const float *centres, *uv;
    U other[3];
};
struct Cards {
    U state[3];
    H count, pad;
    U maps[2];
    const float* centres;
    const float **uv, **corners;
    U colour;
    const float* normals;
    U other[4];
};
struct Geometry { Branches branches; B skip[64]; Cards leaves; B rest[120]; };
struct Textures { const char* bark; U count; const char** maps; U other[4]; };
static_assert(sizeof(Geometry) == 300 && offsetof(Geometry, leaves) == 120);
static_assert(offsetof(Branches, centres) == 36 && offsetof(Cards, corners) == 32);
static_assert(sizeof(Textures) == 28);

template<class T, U construct, U destroy> struct Scratch {
    T value{};
    Scratch() { reinterpret_cast<void(__thiscall*)(T*)>(construct)(&value); }
    ~Scratch() { reinterpret_cast<void(__thiscall*)(T*)>(destroy)(&value); }
};

struct Model { U* table; U unused[2]; void* tree; B rest[72]; };
static_assert(sizeof(Model) == 0x58 && offsetof(Model, tree) == 12);
struct Job {
    Model model;
    Header header;
    FILE* out;
    bool complete;
};

bool branches(Job& job, const Branches& b)
{
    if (!b.count) return true;
    if (!b.strips || !b.lengths || !b.centres || !b.uv || !b.normals) return false;
    for (U s = 0; s < b.count; ++s) {
        auto strip = b.strips[s];
        if (!strip) return false;
        for (U j = 2; j < b.lengths[s]; ++j) {
            if (strip[j] == strip[j-1] || strip[j] == strip[j-2] || strip[j-1] == strip[j-2]) continue;
            Triangle tri;
            for (U k = 0; k < 3; ++k) {
                U i = strip[j-2+k];
                if (i >= b.vertices) return false;
                auto p = b.centres + 3*i, uv = b.uv + 2*i, n = b.normals + 3*i;
                tri.p[k] = {p[0], p[1], p[2], uv[0], uv[1], n[0], n[1], n[2]};
            }
            if (++job.header.wood > 500000 || fwrite(&tri, sizeof(tri), 1, job.out) != 1) return false;
        }
    }
    return true;
}

bool leaves(Job& job, const Cards& c, bool flip)
{
    if (!c.count) return true;
    if (!c.centres || !c.uv || !c.corners || !c.normals) return false;
    for (U i = 0; i < c.count; ++i) {
        Vertex quad[4];
        auto p = c.centres + 3*i, n = c.normals + 3*i, uv = c.uv[i];
        if (!uv || !c.corners[i]) return false;
        for (U k = 0; k < 4; ++k) {
            auto d = c.corners[i] + 4*((k+2)%4);
            quad[k] = {p[0]+d[0], p[1]+d[1], p[2]+d[2], uv[k*2], uv[2*(flip ? 3-k : k)+1],
                       n[0], n[1], n[2]};
        }
        Triangle pair[] = {{{quad[0], quad[1], quad[3]}}, {{quad[1], quad[2], quad[3]}}};
        if (fwrite(pair, sizeof(pair), 1, job.out) != 1) return false;
        job.header.foliage += 2;
    }
    return true;
}

// The geometry virtual runs after Compute, before the original releases the strips.
// Only the stack-owned model has this implementation of the virtual.
void __fastcall collect(Job* job, void*, void*)
{
    Scratch<Geometry, 0x7879A0, 0x787B20> data;
    Scratch<Textures, 0x786FA0, 0x786FC0> names;
    auto& t = names.value;
    void* tree = job->model.tree;
    reinterpret_cast<void(__thiscall*)(void*, Textures*)>(0x78A890)(tree, &t);
    if (t.bark) {
        auto slash = strrchr(t.bark, '\\');
        const char* filename = slash ? slash+1 : t.bark;
        if (strlen(filename) >= sizeof(job->header.bark)) return;
        strcpy_s(job->header.bark, filename);
    }
    bool flip = false;
    if (t.count > 256 || (t.count && !t.maps)) return;
    for (U i = 0; i < t.count; ++i) {
        if (!t.maps[i]) return;
        flip |= strcmp(t.maps[0], t.maps[i]) != 0;
    }
    auto get = reinterpret_cast<void(__thiscall*)(void*, Geometry*, U, short, short, short)>(0x78C6F0);
    get(tree, &data.value, 1, 0, -1, -1);
    if (!branches(*job, data.value.branches)) return;
    if (t.count) {
        get(tree, &data.value, 4, -1, -1, 0);
        if (!leaves(*job, data.value.leaves, flip)) return;
    }
    job->complete = job->header.wood || job->header.foliage;
}

bool capture(Job& job, const char* expected)
{
    auto form = reinterpret_cast<B*(__cdecl*)(U)>(0x46B250)(job.header.form);
    if (!form || form[4] != 0x1E) return false;
    auto component = form+0x24;
    auto modelName = reinterpret_cast<const char*(__thiscall*)(B*)>((*reinterpret_cast<U**>(component))[5]);
    const char* path = modelName(component);
    if (!path || strlen(path) >= 240 || _stricmp(path, expected)) return false;
    auto m = &job.model;
    reinterpret_cast<void(__thiscall*)(Model*)>(0x560960)(m);
    U* original = m->table;
    U local[6];
    memcpy(local, original, sizeof(local));
    local[5] = reinterpret_cast<U>(&collect);
    m->table = local;
    bool ok = reinterpret_cast<bool(__thiscall*)(Model*, B*, U)>(0x560600)(m, form, job.header.seed);
    m->table = original;
    reinterpret_cast<void(__thiscall*)(Model*)>(0x563560)(m);
    return ok && job.complete;
}

void loaded(Message* message)
{
    static bool ran = false;
    if (ran || message->type != 11) return;
    ran = true;
    FILE* log{};
    if (fopen_s(&log, "Data/OBNGTreeOutput/OBNGTreeCapture.log", "w")) return;
    setvbuf(log, nullptr, _IONBF, 0);
    fprintf(log, "event %u\n", message->type);
    FILE* requests{};
    if (fopen_s(&requests, "Data/OBSE/Plugins/OBNGTreeCapture.txt", "rt")) {
        fclose(log);
        return;
    }
    char line[384];
    for (int i = 0; i < 2048 && fgets(line, sizeof(line), requests); ++i) {
        Job job{};
        auto& h = job.header;
        char key[65]{}, path[241]{}, output[48];
        if (sscanf_s(line, "%x %u %64[0-9a-f] %240[^\r\n]", &h.form, &h.seed, key, 65u, path, 241u) != 4
            || strlen(key) != 64 || path[0] != '\\' || strstr(path, "..")) break;
        memcpy(h.fingerprint, key, 64);
        sprintf_s(output, "Data/OBNGTreeOutput/OBNGTree-%08x.otg", h.form);
        fprintf(log, "reading %08x %s\n", h.form, path);
        if (GetFileAttributesA(output) != INVALID_FILE_ATTRIBUTES || fopen_s(&job.out, output, "wb")) continue;
        if (fwrite(&h, sizeof(h), 1, job.out) && capture(job, path) && !fseek(job.out, 0, SEEK_SET)) {
            memcpy(h.magic, "OTG1", 4);
            fwrite(&h, sizeof(h), 1, job.out);
        }
        fprintf(log, "%s wood %u leaves %u\n", h.magic[0] ? "ok" : "failed", h.wood, h.foliage);
        fclose(job.out);
    }
    fclose(requests);
    fclose(log);
}
}

extern "C" __declspec(dllexport) bool OBSEPlugin_Query(const Api* api, Info* info)
{
    *info = {3, "OBNGTreeCapture", 1};
    if (api->inEditor || api->game != 0x010201A0 || !GetEnvironmentVariableA("OBVR_HARNESS", nullptr, 0))
        return false;
    // The Steam 1.2.0416 constructor at 0x5609A1 installs this table.
    if (reinterpret_cast<U>(GetModuleHandleA(nullptr)) != 0x400000) return false;
    const auto table = reinterpret_cast<const U*>(0xA654D4);
    return table[3] == 0x560AC0 && table[5] == 0x5636E0;
}

extern "C" __declspec(dllexport) bool OBSEPlugin_Load(const Api* api)
{
    auto messages = static_cast<Messages*>(api->query(4));
    return messages && messages->listen(api->handle(), "OBSE", loaded);
}
