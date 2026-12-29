#pragma once

#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace obng::engine::diagnostics {

// One writer, any number of diagnostic readers. A reader racing a
// publication may miss it but cannot delay the writer, mix generations
// or dereference a live engine object. Only publish plain integer fields.
template<class T>
class PublishedWords {
    using Word = std::uint32_t;
    static_assert(std::atomic<Word>::is_always_lock_free);
    static_assert(std::is_trivially_copyable_v<T> && std::has_unique_object_representations_v<T>);
    static_assert(sizeof(T) % sizeof(Word) == 0);
    using Words = std::array<Word, sizeof(T) / sizeof(Word)>;

public:
    void Clear() { stamp_.store(0, std::memory_order_relaxed); }

    void Publish(const T& value) {
        const auto words = std::bit_cast<Words>(value);
        Clear();
        for (std::size_t i = 0; i < words.size(); ++i)
            data_[i].store(words[i], std::memory_order_release);
        if (!++generation_) ++generation_;
        stamp_.store(generation_, std::memory_order_release);
    }

    bool Available() const { return stamp_.load(std::memory_order_relaxed) != 0; }

    bool Read(T& out) const {
        const Word generation = stamp_.load(std::memory_order_acquire);
        if (!generation) return false;
        Words words;
        for (std::size_t i = 0; i < words.size(); ++i)
            words[i] = data_[i].load(std::memory_order_acquire);
        // Any word observed from a later writer synchronizes with its
        // store, so the final stamp must see at least that writer's Clear.
        // Assume fewer than 2^32-1 publications during this single copy.
        if (stamp_.load(std::memory_order_relaxed) != generation) return false;
        out = std::bit_cast<T>(words);
        return true;
    }

private:
    std::atomic<Word> stamp_{0};
    Word generation_ = 0;
    std::array<std::atomic<Word>, sizeof(T) / sizeof(Word)> data_{};
};
}  // namespace obng::engine::diagnostics
