#pragma once

#include "hil/domains.hpp"

namespace hil {

struct CpuConfig {
    unsigned cores = 4;
    unsigned width = 4;
    double ghz = 2.4;
};

struct CpuSample {
    double ipc;
    double stall_pct;
    double utilization_pct;
    double retired_gips;
    double backlog_ms;
};

// Fluid queue of host instructions. Each step represents one bench interval.
class CpuModel {
public:
    explicit CpuModel(CpuConfig config);
    CpuSample step(double seconds, double demand_gips, double memory_load,
                   double fabric_load, double throttle_pct);
private:
    CpuConfig config_;
    double pending_giga_instructions_ = 0;
};

void add_cpu_domain(DomainProfile& profile);

}  // namespace hil
