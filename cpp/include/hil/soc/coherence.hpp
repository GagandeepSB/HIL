#pragma once
#include "events.hpp"
#include "core.hpp"
#include "fabric.hpp"
#include <set>

namespace hil::soc {
// Snoop private caches on exclusive grants. No stale directory entries on eviction.
class Coherence {
    std::set<Tick> reserved_;
public:
    bool available(Tick line) const { return !reserved_.count(line); }
    void reserve(Tick line) {
        if (!reserved_.insert(line).second) throw std::logic_error("duplicate grant");
    }
    void release(Tick line) {
        if (!reserved_.erase(line)) throw std::logic_error("missing grant");
    }
    static unsigned invalidate(std::vector<Core>& cores, Request r) {
        unsigned peers = 0;
        if (r.write) {
            for (unsigned i = 0; i < cores.size(); ++i) {
                if (i == r.core) continue;
                auto& c = cores[i];
                if (c.l1.has(r.line) || c.l2.has(r.line)) ++peers;
                c.l1.invalidate(r.line);
                c.l2.invalidate(r.line);
            }
        }
        return peers;
    }
};
} // namespace hil::soc
