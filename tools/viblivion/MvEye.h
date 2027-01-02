#pragma once
#include <cstring>
namespace eye_cost {
extern bool enabled;
void init();
void mark(int eye,int stage);
void section(const char* name);
}
// The render-thread tag is copied into the existing command stream event.
// Never read the game camera or eye index from the asynchronous Vulkan worker.
namespace mv_eye {
inline thread_local int current = -1;
inline const char* label(const char* name) {
    if (current < 0 || std::strcmp(name,"scene")) return name;
    return current ? "mv.right" : "mv.left";
}
}
