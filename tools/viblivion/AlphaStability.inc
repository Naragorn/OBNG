// Diagnostic A/B/A/B. The caller has just rendered A and B against the
// same targets. Keep the two outputs until each has been replayed once.
static bool repeatSample(unsigned tag, bool blend, bool painted, bool mismatch) {
    static bool seen[3]{};
    auto& done = seen[tag == 15 ? 0 : blend ? 1 : 2];
    if (!mismatch && (!painted || done)) return false;
    done = true;
    return true;
}

static void repeatAlpha(VulkanDevice& d, unsigned tag, bool blend, Snapshot& colour, Snapshot& depth,
                        const std::vector<Byte>& ref, const std::vector<Byte>& z,
                        const std::vector<Byte>& test, const std::vector<Byte>& testZ,
                        D3DPRIMITIVETYPE type, INT base, Word minimum, Word vertices, const Plan& draw) {
    auto replay = [&](bool original) {
        if (!colour.copy(d, true) || !depth.copy(d, true)) std::abort();
        d.Emit([original] { ::benchalpha::generic() = original; });
        submit(d, draw, type, base, minimum, vertices);
        d.Emit([] { ::benchalpha::generic() = false; });
    };
    replay(true);
    const auto first = differences(ref, colour.read(d, false, 0x33));
    const auto firstZ = differences(z, depth.read(d, false, 0x33));
    replay(false);
    const auto finalColour = colour.read(d, false, 0xcc);
    const auto second = differences(test, finalColour);
    const auto secondZ = differences(testZ, depth.read(d, false, 0xcc));
    const auto cross = differences(ref, finalColour);
    fprintf(stderr, "ReplayCheck tag=%u blend=%u ref=%zu refZ=%zu test=%zu testZ=%zu cross=%zu\n",
            tag, unsigned(blend), first, firstZ, second, secondZ, cross);
}
