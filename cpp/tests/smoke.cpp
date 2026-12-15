#include "hil/domains.hpp"
#include "hil/network.hpp"
#include "hil/runtime.hpp"

#include <algorithm>
#include <iostream>
#include <fstream>
#include <iterator>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <set>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

void assert_domain_graph_is_valid(const hil::DomainProfile& profile) {
    std::set<std::string> domain_names;
    for (const auto& domain : profile.soc_domains) {
        const bool inserted = domain_names.insert(domain.name).second;
        check(inserted, "duplicate SoC domain: " + domain.name);
        check(!domain.mission.empty(), "missing mission for domain: " + domain.name);
        check(!domain.checks.empty(), "missing checks for domain: " + domain.name);
        check(!domain.counters.empty(), "missing counters for domain: " + domain.name);
    }

    for (const auto& domain : profile.soc_domains) {
        for (const auto& dependency : domain.dependencies) {
            check(
                domain_names.find(dependency) != domain_names.end(),
                "domain " + domain.name + " depends on missing domain: " + dependency);
        }
    }
}

void assert_domain_telemetry_is_materialized(const hil::DomainProfile& profile) {
    std::set<std::string> channels;
    std::set<std::string> signals;
    for (const auto& channel : profile.channels) {
        channels.insert(channel.name);
    }
    for (const auto& signal : profile.signals) {
        signals.insert(signal.channel);
    }

    for (const auto& domain : profile.soc_domains) {
        for (const auto& counter : domain.counters) {
            check(channels.find(counter.name) != channels.end(), "missing channel for counter: " + counter.name);
            check(signals.find(counter.name) != signals.end(), "missing signal for counter: " + counter.name);
        }
        for (const auto& validation_check : domain.checks) {
            for (const auto& counter : validation_check.required_counters) {
                check(channels.find(counter) != channels.end(), "check needs missing channel: " + counter);
                check(signals.find(counter) != signals.end(), "check needs missing signal: " + counter);
            }
        }
    }
}

void assert_workloads_are_covered(const hil::DomainProfile& profile) {
    std::vector<std::string> domain_names;
    std::vector<std::string> network_names;
    for (const auto& domain : profile.soc_domains) {
        domain_names.push_back(domain.name);
    }
    for (const auto& network : profile.networks) {
        network_names.push_back(network.name());
    }

    auto invalid = profile.workloads.at(0);
    invalid.required_domains.push_back("unknown-domain");
    invalid.network_dependencies.push_back("unknown-link");
    invalid.phases.at(0).domain_pressure["unknown-phase"] = 1;
    invalid.steady_state_pressure["unknown-steady"] = 1;
    const auto rejected = hil::validate_workload_coverage({invalid}, domain_names, network_names);
    std::set<std::pair<std::string, std::string>> missing;
    for (const auto& issue : rejected) {
        check(issue.workload_key == invalid.key, "wrong workload in coverage issue");
        missing.emplace(issue.missing_kind, issue.missing_name);
    }
    check(missing == std::set<std::pair<std::string, std::string>>{
        {"domain", "unknown-domain"}, {"network", "unknown-link"},
        {"phase-domain", "unknown-phase"}, {"steady-domain", "unknown-steady"}},
        "workload validator must reject missing dependencies and pressure domains");

    const auto issues = hil::validate_workload_coverage(profile.workloads, domain_names, network_names);
    for (const auto& issue : issues) {
        check(
            false,
            "workload coverage issue workload=" + issue.workload_key +
                " kind=" + issue.missing_kind +
                " name=" + issue.missing_name);
    }
}

void check_cpu() {
    hil::CpuModel cpu({1, 4, 2});
    const auto busy = cpu.step(0.01, 20, 0, 0, 0);
    check(busy.backlog_ms > 0 && busy.utilization_pct == 100, "overload queues work");
    const auto drained = cpu.step(1, 0, 0, 0, 0);
    check(drained.backlog_ms == 0, "idle interval drains queue");
    check(std::abs(0.01 * busy.retired_gips + drained.retired_gips - 0.2) < 1e-10,
          "CPU conserves instructions");
    const auto loaded = cpu.step(0.01, 20, 1, 1, 0);
    check(loaded.ipc < busy.ipc && loaded.stall_pct > busy.stall_pct, "contention increases stalls");
    check(cpu.step(0.01, 20, 1, 1, 50).retired_gips < loaded.retired_gips,
          "thermal throttle reduces throughput");
    hil::CpuModel narrow({1, 1, 2});
    check(narrow.step(0.01, 20, 0, 0, 0).ipc < busy.ipc, "issue width affects IPC");
}

