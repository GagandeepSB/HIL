#include "hil/runtime.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <numeric>
#include <thread>

namespace hil {
namespace {

double mean(const std::deque<double>& values) {
    if (values.empty()) return 0.0;
    return std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
}

double stdev(const std::deque<double>& values) {
    if (values.size() < 2) return 0.0;
    const double avg = mean(values);
    double sum = 0.0;
    for (double value : values) {
        const double delta = value - avg;
        sum += delta * delta;
    }
    return std::sqrt(sum / static_cast<double>(values.size() - 1));
}

Severity severity_for(const ChannelSpec& spec, double value, std::string& reason) {
    const auto& t = spec.thresholds;
    if (t.critical_min && value < *t.critical_min) {
        reason = "below critical minimum";
        return Severity::Critical;
    }
    if (t.critical_max && value > *t.critical_max) {
        reason = "above critical maximum";
        return Severity::Critical;
    }
    if (t.warning_min && value < *t.warning_min) {
        reason = "below warning minimum";
        return Severity::Warning;
    }
    if (t.warning_max && value > *t.warning_max) {
        reason = "above warning maximum";
        return Severity::Warning;
    }
    if (value < t.nominal_min || value > t.nominal_max) {
        reason = "outside nominal range";
        return Severity::Warning;
    }
    reason = "within nominal range";
    return Severity::Nominal;
}

}  // namespace

RollingDetector::RollingDetector(std::size_t window, double sigma)
    : window_(window), sigma_(sigma) {}

bool RollingDetector::anomaly(double value) {
    if (values_.size() < window_) {
        values_.push_back(value);
        return false;
    }

    const double avg = mean(values_);
    const double sd = std::max(0.001, stdev(values_));
    const bool is_anomaly = std::abs(value - avg) > sigma_ * sd;
    if (!is_anomaly) {
        values_.pop_front();
        values_.push_back(value);
    }
    return is_anomaly;
}

BenchRuntime::BenchRuntime(DomainProfile profile, RuntimeOptions options)
    : profile_(std::move(profile)), options_(std::move(options)) {
    for (const auto& channel : profile_.channels) {
        detectors_.emplace(channel.name, RollingDetector(40, 4.5));
    }
}

int BenchRuntime::run() {
    std::vector<std::string> channel_names;
    for (const auto& channel : profile_.channels) {
        channel_names.push_back(channel.name);
    }

    const std::filesystem::path telemetry_path =
        std::filesystem::path(options_.telemetry_dir) / (profile_.key + "_cpp_telemetry.csv");
    CsvTelemetrySink telemetry(telemetry_path.string(), channel_names);
    const auto start = std::chrono::steady_clock::now();
    const auto period = std::chrono::duration<double>(1.0 / options_.hz);

    std::cout << profile_.name << " running at " << options_.hz << " Hz for "
              << options_.cycles << " cycles\n";
    std::cout << profile_.description << "\n";
    std::cout << "components=" << profile_.components.size()
              << " soc_domains=" << profile_.soc_domains.size()
              << " channels=" << profile_.channels.size()
              << " networks=" << profile_.networks.size() << "\n";

    for (std::uint64_t cycle = 0; cycle < options_.cycles; ++cycle) {
        const auto cycle_start = std::chrono::steady_clock::now();
        const Seconds time_s = std::chrono::duration<double>(cycle_start - start).count();

        apply_faults(cycle);
        auto frame = sample_signals(time_s, cycle);
        publish_network_traffic(frame, cycle);
        auto statuses = evaluate(frame);
        auto domain_health = evaluate_domain_health(profile_.soc_domains, frame);
        const Severity severity = aggregate(statuses);
        const auto actions = actions_for(severity);

        std::vector<NetworkStats> network_stats;
        for (const auto& network : profile_.networks) {
            network_stats.push_back(network.stats());
        }

        for (const auto& domain : domain_health) {
            if (domain.severity == Severity::Critical) {
                std::cout << "domain-critical domain=" << domain.domain << "\n";
            }
        }

        telemetry.write({cycle, time_s, severity, frame, statuses, network_stats, actions});

        if (cycle % static_cast<std::uint64_t>(std::max(1.0, options_.hz)) == 0 || severity == Severity::Critical) {
            const auto worst = std::find_if(statuses.begin(), statuses.end(), [](const ChannelStatus& s) {
                return s.severity != Severity::Nominal;
            });
            std::cout << "cycle=" << cycle << " severity=" << to_string(severity);
            if (worst != statuses.end()) {
                std::cout << " focus=" << worst->channel << " value=" << worst->value
                          << " reason=" << worst->reason;
            }
            std::cout << "\n";
        }

        if (severity == Severity::Critical && options_.stop_on_critical) {
            std::cout << "critical policy invoked; stopping bench loop\n";
            break;
        }

        const auto elapsed = std::chrono::steady_clock::now() - cycle_start;
        const auto sleep_for = period - elapsed;
        if (sleep_for.count() > 0) {
            std::this_thread::sleep_for(std::chrono::duration_cast<std::chrono::microseconds>(sleep_for));
        }
    }

    std::cout << "telemetry=" << telemetry.path() << "\n";
    return 0;
}

TelemetryFrame BenchRuntime::sample_signals(Seconds time_s, std::uint64_t cycle) {
    TelemetryFrame frame;
    for (auto& signal : profile_.signals) {
        frame[signal.channel] = signal.read(time_s, cycle);
    }
    return frame;
}

void BenchRuntime::apply_faults(std::uint64_t cycle) {
    for (const auto& event : profile_.fault_schedule) {
        if (event.cycle != cycle) {
            continue;
        }

        for (auto& signal : profile_.signals) {
            if (signal.channel == event.target) {
                signal.fault = event.mode;
                std::cout << "fault cycle=" << cycle << " signal=" << event.target
                          << " mode=" << to_string(event.mode) << "\n";
            }
        }
        for (auto& network : profile_.networks) {
            if (network.name() == event.target) {
                network.inject_fault(event.mode);
                std::cout << "fault cycle=" << cycle << " network=" << event.target
                          << " mode=" << to_string(event.mode) << "\n";
            }
        }
    }
}

std::vector<ChannelStatus> BenchRuntime::evaluate(const TelemetryFrame& frame) {
    std::vector<ChannelStatus> statuses;
    for (const auto& spec : profile_.channels) {
        const auto value = frame.find(spec.name);
        if (value == frame.end()) {
            continue;
        }

        std::string reason;
        Severity severity = severity_for(spec, value->second, reason);
        auto detector = detectors_.find(spec.name);
        if (severity == Severity::Nominal && detector != detectors_.end() && detector->second.anomaly(value->second)) {
            severity = Severity::Warning;
            reason = "rolling statistical anomaly";
        }
        statuses.push_back({spec.name, value->second, severity, reason});
    }
    return statuses;
}

void BenchRuntime::publish_network_traffic(const TelemetryFrame& frame, std::uint64_t cycle) {
    for (auto& network : profile_.networks) {
        NetworkMessage message;
        message.bus = network.type();
        message.producer = profile_.key;
        message.consumer = "hil-recorder";
        message.identifier = static_cast<std::uint32_t>(cycle & 0x1FFFFFFF);
        message.topic = network.name() + "/state";
        message.payload_bytes = std::max<std::size_t>(32, frame.size() * sizeof(double));
        message.period_ms = 1000.0 / options_.hz;
        network.publish(std::move(message));
        (void)network.drain();
    }
}

std::vector<SafetyAction> BenchRuntime::actions_for(Severity severity) const {
    const auto it = profile_.safety_policy.find(severity);
    if (it == profile_.safety_policy.end()) {
        return {};
    }
    return it->second;
}

Severity BenchRuntime::aggregate(const std::vector<ChannelStatus>& statuses) const {
    Severity result = Severity::Nominal;
    for (const auto& status : statuses) {
        if (status.severity == Severity::Critical) {
            return Severity::Critical;
        }
        if (status.severity == Severity::Warning) {
            result = Severity::Warning;
        }
    }
    return result;
}

}  // namespace hil
