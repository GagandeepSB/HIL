#pragma once
#include "events.hpp"
namespace hil::soc {
class Firmware {
    Tick timeout_, deadline_ = 0, resets_ = 0;
    bool recovering_ = false;
public:
    explicit Firmware(Tick timeout) : timeout_(timeout) {}
    bool ready() const { return !recovering_; }
    Tick resets() const { return resets_; }
    Tick feed(Tick now) {
        if (!timeout_ || recovering_) throw std::logic_error("inactive watchdog");
        return deadline_ = after(now,timeout_);
    }
    bool expire(Tick now) {
        if (recovering_ || now != deadline_ || !timeout_) return false;
        recovering_ = true;
        ++resets_;
        return true;
    }
    Tick reboot(Tick now) {
        if (!recovering_) throw std::logic_error("unexpected reboot");
        recovering_ = false;
        return feed(now);
    }
};
} // namespace hil::soc
