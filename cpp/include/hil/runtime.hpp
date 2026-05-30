#pragma once

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hil/domains.hpp"
#include "hil/telemetry.hpp"

namespace hil {

struct RuntimeOptions {
    std::string profile_key = "soc-gpu";
    std::uint64_t cycles = 500;
    double hz = 200.0;
    bool stop_on_critical = true;
    std::string telemetry_dir = "logs";
    std::string workload_key;
};

class RollingDetector {
public:
    explicit RollingDetector(std::size_t window, double sigma);
    bool anomaly(double value);

private:
    std::size_t window_;
    double sigma_;
    std::deque<double> values_;
};

class BenchRuntime {
public:
    BenchRuntime(DomainProfile profile, RuntimeOptions options);
    int run();

private:
    TelemetryFrame sample_signals(Seconds time_s, std::uint64_t cycle);
    void apply_workload(TelemetryFrame& frame, Seconds time_s);
    void apply_faults(std::uint64_t cycle);
    std::vector<ChannelStatus> evaluate(const TelemetryFrame& frame);
    void publish_network_traffic(const TelemetryFrame& frame, std::uint64_t cycle);
    std::vector<SafetyAction> actions_for(Severity severity) const;
    Severity aggregate(const std::vector<ChannelStatus>& statuses) const;

    DomainProfile profile_;
    RuntimeOptions options_;
    std::map<std::string, RollingDetector> detectors_;
    std::optional<CustomerWorkload> workload_;
    WorkloadSample last_workload_sample_;
};

}  // namespace hil
