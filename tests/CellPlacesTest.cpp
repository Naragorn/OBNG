#include "Check.h"
#include "engine/world/CellPlaces.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <thread>

namespace {
using obng::engine::world::CellPlace;
using obng::engine::world::CellPlaces;
using Word = std::uint32_t;
using List = std::array<CellPlace, 8>;

bool Compare(const List& slots, bool busy, Word count, const CellPlaces<8>& published) {
    const bool active = !busy && count && count <= slots.size();
    if (published.Available() != active) return false;
    for (auto v : slots) {
        for (auto probe : {v, CellPlace{v.world ^ 1, v.x, v.y}, CellPlace{v.world, ~v.x, v.y},
                           CellPlace{v.world, v.x, ~v.y}}) {
            bool expected = false;
            if (active) {
                for (Word i = 0; i < count; ++i)
                    if (slots[i].world == probe.world && slots[i].x == probe.x && slots[i].y == probe.y)
                        expected = true;
            }
            if (published.Match(probe) != expected) return false;
        }
    }
    return true;
}

bool Places() {
    CellPlaces<8> published;
    List slots{};
    if (published.Available() || published.Match({})) return false;
    for (Word i = 0; i < slots.size(); ++i)
        slots[i] = {0xFF000000u + i, INT32_MIN + static_cast<int>(i), INT32_MAX - static_cast<int>(i)};
    for (Word round = 0; round < 2; ++round) {
        for (Word count = 0; count <= slots.size() + 1; ++count) {
            for (bool busy : {false, true, false}) {
                published.Update(busy, count, slots);
                if (!Compare(slots, busy, count, published)) return false;
            }
        }
        slots[3] = slots[0];
        slots[1] = {0, 0, 0};
    }
    for (Word count = slots.size(); count; --count) {
        published.Update(false, count, slots);
        if (!Compare(slots, false, count, published)) return false;
        slots[0] = slots[count-1];
    }
    return true;
}

using Payload = std::array<Word, 25>;

Payload Pattern(Word n) {
    Payload words;
    for (Word i = 0; i < words.size(); ++i) words[i] = n ^ (i * 0x9E3779B9u);
    return words;
}

bool Concurrent() {
    obng::engine::diagnostics::PublishedWords<Payload> source;
    Payload input = Pattern(139), probe = input;
    if (source.Read(probe) || probe != input) return false;
    constexpr Word limit = 100000;
    std::atomic<bool> stop{}, bad{};
    std::atomic<Word> start{}, middle{};
    source.Publish(Pattern(0));
    auto reader = [&] {
        Payload first{};
        if (!source.Read(first) || first != Pattern(0)) bad.store(true);
        start.fetch_add(1);
        bool crossed = false;
        do {
            Payload copy{};
            if (source.Read(copy)) {
                if (copy != Pattern(copy[0]) || copy[0] > limit) bad.store(true);
                if (!crossed && copy[0] == limit / 2) {
                    crossed = true;
                    middle.fetch_add(1);
                }
            } else if (copy != Payload{}) bad.store(true);
        } while (!stop.load());
    };
    std::thread a(reader), b(reader);
    while (start.load() != 2) std::this_thread::yield();
    for (Word i = 1; i <= limit; ++i) {
        source.Publish(Pattern(i));
        if (i == limit / 2) {
            for (Word spin = 0; spin < 100000 && middle.load() != 2; ++spin)
                std::this_thread::yield();
        }
        if (i % 3 == 0) source.Clear();
    }
    stop.store(true);
    a.join();
    b.join();
    if (middle.load() != 2) return false;
    if (bad.load() || !source.Read(probe) || probe != Pattern(limit)) return false;
    source.Clear();
    return !source.Available() && !source.Read(probe) && probe == Pattern(limit);
}
}  // namespace

int main() {
    Section("Cell lookup keys copied at changes on the owner thread");
    Check(Places(), "all counts, busy and empty states, signed extremes, duplicates and removal by replacement");
    Check(Concurrent(), "two concurrent readers across 100,000 publications see whole values or no result");
    return Failures();
}
