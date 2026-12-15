#pragma once
#include "events.hpp"
#include <array>
#include <optional>
#include <algorithm>

namespace hil::soc {
// Direct mapped, private, non-inclusive caches.
template<std::size_t N> struct Cache {
    std::array<std::optional<Tick>, N> tags{};
    bool has(Tick line) const { return tags[line % N] == line; }
    void invalidate(Tick line) { if (has(line)) tags[line % N].reset(); }
    void fill(Tick line) { tags[line % N] = line; }
};

// Register scoreboard for a single-issue integer stream. Independent operations
// may finish out of order. Retirement is ordered, at most one per cycle.
class Core {
    std::array<Tick,32> ready_{};
    Tick issue_ = 0, retired_ = 0;
public:
    Cache<16> l1;
    Cache<128> l2;
    Tick op(unsigned dst, unsigned a, unsigned b, Tick cycles) {
        if (cycles == 0 || dst >= ready_.size()) throw std::invalid_argument("bad operation");
        Tick start = std::max({issue_, ready_.at(a), ready_.at(b)});
        Tick done = after(start, cycles);
        issue_ = after(start, 1);
        if (dst) ready_[dst] = done; // register renaming, zero reads always ready
        retired_ = std::max(done, after(retired_, 1));
        return retired_;
    }
};
} // namespace hil::soc
