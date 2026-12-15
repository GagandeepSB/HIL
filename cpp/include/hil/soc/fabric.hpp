#pragma once
#include "memory.hpp"
#include "events.hpp"
#include <deque>
#include <optional>

namespace hil::soc {
struct Request {
    Tick id, issued, line;
    unsigned core;
    bool write = false;
    bool expedited = false;
    Ecc ecc = Ecc::clean;
};
enum class Status { completed, full, lost, uncorrectable, poisoned };
struct Response {
    Request request;
    Tick finished;
    Status status;
};

// Single request link. Per-initiator FIFO with round-robin grants.
// A busy destination stalls only its own initiator.
class Fabric {
    std::vector<std::deque<Request>> queues_;
    std::size_t depth_, next_ = 0;
public:
    Fabric(unsigned cores, unsigned depth) : queues_(cores), depth_(depth) {
        if (!cores || !depth) throw std::invalid_argument("empty fabric");
    }
    bool submit(Request req) {
        auto& queue = queues_.at(req.core);
        if (queue.size() == depth_) return false;
        queue.push_back(req);
        return true;
    }
    template<class Ready>
    std::optional<Request> grant(Ready ready) {
        for (std::size_t i = 0; i < queues_.size(); ++i) {
            auto index = (next_ + i) % queues_.size();
            auto& queue = queues_[index];
            if (queue.empty() || !ready(queue.front())) continue;
            auto req = queue.front();
            queue.pop_front();
            next_ = (index + 1) % queues_.size();
            return req;
        }
        return {};
    }
};
} // namespace hil::soc
