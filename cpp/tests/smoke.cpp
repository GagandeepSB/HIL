#include "hil/domains.hpp"
#include "hil/runtime.hpp"

#include <cassert>

int main() {
    auto soc = hil::build_soc_gpu_profile();
    auto car = hil::build_automotive_profile();

    assert(soc.channels.size() >= 15);
    assert(soc.soc_domains.size() >= 14);
    assert(soc.networks.size() >= 5);
    assert(car.channels.size() >= 14);
    assert(car.soc_domains.size() >= 14);
    assert(car.networks.size() >= 6);

    const auto domain_health = hil::evaluate_domain_health(soc.soc_domains, {});
    assert(domain_health.size() == soc.soc_domains.size());

    hil::RuntimeOptions options;
    options.profile_key = "soc-gpu";
    options.cycles = 5;
    options.hz = 1000;
    options.telemetry_dir = "logs/test";
    hil::BenchRuntime runtime(hil::build_profile("soc-gpu"), options);
    return runtime.run();
}