void check_bridge() {
    struct FakeBridge : hil::HardwareBridge {
        std::string rail = "vdd_gpu_v";
        int reads = 0;
        int writes = 0;
        hil::TelemetryFrame read_inputs(std::uint64_t, double) override {
            ++reads;
            return {{rail, 0.0}};
        }
        void write_outputs(std::uint64_t cycle, hil::Severity state,
                           const std::vector<hil::SafetyAction>& actions) override {
            ++writes;
            check(cycle == 0 && state == hil::Severity::Critical, "immediate hardware rail trip");
            const std::vector<hil::SafetyAction> soc = {
                {"quiesce-dma-engines", "linux-kernel-driver", 1},
                {"assert-gpu-reset", "gpu-gsp-firmware", 1},
                {"disable-power-stage", "power-management-ic", 0},
                {"persist-crashdump", "bench-udp-telemetry", 1},
            };
            const std::vector<hil::SafetyAction> car = {
                {"command-zero-torque", "vehicle-control-ecu", 0},
                {"open-safety-contactor", "safety-supervisor", 0},
                {"enable-fault-lamps", "body-domain-controller", 1},
                {"persist-diagnostic-snapshot", "bench-udp-telemetry", 1},
            };
            const auto& expected = rail == "vdd_gpu_v" ? soc : car;
            check(std::equal(actions.begin(), actions.end(), expected.begin(), expected.end(),
                [](const auto& a, const auto& b) {
                    return a.name == b.name && a.target == b.target && a.commanded_value == b.commanded_value;
                }), "critical output contract for " + rail);
        }
    } bridge;
    hil::RuntimeOptions options;
    options.cycles = 2;
    options.write_csv = false;
    options.fast = true;
    try {
        hil::BenchRuntime(hil::build_soc_gpu_profile(), options).run(&bridge);
        check(false, "unpaced bridge must be rejected");
    } catch (const std::invalid_argument&) {
    }
    options.fast = false;
    hil::BenchRuntime(hil::build_soc_gpu_profile(), options).run(&bridge);
    FakeBridge car;
    car.rail = "battery_voltage_v";
    hil::BenchRuntime(hil::build_automotive_profile(), options).run(&car);
    check(car.reads == 1 && car.writes == 1, "automotive bridge stops on first critical sample");
    check(bridge.reads == 1 && bridge.writes == 1, "bridge stops on first critical sample");
}

void check_validation() {
    hil::RollingDetector detector(4, 3);
    for (int i = 0; i < 100; ++i) {
        check(!detector.anomaly(1000000.0 + (i % 2) * 0.01), "stable stream accepted");
        if (i > 3) check(detector.anomaly(1000020.0), "repeated outlier excluded from baseline");
    }
    hil::RuntimeOptions options;
    options.cycles = 1;
    options.fast = true;
    options.write_csv = false;
    options.fail_on_critical = true;
    auto profile = hil::build_soc_gpu_profile();
    profile.signals.front().nominal = [](double) { return std::numeric_limits<double>::quiet_NaN(); };
    check(hil::BenchRuntime(profile, options).run() == 2, "non-finite sample trips policy");
    profile.fault_schedule.push_back({0, "unknown-target", hil::FaultMode::Stuck});
    try {
        hil::BenchRuntime(profile, options).run();
        check(false, "invalid scheduled fault must fail setup");
    } catch (const std::invalid_argument&) {
    }
    profile.fault_schedule.clear();
    profile.soc_domains.front().checks.front().required_counters.push_back("missing");
    try {
        hil::BenchRuntime(profile, options).run();
        check(false, "missing required counter must fail setup");
    } catch (const std::invalid_argument&) {
    }
}

}  // namespace

