#pragma once
#include "events.hpp"
#include <algorithm>
#include <map>
#include <array>

namespace hil::soc {
// Two physically partitioned lanes per directed edge. Each has two credits.
class Mesh {
    struct Lane {
        Tick free = 0;
        std::array<Tick,2> credits{};
        Tick reserve(Tick now) {
            auto slot = std::min_element(credits.begin(),credits.end());
            Tick start = std::max({now,free,*slot});
            free = after(start,2);
            *slot = after(start,12);
            return after(start,5);
        }
    };
    unsigned width_;
    std::map<std::pair<unsigned,unsigned>,std::array<Lane,2>> edges_;
public:
    explicit Mesh(unsigned width = 4) : width_(width) {
        if (!width) throw std::invalid_argument("empty mesh");
    }
    unsigned next(unsigned from, unsigned to) const {
        if (from % width_ != to % width_)
            return from % width_ < to % width_ ? from+1 : from-1;
        if (from == to) return to;
        return from < to ? from+width_ : from-width_;
    }
    Tick hop(Tick now, unsigned from, unsigned to, bool expedited) {
        if (from == to) return now;
        return edges_[{from,next(from,to)}][expedited].reserve(now);
    }
};
} // namespace hil::soc
