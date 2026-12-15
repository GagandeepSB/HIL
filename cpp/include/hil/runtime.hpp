#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hil/cpu.hpp"
#include "hil/telemetry.hpp"

namespace hil {

struct RuntimeOptions {
    std::string profile_key = "soc-gpu";
    std::uint64_t cycles = 500;
    double hz = 200.0;
    bool stop_on_critical = true;
    std::string telemetry_dir = "logs";
    std::string workload_key;
    bool fast = false;
    bool write_csv = true;
    bool fail_on_critical = false;
    std::optional<CpuConfig> cpu;
};

class RollingDetector {
public:
    explicit RollingDetector(std::size_t window, double sigma);
    bool anomaly(double value);

private:
    std::size_t window_;
    double sigma_;
    std::vector<double> values_;
    std::size_t cursor_ = 0;
    double mean_ = 0;
    double m2_ = 0;
};

// The caller owns the bridge. Return only measured channels, in profile units.
// Action dispatch is synchronous and occurs before logging or early stop.
class HardwareBridge {
public:
    virtual ~HardwareBridge() = default;
    virtual TelemetryFrame read_inputs(std::uint64_t cycle, Seconds time_s) = 0;
    virtual void write_outputs(std::uint64_t cycle, Severity severity,
                               const std::vector<SafetyAction>& actions) = 0;
};

class BenchRuntime {
public:
    BenchRuntime(DomainProfile profile, RuntimeOptions options);
    int run(HardwareBridge* bridge = nullptr) const;

private:
    DomainProfile profile_;
    RuntimeOptions options_;
    std::optional<CpuModel> cpu_;
    std::optional<CustomerWorkload> workload_;
};

}  // namespace hil
