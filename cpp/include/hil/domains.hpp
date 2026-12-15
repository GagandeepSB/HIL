#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "hil/network.hpp"
#include "hil/soc_domain.hpp"
#include "hil/types.hpp"
#include "hil/workload.hpp"

namespace hil {

struct SignalModel {
    std::string channel;
    std::string units;
    std::function<double(Seconds)> nominal;
    double noise_amplitude = 0.0;
    FaultMode fault = FaultMode::None;
    double last_value = 0.0;
    double read(Seconds time_s, std::uint64_t cycle);
    double sample(Seconds time_s, std::mt19937& rng) const;
    double apply_fault(double value, std::uint64_t cycle);
};

struct Watchdog {
    std::string name;
    std::string observed_channel;
    double timeout_ms = 100.0;
    double last_heartbeat_ms = 0.0;
    bool expired = false;
};

struct DomainProfile {
    std::string key;
    std::string name;
    std::string description;
    std::vector<SoCDomain> soc_domains;
    std::vector<Component> components;
    std::vector<SignalModel> signals;
    std::vector<ChannelSpec> channels;
    std::vector<VirtualNetwork> networks;
    std::vector<Watchdog> watchdogs;
    std::vector<FaultEvent> fault_schedule;
    std::map<Severity, std::vector<SafetyAction>> safety_policy;
    std::vector<CustomerWorkload> workloads;
};

DomainProfile build_soc_gpu_profile();
DomainProfile build_automotive_profile();
DomainProfile build_profile(const std::string& key);
std::vector<std::string> available_profiles();

}  // namespace hil
