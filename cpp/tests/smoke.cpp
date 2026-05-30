#include "hil/domains.hpp"
#include "hil/network.hpp"
#include "hil/report.hpp"
#include "hil/runtime.hpp"

#include <iostream>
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

    const auto issues = hil::validate_workload_coverage(profile.workloads, domain_names, network_names);
    for (const auto& issue : issues) {
        check(
            false,
            "workload coverage issue workload=" + issue.workload_key +
                " kind=" + issue.missing_kind +
                " name=" + issue.missing_name);
    }
}

}  // namespace

int main() {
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

    const auto domain_health = hil::evaluate_domain_health(soc.soc_domains, {});
    check(domain_health.size() == soc.soc_domains.size(), "domain health result count should match domains");
    const auto report = hil::render_readiness_report_json(soc);
    check(report.find("\"profile\": \"soc-gpu\"") != std::string::npos, "readiness report should include profile key");
    check(report.find("\"domains\"") != std::string::npos, "readiness report should include domains");
    check(report.find("\"workloads\"") != std::string::npos, "readiness report should include workloads");

    const auto workload = hil::build_workload("llm-training");
    const auto sample = hil::sample_workload(workload, 20.0);
    check(sample.intensity > 0.0, "sampled workload should have active intensity");
    check(
        sample.domain_pressure.find("accelerator") != sample.domain_pressure.end(),
        "llm-training should pressure accelerator domain");

    hil::VirtualNetwork network("clock-skew-test", hil::BusType::UdpTelemetry, 1000);
    network.configure_latency(100.0, 0.0);
    network.inject_fault(hil::FaultMode::ClockSkew);
    network.publish({hil::BusType::UdpTelemetry, "test", "producer", "consumer", 1, 128, 1.0, 0.0, false});
    check(network.stats().avg_latency_us >= 30.0, "clock-skew network fault should affect latency stats");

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
    options.cycles = 5;
    options.hz = 1000;
    options.telemetry_dir = "logs/test";
    hil::BenchRuntime runtime(hil::build_profile("soc-gpu"), options);
    return runtime.run();
}
