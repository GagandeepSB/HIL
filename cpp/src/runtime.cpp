#include "hil/runtime.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <numeric>
#include <stdexcept>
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
    if (!options_.workload_key.empty()) {
        const auto compatible = std::find_if(
            profile_.workloads.begin(),
            profile_.workloads.end(),
            [this](const CustomerWorkload& workload) {
                return workload.key == options_.workload_key;
            });
        if (compatible == profile_.workloads.end()) {
            throw std::invalid_argument(
                "workload '" + options_.workload_key + "' is not compatible with profile '" + profile_.key + "'");
        }
        workload_ = *compatible;
    }
}

int BenchRuntime::run() {
    if (!std::isfinite(options_.hz) || options_.hz <= 0.0) {
        throw std::invalid_argument("runtime frequency (--hz) must be finite and greater than zero");
    }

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
    if (workload_) {
        std::cout << "workload=" << workload_->name << " type=" << to_string(workload_->type) << "\n";
    }

    for (std::uint64_t cycle = 0; cycle < options_.cycles; ++cycle) {
        const auto cycle_start = std::chrono::steady_clock::now();
        const Seconds time_s = std::chrono::duration<double>(cycle_start - start).count();

        apply_faults(cycle);
        auto frame = sample_signals(time_s, cycle);
        apply_workload(frame, time_s);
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
            if (workload_) {
                std::cout << " workload_phase=" << last_workload_sample_.phase_name
                          << " workload_intensity=" << last_workload_sample_.intensity;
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

void BenchRuntime::apply_workload(TelemetryFrame& frame, Seconds time_s) {
    if (!workload_) {
        return;
    }

    last_workload_sample_ = sample_workload(*workload_, time_s);
    frame["workload_intensity"] = last_workload_sample_.intensity;
    frame["ai_tokens_per_s"] = 3500.0 + 22000.0 * last_workload_sample_.intensity;
    frame["ai_batch_size"] = 1.0 + 127.0 * last_workload_sample_.intensity;
    frame["ai_p99_latency_ms"] = 9.0 + 70.0 * last_workload_sample_.intensity;
    frame["customer_slo_violation_count"] =
        last_workload_sample_.intensity > 0.92 ? (last_workload_sample_.intensity - 0.92) * 20.0 : 0.0;

    for (const auto& override_value : last_workload_sample_.telemetry) {
        frame[override_value.first] = override_value.second;
    }

    const auto pressure = [&sample = last_workload_sample_](const std::string& domain) {
        const auto found = sample.domain_pressure.find(domain);
        return found == sample.domain_pressure.end() ? 0.0 : found->second;
    };

    const double accelerator = pressure("accelerator");
    const double memory = pressure("memory");
    const double fabric = pressure("fabric");
    const double coherency = pressure("coherency");
    const double concurrency = pressure("concurrency");
    const double hsio = pressure("hsio");
    const double pnp = pressure("pnp");
    const double telemetry = pressure("telemetry");
    const double ras = pressure("ras");
    const double security = pressure("security");
    const double pm = pressure("power-management");

    frame["engine_busy_pct"] = std::max(frame["engine_busy_pct"], 35.0 + 64.0 * accelerator);
    frame["sm_occupancy_pct"] = std::max(frame["sm_occupancy_pct"], 30.0 + 68.0 * accelerator);
    frame["preemption_latency_us"] = std::max(frame["preemption_latency_us"], 80.0 + 980.0 * accelerator);
    frame["queue_timeout_count"] = std::max(frame["queue_timeout_count"], accelerator > 0.97 ? 1.0 : 0.0);

    frame["memory_bw_gbps"] = std::max(frame["memory_bw_gbps"], 120.0 + 1450.0 * memory);
    frame["dram_page_conflict_pct"] = std::max(frame["dram_page_conflict_pct"], 3.0 + 24.0 * memory);
    frame["iommu_tlb_miss_pct"] = std::max(frame["iommu_tlb_miss_pct"], 1.0 + 8.0 * memory);

    frame["mesh_util_pct"] = std::max(frame["mesh_util_pct"], 18.0 + 80.0 * fabric);
    frame["noc_latency_ns"] = std::max(frame["noc_latency_ns"], 25.0 + 190.0 * fabric);
    frame["qos_starvation_events"] = std::max(frame["qos_starvation_events"], fabric > 0.95 ? 2.0 : 0.0);

    frame["snoop_filter_miss_pct"] = std::max(frame["snoop_filter_miss_pct"], 2.0 + 12.0 * coherency);
    frame["cache_retry_count"] = std::max(frame["cache_retry_count"], 1.0 + 18.0 * coherency);
    frame["atomic_failures"] = std::max(frame["atomic_failures"], coherency > 0.97 ? 1.0 : 0.0);

    frame["active_domain_count"] = std::max(frame["active_domain_count"], 4.0 + 14.0 * concurrency);
    frame["interrupt_storm_rate"] = std::max(frame["interrupt_storm_rate"], 2500.0 + 52000.0 * concurrency);
    frame["dma_backpressure_pct"] = std::max(frame["dma_backpressure_pct"], 2.0 + 45.0 * concurrency);
    frame["scheduler_deadline_miss_pct"] = std::max(frame["scheduler_deadline_miss_pct"], 0.2 + 6.0 * concurrency);

    frame["pcie_replay_counter"] = std::max(frame["pcie_replay_counter"], 1.0 + 8.0 * hsio);
    frame["pcie_correctable_errors"] = std::max(frame["pcie_correctable_errors"], 1.0 + 5.0 * hsio);
    frame["link_retrain_count"] = std::max(frame["link_retrain_count"], hsio > 0.98 ? 2.0 : 0.0);

    frame["perf_per_watt_score"] = std::max(frame["perf_per_watt_score"], 42000.0 + 26000.0 * (accelerator + pnp) / 2.0);
    frame["sustained_perf_drop_pct"] = std::max(frame["sustained_perf_drop_pct"], 1.0 + 10.0 * pnp);
    frame["thermal_throttle_pct"] = std::max(frame["thermal_throttle_pct"], 2.0 + 24.0 * pnp);
    frame["dvfs_transition_us"] = std::max(frame["dvfs_transition_us"], 90.0 + 420.0 * pm);

    frame["telemetry_drop_pct"] = std::max(frame["telemetry_drop_pct"], 0.02 + 1.2 * telemetry);
    frame["trace_buffer_overrun_count"] = std::max(frame["trace_buffer_overrun_count"], telemetry > 0.96 ? 1.0 : 0.0);
    frame["log_flush_latency_ms"] = std::max(frame["log_flush_latency_ms"], 5.0 + 75.0 * telemetry);

    frame["ecc_correctable_count"] = std::max(frame["ecc_correctable_count"], 2.0 + 12.0 * ras);
    frame["ras_interrupt_latency_us"] = std::max(frame["ras_interrupt_latency_us"], 25.0 + 250.0 * ras);
    frame["firewall_violation_count"] = std::max(frame["firewall_violation_count"], security > 0.95 ? 1.0 : 0.0);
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
        const double workload_scale = workload_ ? (1.0 + last_workload_sample_.intensity * 2.0) : 1.0;
        message.payload_bytes = static_cast<std::size_t>(
            std::max<double>(32.0, static_cast<double>(frame.size() * sizeof(double)) * workload_scale));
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
