#include "hil/runtime.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <numeric>
#include <limits>
#include <stdexcept>
#include <thread>

namespace hil {
namespace {

template <class Limits>
Severity severity_for(const Limits& t, double value, const char*& reason) {
    if (!std::isfinite(value)) {
        reason = "non-finite sample";
        return Severity::Critical;
    }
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

// Pressure is usually constant between phase ramps. Cache channel bindings
// and floors, while still applying each time-dependent override every tick.
struct WorkloadPlan {
    WorkloadSample sample;
    std::vector<std::pair<double*, double>> floors;

    void apply(const CustomerWorkload& workload, TelemetryFrame& frame, Seconds time_s) {
        auto next = sample_workload(workload, time_s);
        const bool rebuild = floors.empty() || next.domain_pressure != sample.domain_pressure;
        sample = std::move(next);
        frame["workload_intensity"] = sample.intensity;
        frame["ai_tokens_per_s"] = 3500.0 + 22000.0 * sample.intensity;
        frame["ai_batch_size"] = 1.0 + 127.0 * sample.intensity;
        frame["ai_p99_latency_ms"] = 9.0 + 70.0 * sample.intensity;
        frame["customer_slo_violation_count"] =
            sample.intensity > 0.92 ? (sample.intensity - 0.92) * 20.0 : 0.0;

        for (const auto& item : sample.telemetry) frame.at(item.first) = item.second;
        if (rebuild) bind(frame);
        for (auto [value, minimum] : floors) *value = std::max(*value, minimum);
    }

    void bind(TelemetryFrame& frame);
};

void WorkloadPlan::bind(TelemetryFrame& frame) {
    floors.clear();
    auto floor = [&](const char* name, double minimum) {
        auto it = frame.find(name);
        if (it != frame.end()) floors.emplace_back(&it->second, minimum);
    };
    const auto pressure = [this](const std::string& domain) {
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

    floor("engine_busy_pct", 35.0 + 64.0 * accelerator);
    floor("sm_occupancy_pct", 30.0 + 68.0 * accelerator);
    floor("preemption_latency_us", 80.0 + 980.0 * accelerator);
    floor("queue_timeout_count", accelerator > 0.97 ? 1.0 : 0.0);

    floor("memory_bw_gbps", 120.0 + 1450.0 * memory);
    floor("dram_page_conflict_pct", 3.0 + 24.0 * memory);
    floor("iommu_tlb_miss_pct", 1.0 + 8.0 * memory);

    floor("mesh_util_pct", 18.0 + 80.0 * fabric);
    floor("noc_latency_ns", 25.0 + 190.0 * fabric);
    floor("qos_starvation_events", fabric > 0.95 ? 2.0 : 0.0);

    floor("snoop_filter_miss_pct", 2.0 + 12.0 * coherency);
    floor("cache_retry_count", 1.0 + 18.0 * coherency);
    floor("atomic_failures", coherency > 0.97 ? 1.0 : 0.0);

    floor("active_domain_count", 4.0 + 14.0 * concurrency);
    floor("interrupt_storm_rate", 2500.0 + 52000.0 * concurrency);
    floor("dma_backpressure_pct", 2.0 + 45.0 * concurrency);
    floor("scheduler_deadline_miss_pct", 0.2 + 6.0 * concurrency);

    floor("pcie_replay_counter", 1.0 + 8.0 * hsio);
    floor("pcie_correctable_errors", 1.0 + 5.0 * hsio);
    floor("link_retrain_count", hsio > 0.98 ? 2.0 : 0.0);

    floor("perf_per_watt_score", 42000.0 + 26000.0 * (accelerator + pnp) / 2.0);
    floor("sustained_perf_drop_pct", 1.0 + 10.0 * pnp);
    floor("thermal_throttle_pct", 2.0 + 24.0 * pnp);
    floor("dvfs_transition_us", 90.0 + 420.0 * pm);

    floor("telemetry_drop_pct", 0.02 + 1.2 * telemetry);
    floor("trace_buffer_overrun_count", telemetry > 0.96 ? 1.0 : 0.0);
    floor("log_flush_latency_ms", 5.0 + 75.0 * telemetry);

    floor("ecc_correctable_count", 2.0 + 12.0 * ras);
    floor("ras_interrupt_latency_us", 25.0 + 250.0 * ras);
    floor("firewall_violation_count", security > 0.95 ? 1.0 : 0.0);
}

class SignalPlan {
public:
    SignalPlan(DomainProfile& profile, TelemetryFrame& frame) : sources_(profile.signals) {
        for (auto& source : sources_) {
            auto entry = frame.emplace(source.channel, 0.0);
            if (!entry.second) throw std::invalid_argument("duplicate signal: " + source.channel);
            indices_.emplace(source.channel, values_.size());
            values_.push_back(&entry.first->second);
        }
        std::vector<bool> targeted(sources_.size());
        for (const auto& event : profile.fault_schedule) {
            const auto it = indices_.find(event.target);
            if (it != indices_.end() && event.mode != FaultMode::PacketLoss && event.mode != FaultMode::BusOff) {
                targeted[it->second] = true;
                events_.push_back({&event, &sources_[it->second], nullptr});
                continue;
            }
            const auto net = std::find_if(profile.networks.begin(), profile.networks.end(),
                [&](const auto& network) { return network.name() == event.target; });
            if (net == profile.networks.end() || (event.mode != FaultMode::PacketLoss &&
                event.mode != FaultMode::BusOff && event.mode != FaultMode::ClockSkew && event.mode != FaultMode::None)) {
                throw std::invalid_argument("invalid fault target or mode: " + event.target);
            }
            events_.push_back({&event, nullptr, &*net});
        }
        std::stable_sort(events_.begin(), events_.end(), [](const Event& a, const Event& b) {
            return a.spec->cycle < b.spec->cycle;
        });
        for (std::size_t i = 0; i < sources_.size(); ++i) {
            if (targeted[i] || sources_[i].fault != FaultMode::None) targets_.push_back({i, 0});
        }
    }

    bool has_source(const std::string& name) const {
        return indices_.count(name) != 0;
    }

    void sample(Seconds time_s, std::uint64_t cycle, std::mt19937& rng) {
        while (next_ < events_.size() && events_[next_].spec->cycle == cycle) {
            const auto& event = events_[next_++];
            if (event.signal) event.signal->fault = event.spec->mode;
            else event.network->inject_fault(event.spec->mode);
            std::cout << "fault cycle=" << cycle << (event.signal ? " signal=" : " network=")
                      << event.spec->target << " mode=" << to_string(event.spec->mode) << '\n';
        }
        for (std::size_t i = 0; i < sources_.size(); ++i) *values_[i] = sources_[i].sample(time_s, rng);
        for (auto& target : targets_) target.raw = *values_[target.index];
    }

    // Preserve the shifted sensor reading for skew. Other faults act on the
    // final workload stimulus, including stuck-at on the last emitted value.
    void apply_faults(std::uint64_t cycle) {
        for (auto [i, raw] : targets_) {
            auto& source = sources_[i];
            const double value = source.fault == FaultMode::ClockSkew ? raw : *values_[i];
            *values_[i] = source.apply_fault(value, cycle);
        }
    }

private:
    struct Event {
        const FaultEvent* spec;
        SignalModel* signal;
        VirtualNetwork* network;
    };
    struct Target {
        std::size_t index;
        double raw;
    };
    std::vector<SignalModel>& sources_;
    std::map<std::string, std::size_t> indices_;
    std::vector<double*> values_;
    std::vector<Event> events_;
    std::vector<Target> targets_;
    std::size_t next_ = 0;
};

void step_cpu(CpuModel& cpu, TelemetryFrame& frame, double period, double intensity) {
    const double demand = 1 + 3 * intensity + frame.at("interrupt_storm_rate") * 0.00002;
    const double memory = frame.at("memory_bw_gbps") / 1600;
    const double fabric = frame.at("mesh_util_pct") / 100;
    const double throttle = frame.at("thermal_throttle_pct");
    // Keep invalid measurements visible to the monitor and physical action sink.
    const double invalid = std::numeric_limits<double>::quiet_NaN();
    CpuSample sample{invalid, invalid, invalid, invalid, invalid};
    if (std::isfinite(demand) && demand >= 0 && std::isfinite(memory) &&
        std::isfinite(fabric) && std::isfinite(throttle)) {
        sample = cpu.step(period, demand, memory, fabric, throttle);
    }
    frame.at("cpu_ipc") = sample.ipc;
    frame.at("cpu_stall_pct") = sample.stall_pct;
    frame.at("cpu_util_pct") = sample.utilization_pct;
    frame.at("cpu_retired_gips") = sample.retired_gips;
    frame.at("cpu_backlog_ms") = sample.backlog_ms;
}

}  // namespace

RollingDetector::RollingDetector(std::size_t window, double sigma)
    : window_(window), sigma_(sigma) {
    if (!window || !std::isfinite(sigma) || sigma <= 0) throw std::invalid_argument("invalid rolling detector");
    values_.reserve(window);
}

bool RollingDetector::anomaly(double value) {
    if (!std::isfinite(value)) return true;
    if (values_.size() < window_) {
        values_.push_back(value);
        const double delta = value - mean_;
        mean_ += delta / values_.size();
        m2_ += delta * (value - mean_);
        return false;
    }
    const double variance = window_ > 1 ? m2_ / (window_ - 1) : 0;
    if (std::abs(value - mean_) > sigma_ * std::sqrt(std::max(1e-6, variance))) return true;

    // Replace the oldest accepted reading. Rebase once per turn to bound roundoff.
    const double old = values_[cursor_];
    values_[cursor_] = value;
    const double previous = mean_;
    mean_ += (value - old) / window_;
    m2_ += (value - old) * ((value - mean_) + (old - previous));
    if (++cursor_ == window_) {
        cursor_ = 0;
        mean_ = std::accumulate(values_.begin(), values_.end(), 0.0) / window_;
        m2_ = 0;
        for (double v : values_) m2_ += (v - mean_) * (v - mean_);
    }
    return false;
}

BenchRuntime::BenchRuntime(DomainProfile profile, RuntimeOptions options)
    : profile_(std::move(profile)), options_(std::move(options)) {
    if (options_.cpu) {
        cpu_.emplace(*options_.cpu);
        add_cpu_domain(profile_);
    }
    if (!options_.workload_key.empty()) {
        const auto compatible = std::find_if(profile_.workloads.begin(), profile_.workloads.end(),
            [this](const CustomerWorkload& workload) { return workload.key == options_.workload_key; });
        if (compatible == profile_.workloads.end()) {
            throw std::invalid_argument(
                "workload '" + options_.workload_key + "' is not compatible with profile '" + profile_.key + "'");
        }
        workload_ = *compatible;
    }
}

int BenchRuntime::run(HardwareBridge* bridge) const {
    // Each replay owns its mutable signal, network and CPU state.
    auto profile = profile_;
    auto cpu = cpu_;
    if (bridge && options_.fast) throw std::invalid_argument("hardware bridge requires paced execution");
    using Clock = std::chrono::steady_clock;
    if (!std::isfinite(options_.hz) || options_.hz <= 0 ||
        !std::isfinite(1.0 / options_.hz) || options_.cycles / options_.hz >
            std::chrono::duration<double>(Clock::duration::max()).count() / 2) {
        throw std::invalid_argument("invalid frequency or duration");
    }
    const double period = 1.0 / options_.hz;
    // Map nodes stay stable on insertion. Bind the ordered sampling, validation
    // and CSV views once, leaving inactive workload columns blank.
    TelemetryFrame frame;
    SignalPlan signals(profile, frame);
    WorkloadPlan plan;
    if (workload_) plan.apply(*workload_, frame, 0);
    if (cpu) {
        for (const auto& counter : profile.soc_domains.back().counters) frame.emplace(counter.name, 0);
    }
    std::vector<std::string> names;
    std::vector<const double*> values;
    std::vector<RollingDetector> detectors;
    for (const auto& channel : profile.channels) {
        names.push_back(channel.name);
        auto it = frame.find(channel.name);
        values.push_back(it == frame.end() ? nullptr : &it->second);
        detectors.emplace_back(40, 4.5);
    }
    struct Deadline {
        std::size_t index;
        double limit;
    };
    std::vector<Deadline> deadlines;
    for (const auto& watchdog : profile.watchdogs) {
        auto found = std::find(names.begin(), names.end(), watchdog.observed_channel);
        auto index = static_cast<std::size_t>(found - names.begin());
        if (found == names.end() || !values[index])
            throw std::invalid_argument("missing watchdog source: " + watchdog.name);
        const auto& units = profile.channels[index].units;
        if (units != "us" && units != "ms")
            throw std::invalid_argument("unsupported watchdog units: " + watchdog.name);
        double limit = watchdog.timeout_ms * (units == "us" ? 1000 : 1);
        if (!std::isfinite(limit) || limit <= 0)
            throw std::invalid_argument("invalid watchdog timeout: " + watchdog.name);
        deadlines.push_back({index,limit});
    }
    struct BoundCounter {
        const DomainCounter* spec;
        const double* value;
    };
    std::vector<std::vector<BoundCounter>> domains;
    for (const auto& domain : profile.soc_domains) {
        auto& counters = domains.emplace_back();
        for (const auto& counter : domain.counters) {
            if (!frame.count(counter.name)) throw std::invalid_argument("missing counter: " + counter.name);
            counters.push_back({&counter, &frame.at(counter.name)});
        }
        for (const auto& check : domain.checks) {
            for (const auto& name : check.required_counters) {
                if (!frame.count(name)) throw std::invalid_argument(check.name + " needs " + name);
            }
        }
    }

    std::optional<CsvTelemetrySink> csv;
    if (options_.write_csv) {
        const auto path = std::filesystem::path(options_.telemetry_dir) / (profile.key + "_cpp_telemetry.csv");
        csv.emplace(path.string(), names);
    }
    std::cout << profile.name << " hz=" << options_.hz << " mode=" << (options_.fast ? "fast" : "paced")
              << " channels=" << names.size() << " workload=" << options_.workload_key << '\n';
    std::vector<NetworkStats> stats(profile.networks.size());
    std::mt19937 rng(4242);
    std::uint64_t completed = 0, warnings = 0, critical = 0, overruns = 0;
    const auto start = Clock::now();
    double next_log = 0;
    for (std::uint64_t cycle = 0; cycle < options_.cycles; ++cycle) {
        const Seconds time_s = cycle / options_.hz;
        signals.sample(time_s, cycle, rng);
        if (workload_) plan.apply(*workload_, frame, time_s);
        signals.apply_faults(cycle);
        if (bridge) {
            for (const auto& input : bridge->read_inputs(cycle, time_s)) {
                if (!signals.has_source(input.first)) {
                    throw std::invalid_argument("unknown hardware input: " + input.first);
                }
                frame.at(input.first) = input.second;
            }
        }
        if (cpu) step_cpu(*cpu, frame, period, plan.sample.intensity);
        const double scale = 1 + 2 * plan.sample.intensity;
        const auto bytes = static_cast<std::size_t>(std::max(32.0, frame.size() * sizeof(double) * scale));
        for (std::size_t i = 0; i < stats.size(); ++i) {
            auto& network = profile.networks[i];
            network.account_traffic(bytes, period * 1000);
            stats[i] = network.stats();
        }

        Severity severity = Severity::Nominal;
        const char* reason = "";
        std::size_t focus = values.size();
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (!values[i]) continue;
            const char* detail = "";
            auto state = severity_for(profile.channels[i].thresholds, *values[i], detail);
            if (state == Severity::Nominal && detectors[i].anomaly(*values[i])) {
                state = Severity::Warning;
                detail = "rolling statistical anomaly";
            }
            if (state > severity) {
                severity = state;
                focus = i;
                reason = detail;
            }
        }
        for (std::size_t i = 0; i < domains.size(); ++i) {
            for (const auto& counter : domains[i]) {
                const char* detail = "";
                const auto state = severity_for(*counter.spec, *counter.value, detail);
                severity = std::max(state, severity);
                if (state == Severity::Critical) {
                    if (!critical || time_s >= next_log) std::cout << "domain-critical domain=" << profile.soc_domains[i].name << '\n';
                    break;
                }
            }
        }
        for (const auto& deadline : deadlines) {
            double sample = *values[deadline.index];
            if (!std::isfinite(sample) || sample < 0 || sample >= deadline.limit) {
                severity = Severity::Critical;
                focus = deadline.index;
                reason = "watchdog deadline or invalid duration";
                break;
            }
        }
        ++completed;
        warnings += severity == Severity::Warning;
        critical += severity == Severity::Critical;
        const auto& actions = profile.safety_policy[severity];
        if (bridge) bridge->write_outputs(cycle, severity, actions);
        if (csv) csv->write_row(cycle, time_s, severity, values, actions, stats);
        if (time_s >= next_log || (severity == Severity::Critical && critical == 1)) {
            if (time_s >= next_log) next_log = std::floor(time_s) + 1;
            std::cout << "cycle=" << cycle << " severity=" << to_string(severity);
            if (focus < values.size()) std::cout << " focus=" << names[focus] << " value=" << *values[focus] << " reason=" << reason;
            if (workload_) std::cout << " workload_phase=" << plan.sample.phase_name;
            std::cout << '\n';
        }
        if (severity == Severity::Critical && options_.stop_on_critical) break;
        if (!options_.fast) {
            const auto deadline = start + std::chrono::duration<double>(completed / options_.hz);
            if (Clock::now() > deadline) ++overruns;
            else std::this_thread::sleep_until(deadline);
        }
    }
    if (csv) {
        csv->finish();
        std::cout << "telemetry=" << csv->path() << '\n';
    }
    const double elapsed = std::chrono::duration<double>(Clock::now() - start).count();
    std::cout << "cycles=" << completed << " warnings=" << warnings << " critical=" << critical
              << " overruns=" << overruns << " cycles_per_s=" << (elapsed > 0 ? completed / elapsed : 0) << '\n';
    return critical && options_.fail_on_critical ? 2 : 0;
}

}  // namespace hil
