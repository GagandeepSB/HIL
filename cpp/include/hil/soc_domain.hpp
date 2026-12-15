#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hil/types.hpp"

namespace hil {

enum class SoCDomainType {
    Cpu,
    Firmware,
    Hsio,
    Memory,
    Concurrency,
    Coherency,
    Ubox,
    Hiop,
    Ras,
    Accelerator,
    PowerManagement,
    Reset,
    Pnp,
    Emulation,
    Security,
    Fabric,
    Telemetry
};

struct DomainInterface {
    std::string name;
    std::string protocol;
    std::string peer;
    double nominal_bandwidth_gbps = 0.0;
    double nominal_latency_ns = 0.0;
};

struct DomainCounter {
    std::string name;
    std::string units;
    double nominal_min = 0.0;
    double nominal_max = 0.0;
    std::optional<double> warning_min;
    std::optional<double> warning_max;
    std::optional<double> critical_min;
    std::optional<double> critical_max;
};

struct ValidationCheck {
    std::string name;
    std::string objective;
    std::vector<std::string> required_counters;
    std::vector<std::string> fault_modes;
    bool pre_os_required = true;
};

struct SoCDomain {
    SoCDomainType type = SoCDomainType::Telemetry;
    std::string name;
    std::string mission;
    std::vector<std::string> owners;
    std::vector<std::string> dependencies;
    std::vector<DomainInterface> interfaces;
    std::vector<DomainCounter> counters;
    std::vector<ValidationCheck> checks;
    std::vector<std::string> failure_modes;
    Severity bringup_criticality = Severity::Critical;
};

struct DomainHealth {
    std::string domain;
    Severity severity = Severity::Nominal;
    std::vector<std::string> failed_checks;
    std::vector<std::string> observations;
};

std::string to_string(SoCDomainType type);
std::vector<SoCDomain> build_soc_validation_domains();
std::map<std::string, SoCDomain> domain_map(const std::vector<SoCDomain>& domains);
std::vector<DomainHealth> evaluate_domain_health(
    const std::vector<SoCDomain>& domains,
    const TelemetryFrame& frame);

}  // namespace hil
