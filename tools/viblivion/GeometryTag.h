#pragma once

// Keep the layer set attached to the exact generated colour shader. A
// single-layer selector in c3/c4 cannot describe a fused run.
namespace benchgeo {
struct Tag {
    const void* code;
    unsigned mask;
};
inline Tag& pending() {
    static thread_local Tag tag{};
    return tag;
}

template<class Device, class Code, class Pixel>
auto create(Device* device, Code code, Pixel result, unsigned layers, bool alpha) {
    auto saved = pending();
    pending() = {code, !alpha && layers <= 255 ? layers : 0};
    auto hr = device->CreatePixelShader(code, result);
    pending() = saved;
    return hr;
}
} // namespace benchgeo