int main() {
    check_bridge();
    check_cpu();
    check_validation();
    auto soc = hil::build_soc_gpu_profile();
    auto car = hil::build_automotive_profile();

    check(soc.channels.size() >= 15, "SoC profile should expose telemetry channels");
    check(soc.soc_domains.size() >= 14, "SoC profile should expose SoC domains");
    check(soc.networks.size() >= 5, "SoC profile should expose networks");
    check(soc.workloads.size() >= 5, "SoC profile should expose compatible workloads");
    check(car.channels.size() >= 14, "automotive profile should expose telemetry channels");
    check(car.soc_domains.size() >= 14, "automotive profile should expose SoC domains");
    check(car.networks.size() >= 6, "automotive profile should expose networks");
    check(car.workloads.size() >= 2, "automotive profile should expose compatible workloads");

    assert_domain_graph_is_valid(soc);
    assert_domain_graph_is_valid(car);
    assert_domain_telemetry_is_materialized(soc);
    assert_domain_telemetry_is_materialized(car);
    assert_workloads_are_covered(soc);
    assert_workloads_are_covered(car);

    const auto reset = hil::domain_map(soc.soc_domains).at("reset");
    auto health = [&](const hil::TelemetryFrame& frame) {
        return hil::evaluate_domain_health({reset}, frame).at(0);
    };
    auto result = health({});
    check(result.domain == "reset" && result.severity == hil::Severity::Warning &&
          result.failed_checks == std::vector<std::string>{"reset-tree-walk: missing counter coverage",
              "warm-reset-retention: missing counter coverage"}, "missing evidence must flag both reset checks");
    hil::TelemetryFrame frame{{"reset_release_skew_ns", 20}, {"retention_restore_failures", 0},
                              {"unexpected_reset_count", 0}, {"reset_assertion_us", 10}};
    result = health(frame);
    check(result.severity == hil::Severity::Nominal && result.failed_checks.empty() &&
          result.observations.empty(), "nominal reset evidence");
    frame["reset_release_skew_ns"] = 100;
    check(health(frame).severity == hil::Severity::Warning, "critical maximum is inclusive");
    frame["reset_release_skew_ns"] = 101;
    frame.erase("retention_restore_failures");
    result = health(frame);
    check(result.severity == hil::Severity::Critical && result.failed_checks.size() == 1 &&
          result.observations.at(0).find("reset_release_skew_ns") != std::string::npos,
          "missing evidence cannot downgrade a critical counter");

    const auto workload = hil::build_workload("llm-training");
    const auto before = hil::sample_workload(workload, 8);
    const auto active = hil::sample_workload(workload, 20);
    const auto after = hil::sample_workload(workload, 78);
    check(before.domain_pressure.at("accelerator") == 0.96 &&
          active.domain_pressure.at("accelerator") == 1 && active.domain_pressure.at("fabric") == 1 &&
          active.phase_name == "all-reduce" && active.intensity == 1 &&
          after.domain_pressure.at("accelerator") == 0.96 && after.telemetry.empty(),
          "phase pressure must ramp, saturate and clear");
    const auto ramp = hil::sample_workload(workload, 18.25);
    check(std::abs(ramp.domain_pressure.at("coherency") - 0.781) < 1e-10, "quarter-second phase ramp");

    hil::VirtualNetwork network("clock-skew-test", hil::BusType::UdpTelemetry, 1000);
    network.configure_latency(100.0, 0.0);
    const hil::NetworkMessage message{hil::BusType::UdpTelemetry, "test", "producer", "consumer", 1, 128};
    network.publish(message);
    network.inject_fault(hil::FaultMode::ClockSkew);
    network.publish(message);
    const auto delivered = network.drain();
    check(delivered.size() == 2 && delivered[0].latency_us == 100 && delivered[1].latency_us == 400 &&
          delivered[1].topic == "test" && network.drain().empty(), "delivered message order and skew");
    for (auto fault : {hil::FaultMode::BusOff, hil::FaultMode::PacketLoss}) {
        network.inject_fault(fault);
        network.publish(message);
        check(network.drain().empty(), "dropped messages never arrive");
    }
    network.inject_fault(hil::FaultMode::None);
    network.publish(message);
    check(network.stats().transmitted == 5 && network.stats().dropped == 2 &&
          network.drain().size() == 1, "delivery recovers after clearing faults");

    try {
        hil::RuntimeOptions invalid_options;
        invalid_options.hz = 0.0;
        invalid_options.cycles = 1;
        hil::BenchRuntime invalid_runtime(hil::build_profile("soc-gpu"), invalid_options);
        (void)invalid_runtime.run();
        check(false, "invalid runtime frequency should throw");
    } catch (const std::invalid_argument&) {
    }

    try {
        hil::RuntimeOptions invalid_workload;
        invalid_workload.workload_key = "llm-training";
        hil::BenchRuntime invalid_runtime(hil::build_profile("automotive"), invalid_workload);
        (void)invalid_runtime.run();
        check(false, "profile-incompatible workload should throw");
    } catch (const std::invalid_argument&) {
    }

    if (failures > 0) {
        return 1;
    }

    hil::RuntimeOptions options;
    options.profile_key = "soc-gpu";
    options.cycles = 400;
    options.fast = true;
    options.stop_on_critical = false;
    options.cpu = hil::CpuConfig{1, 1, 2};
    options.workload_key = "llm-training";
    options.telemetry_dir = "logs/test";
    hil::BenchRuntime runtime(hil::build_profile("soc-gpu"), options);
    auto replay = [&]() {
        check(runtime.run() == 0, "replay must complete");
        std::ifstream trace("logs/test/soc-gpu_cpp_telemetry.csv");
        return std::string(std::istreambuf_iterator<char>(trace), {});
    };
    const auto baseline = replay();
    check(std::count(baseline.begin(), baseline.end(), '\n') == 401, "complete replay trace");
    check(baseline == replay(), "same-instance replay inherited CPU, network or fault state");
    return failures ? 1 : 0;
}
