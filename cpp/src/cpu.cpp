#include "hil/cpu.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace hil {

CpuModel::CpuModel(CpuConfig config) : config_(config) {
    if (!config.cores || config.cores > 256 || !config.width || config.width > 16 ||
        !std::isfinite(config.ghz) || config.ghz < 0.1 || config.ghz > 10) {
        throw std::invalid_argument("CPU requires 1-256 cores, width 1-16 and 0.1-10 GHz");
    }
}

CpuSample CpuModel::step(double seconds, double demand_gips, double memory_load,
                         double fabric_load, double throttle_pct) {
    if (!std::isfinite(seconds) || seconds <= 0 || !std::isfinite(demand_gips) ||
        demand_gips < 0 || !std::isfinite(memory_load) || !std::isfinite(fabric_load) ||
        !std::isfinite(throttle_pct)) {
        throw std::invalid_argument("invalid CPU interval or load");
    }
    // Illustrative CPI budget. Assume serialized misses and a fixed branch mix.
    const double base = 1.0 / config_.width;
    const double misses_per_instruction = 0.002 + 0.010 * std::clamp(memory_load, 0.0, 1.0);
    const double latency_ns = 35 + 65 * std::clamp(fabric_load, 0.0, 1.0);
    const double ghz = config_.ghz * (1 - std::clamp(throttle_pct, 0.0, 95.0) / 100);
    const double cpi = base + 0.005 * 12 + misses_per_instruction * latency_ns * ghz;
    const double capacity = config_.cores * ghz / cpi;
    pending_giga_instructions_ += seconds * demand_gips;
    const double retired = std::min(pending_giga_instructions_, seconds * capacity);
    pending_giga_instructions_ -= retired;
    return {1 / cpi, 100 * (1 - base / cpi), 100 * (retired / (seconds * capacity)),
            retired / seconds, 1000 * pending_giga_instructions_ / capacity};
}

void add_cpu_domain(DomainProfile& profile) {
    if (profile.key != "soc-gpu") throw std::invalid_argument("CPU model requires soc-gpu");
    SoCDomain cpu;
    cpu.type = SoCDomainType::Cpu;
    cpu.name = "cpu";
    cpu.mission = "Track host instruction throughput, contention and queued work.";
    cpu.owners = {"cpu-architecture"};
    cpu.dependencies = {"memory", "fabric", "power-management"};
    cpu.counters = {
        {"cpu_ipc", "instructions/cycle", 0, 16, {}, {}, {}, {}},
        {"cpu_stall_pct", "%", 0, 90, {}, 95, {}, 100},
        {"cpu_util_pct", "%", 0, 99, {}, 99.9, {}, 100},
        {"cpu_retired_gips", "GIPS", 0, 40960, {}, {}, {}, {}},
        {"cpu_backlog_ms", "ms", 0, 5, {}, 10, {}, 50},
    };
    cpu.checks = {
        {"host-progress", "Observe retirement and backlog under contention.",
         {"cpu_ipc", "cpu_retired_gips", "cpu_backlog_ms"}, {"host_overload"}, false},
        {"host-stalls", "Track pressure on execution resources.",
         {"cpu_stall_pct", "cpu_util_pct"}, {"memory_contention"}, false},
    };
    Component cluster{"cpu-cluster", "host execution", {}};
    for (const auto& c : cpu.counters) {
        cluster.channels.push_back(c.name);
        profile.channels.push_back({c.name, c.units, {c.nominal_min, c.nominal_max,
            c.warning_min, c.warning_max, c.critical_min, c.critical_max}});
    }
    profile.components.push_back(std::move(cluster));
    profile.soc_domains.push_back(std::move(cpu));
}

}  // namespace hil
