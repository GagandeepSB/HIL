#pragma once
#include "ras.hpp"
#include "power.hpp"
#include "watchdog.hpp"
#include "mesh.hpp"
#include "coherence.hpp"
#include <utility>
#include "events.hpp"
#include "core.hpp"
#include "fabric.hpp"
#include "memory.hpp"

namespace hil::soc {
struct Config {
    unsigned cores = 1, depth = 16;
    Tick link = 100, down_until = 0;
    MemoryTiming dram;
    Tick timeout = 0, reboot = 10000;
    std::optional<Thermal> thermal;
    Tick scrub = 10000;
};

class System {
    enum class Stage { report, scrub, access, arrival, delivered, route, retire, feed, expire, reboot };
    struct Event { Stage stage; Request r; unsigned tile = 0; };
    Config cfg_;
    Timeline<Event> clock_;
    Fabric fabric_;
    Ras ras_;
    Firmware fw_;
    Mesh mesh_;
    Coherence coherence_;
    Memory ram_;
    std::vector<Core> cores_;
    std::vector<Power> power_;
    std::vector<bool> busy_;
    bool sending_ = false;
    std::vector<Response> results_;

    void dispatch() {
        if (sending_ || !fw_.ready()) return;
        auto next = fabric_.grant([&](Request r){ return !busy_[r.core] && coherence_.available(r.line); });
        if (!next) return;
        coherence_.reserve(next->line);
        busy_[next->core] = sending_ = true;
        clock_.schedule(after(clock_.now(), cfg_.link), {Stage::delivered, *next});
    }

    void finish(Request r, Status status) {
        coherence_.release(r.line);
        busy_[r.core] = false;
        results_.push_back({r,clock_.now(),status});
    }

    void execute(Request r, bool snoop = true) {
        auto& core = cores_[r.core];
        Tick now = clock_.now();
        if (ras_.poisoned.count(r.line)) {
            finish(r, Status::poisoned);
            return;
        }
        if (snoop) {
            unsigned peers = Coherence::invalidate(cores_,r);
            if (peers) {
                clock_.schedule(after(now, 12ULL * peers), {Stage::access,r});
                return;
            }
        }
        bool bypass = r.ecc != Ecc::clean;
        Tick data = !bypass && core.l1.has(r.line) ? after(now,1) :
                    !bypass && core.l2.has(r.line) ? after(now,5) : ram_.access(now,r.line,r.ecc);
        if (bypass) clock_.schedule(data,{Stage::report,r});
        if (r.ecc == Ecc::fatal) return;
        // A sampled dependent kernel repeated 10k times at 1 GHz.
        Core kernel;
        kernel.op(1,0,0,4);
        kernel.op(2,0,0,2);
        Tick cycles = kernel.op(3,1,2,6);
        Tick duration = cycles * 10000;
        if (cfg_.thermal) duration = power_[r.core].begin(data,duration);
        clock_.schedule(after(data, duration), {Stage::retire,r});
    }

    void handle(Event event) {
        auto r = event.r;
        switch (event.stage) {
        case Stage::report:
            ras_.report(r.line,r.ecc);
            if (r.ecc == Ecc::fatal) {
                for (auto& core : cores_) {
                    core.l1.invalidate(r.line);
                    core.l2.invalidate(r.line);
                }
                clock_.schedule(after(clock_.now(),cfg_.scrub),{Stage::scrub,r});
                finish(r,Status::uncorrectable);
            }
            break;
        case Stage::scrub:
            ras_.scrub(r.line);
            break;
        case Stage::access:
            execute(r,false);
            break;
        case Stage::feed:
            if (fw_.ready()) clock_.schedule(fw_.feed(clock_.now()), {Stage::expire,{}});
            break;
        case Stage::expire:
            if (fw_.expire(clock_.now())) clock_.schedule(after(clock_.now(),cfg_.reboot), {Stage::reboot,{}});
            break;
        case Stage::reboot:
            clock_.schedule(fw_.reboot(clock_.now()), {Stage::expire,{}});
            break;
        case Stage::arrival:
            if (!fabric_.submit(r)) results_.push_back({r,clock_.now(),Status::full});
            break;
        case Stage::delivered:
            sending_ = false;
            if (clock_.now() - cfg_.link < cfg_.down_until) finish(r,Status::lost);
            else clock_.schedule(clock_.now(), {Stage::route,r,r.core});
            break;
        case Stage::route:
            if (event.tile == 0) execute(r);
            else clock_.schedule(mesh_.hop(clock_.now(),event.tile,0,r.expedited),
                                 {Stage::route,r,mesh_.next(event.tile,0)});
            break;
        case Stage::retire:
            if (cfg_.thermal) power_[r.core].idle(clock_.now());
            cores_[r.core].l1.fill(r.line);
            cores_[r.core].l2.fill(r.line);
            finish(r, Status::completed);
            break;
        }
        dispatch();
    }
public:
    explicit System(Config cfg = {}) : cfg_(cfg), fabric_(cfg.cores,cfg.depth),
        fw_(cfg.timeout), ram_(cfg.dram), cores_(cfg.cores), busy_(cfg.cores) {
        if (!cfg.link) throw std::invalid_argument("zero transit time");
        if (cfg.thermal) power_.assign(cfg.cores,Power(*cfg.thermal));
        if (cfg.timeout) clock_.schedule(fw_.feed(0), {Stage::expire,{}});
    }
    const Ras& ras() const { return ras_; }
    Tick resets() const { return fw_.resets(); }
    void heartbeat(Tick time) {
        if (!cfg_.timeout) throw std::logic_error("disabled watchdog");
        clock_.schedule(time,{Stage::feed,{}});
    }
    void send(Request req) {
        if (req.core >= cores_.size()) throw std::invalid_argument("unknown core");
        clock_.schedule(req.issued,{Stage::arrival,req});
    }
    void advance(Tick end) { clock_.advance(end,[&](Event event){ handle(event); }); }
    std::vector<Response> drain() { return std::exchange(results_, {}); }
};
} // namespace hil::soc
