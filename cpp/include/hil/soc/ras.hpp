#pragma once
#include "events.hpp"
#include "memory.hpp"
#include <set>

namespace hil::soc {
struct Ras {
    Tick corrected = 0, fatal = 0, restored = 0;
    std::set<Tick> poisoned;

    void report(Tick line, Ecc error) {
        if (error == Ecc::corrected) ++corrected;
        if (error == Ecc::fatal) {
            poisoned.insert(line);
            ++fatal;
        }
    }
    void scrub(Tick line) {
        if (!poisoned.erase(line)) throw std::logic_error("line already clean");
        ++restored;
    }
};
} // namespace hil::soc
