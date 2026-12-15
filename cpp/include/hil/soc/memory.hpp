#pragma once
#include "events.hpp"
#include <algorithm>
#include <optional>

namespace hil::soc {
enum class Ecc { clean, corrected, fatal };
struct MemoryTiming {
    unsigned banks = 4;
    Tick hit = 15, miss = 45, burst = 4, refresh_period = 7800, refresh = 350;
};
class Memory {
    struct Bank {
        Tick free = 0;
        std::optional<Tick> row;
    };
    MemoryTiming t_;
    std::vector<Bank> banks_;
    Tick bus_ = 0;
public:
    explicit Memory(MemoryTiming t = {}) : t_(t), banks_(t.banks) {
        if (!t.banks || !t.hit || !t.miss || !t.burst || !t.refresh_period ||
            after(after(std::max(t.hit,t.miss),t.burst),t.refresh) > t.refresh_period)
            throw std::invalid_argument("invalid memory timing");
    }
    // FCFS reservations. Refresh occupies the tail of each period and closes rows.
    Tick access(Tick now, Tick line, Ecc ecc = Ecc::clean) {
        auto& bank = banks_[line % t_.banks];
        Tick row = line / t_.banks / 128;
        Tick start = std::max(now, bank.free);
        if (t_.refresh) start = std::max(start, bus_ - bus_ % t_.refresh_period);
        auto period = [&](Tick time){ return time / t_.refresh_period; };
        bool hit = bank.row == row && (!t_.refresh || period(start) == period(bank.free-1));
        Tick data = std::max(bus_, after(start, hit ? t_.hit : t_.miss));
        if (t_.refresh && (period(data) != period(start) ||
            data % t_.refresh_period > t_.refresh_period - t_.refresh - t_.burst)) {
            Tick next = after(start, t_.refresh_period - start % t_.refresh_period);
            data = after(next, t_.miss);
        }
        bank.row = row;
        bank.free = bus_ = after(data,t_.burst);
        return after(bus_, ecc == Ecc::corrected ? 8 : 0);
    }
};
} // namespace hil::soc
