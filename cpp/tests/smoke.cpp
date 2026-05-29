#include "hil/domains.hpp"
#include "hil/runtime.hpp"

#include <cassert>
#include <set>
#include <string>

namespace {

void assert_domain_graph_is_valid(const hil::DomainProfile& profile) {
    std::set<std::string> domain_names;
    for (const auto& domain : profile.soc_domains) {
        const bool inserted = domain_names.insert(domain.name).second;
        assert(inserted);
        assert(!domain.mission.empty());
        assert(!domain.checks.empty());
        assert(!domain.counters.empty());
    }

    for (const auto& domain : profile.soc_domains) {
        for (const auto& dependency : domain.dependencies) {
            assert(domain_names.find(dependency) != domain_names.end());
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
            assert(channels.find(counter.name) != channels.end());
            assert(signals.find(counter.name) != signals.end());
        }
        for (const auto& check : domain.checks) {
            for (const auto& counter : check.required_counters) {
                assert(channels.find(counter) != channels.end());
                assert(signals.find(counter) != signals.end());
            }
        }
    }
}

}  // namespace

int main() {
    auto soc = hil::build_soc_gpu_profile();
    auto car = hil::build_automotive_profile();

    assert(soc.channels.size() >= 15);
    assert(soc.soc_domains.size() >= 14);
    assert(soc.networks.size() >= 5);
    assert(soc.workloads.size() >= 6);
    assert(car.channels.size() >= 14);
    assert(car.soc_domains.size() >= 14);
    assert(car.networks.size() >= 6);
    assert(car.workloads.size() >= 6);

    assert_domain_graph_is_valid(soc);
    assert_domain_graph_is_valid(car);
    assert_domain_telemetry_is_materialized(soc);
    assert_domain_telemetry_is_materialized(car);

    const auto domain_health = hil::evaluate_domain_health(soc.soc_domains, {});
    assert(domain_health.size() == soc.soc_domains.size());

    const auto workload = hil::build_workload("llm-training");
    const auto sample = hil::sample_workload(workload, 20.0);
    assert(sample.intensity > 0.0);
    assert(sample.domain_pressure.find("accelerator") != sample.domain_pressure.end());

    hil::RuntimeOptions options;
    options.profile_key = "soc-gpu";
    options.cycles = 5;
    options.hz = 1000;
    options.telemetry_dir = "logs/test";
    hil::BenchRuntime runtime(hil::build_profile("soc-gpu"), options);
    return runtime.run();
}
