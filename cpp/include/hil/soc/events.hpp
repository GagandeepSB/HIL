#pragma once

#include <cstdint>
#include <limits>
#include <queue>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace hil::soc {
using Tick = std::uint64_t;  // nanoseconds

inline Tick after(Tick time, Tick duration) {
    if (duration > std::numeric_limits<Tick>::max() - time)
        throw std::overflow_error("simulation clock overflow");
    return time + duration;
}

// Events carry values, never callbacks into a particular model instance.
// Copying the timeline preserves time, pending work and FIFO tie breaks.
template<class Payload>
class Timeline {
    struct Entry {
        Tick time;
        std::uint64_t order;
        Payload payload;
        bool operator<(const Entry& other) const {
            return std::tie(time, order) > std::tie(other.time, other.order);
        }
    };
    std::priority_queue<Entry> queue_;
    Tick now_ = 0;
    std::uint64_t order_ = 0;
public:
    Tick now() const { return now_; }
    std::size_t pending() const { return queue_.size(); }

    void schedule(Tick time, Payload payload) {
        if (time < now_) throw std::invalid_argument("event in the past");
        if (order_ == std::numeric_limits<std::uint64_t>::max())
            throw std::overflow_error("event sequence exhausted");
        queue_.push({time, order_++, std::move(payload)});
    }

    template<class Handler>
    void advance(Tick end, Handler handle, std::size_t budget = 10000000) {
        if (end < now_) throw std::invalid_argument("cannot rewind timeline");
        while (!queue_.empty() && queue_.top().time <= end) {
            if (budget == 0) throw std::runtime_error("event budget exhausted");
            --budget;
            auto event = queue_.top();
            queue_.pop();
            now_ = event.time;
            handle(event.payload);
        }
        now_ = end;
    }
};
} // namespace hil::soc
