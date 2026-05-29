#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hil {

using Seconds = double;
using TelemetryFrame = std::map<std::string, double>;

enum class Severity {
    Nominal,
    Warning,
    Critical
};

enum class FaultMode {
    None,
    Stuck,
    Spike,
    Dropout,
    Drift,
    PacketLoss,
    BusOff,
    ClockSkew,
    MemoryPoison
};

struct Thresholds {
    double nominal_min = 0.0;
    double nominal_max = 0.0;
    std::optional<double> warning_min;
    std::optional<double> warning_max;
    std::optional<double> critical_min;
    std::optional<double> critical_max;
};

struct ChannelSpec {
    std::string name;
    std::string units;
    Thresholds thresholds;
};

struct ChannelStatus {
    std::string channel;
    double value = 0.0;
    Severity severity = Severity::Nominal;
    std::string reason;
};

struct FaultEvent {
    std::uint64_t cycle = 0;
    std::string target;
    FaultMode mode = FaultMode::None;
};

struct SafetyAction {
    std::string name;
    std::string target;
    double commanded_value = 0.0;
};

struct Component {
    std::string name;
    std::string role;
    std::vector<std::string> channels;
};

std::string to_string(Severity severity);
std::string to_string(FaultMode mode);
FaultMode parse_fault_mode(const std::string& value);

}  // namespace hil
