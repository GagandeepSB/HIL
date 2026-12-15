#pragma once
#include "events.hpp"
#include <cmath>

namespace hil::soc {
struct Thermal {
    double ambient = 25, resistance = 2, tau_ns = 1e7;
    double high = 85, low = 75, active_w = 40;
};
class Power {
    Thermal cfg_;
    double temp_;
    Tick last_ = 0;
    bool slow_ = false, active_ = false;
    void update(Tick now) {
        if (now < last_) throw std::invalid_argument("power clock reversed");
        double target = cfg_.ambient + (active_ ? cfg_.resistance * cfg_.active_w *
                                        (slow_ ? 0.4 : 1.0) : 0);
        temp_ = target + (temp_ - target) * std::exp(-double(now-last_) / cfg_.tau_ns);
        if (temp_ >= cfg_.high) slow_ = true;
        if (temp_ <= cfg_.low) slow_ = false;
        last_ = now;
    }
public:
    explicit Power(Thermal cfg = {}) : cfg_(cfg), temp_(cfg.ambient) {
        if (!(cfg.tau_ns > 0 && cfg.resistance > 0 && cfg.active_w > 0 &&
              cfg.low > cfg.ambient && cfg.high > cfg.low) ||
            !std::isfinite(cfg.ambient + cfg.active_w * cfg.resistance) ||
            !std::isfinite(cfg.high) || !std::isfinite(cfg.tau_ns))
            throw std::invalid_argument("invalid thermal configuration");
    }
    Tick begin(Tick now, Tick duration) {
        if (active_) throw std::logic_error("core already active");
        update(now);
        active_ = true;
        return slow_ ? after(duration,duration) : duration;
    }
    void idle(Tick now) {
        update(now);
        active_ = false;
    }
    double temperature() const { return temp_; }
};
} // namespace hil::soc
