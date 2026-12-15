#include "hil/runtime.hpp"
#include "hil/report.hpp"

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void usage() {
    std::cout << "hil-sim [soc-gpu|automotive] [--cycles N] [--hz N] [--workload KEY] [--readiness-report] [--list-workloads] [--no-stop] [--no-faults] [--fast] [--no-csv] [--telemetry-dir DIR] [--fail-on-critical]\n"
              << "        [--cpu] [--cpu-cores N] [--cpu-width N] [--cpu-ghz GHz]\n";
}

std::uint64_t parse_cycles(const std::string& value) {
    std::size_t parsed = 0;
    const long long cycles = std::stoll(value, &parsed, 10);
    if (parsed != value.size() || cycles < 0) {
        throw std::invalid_argument("--cycles must be zero or greater");
    }
    return static_cast<std::uint64_t>(cycles);
}

double parse_frequency(const std::string& value) {
    std::size_t parsed = 0;
    const double hz = std::stod(value, &parsed);
    if (parsed != value.size()) {
        throw std::invalid_argument("--hz must be numeric");
    }
    return hz;
}

}  // namespace

int main(int argc, char** argv) try {
    hil::RuntimeOptions options;
    bool readiness_report = false;
    bool inject_faults = true;

    if (argc > 1 && argv[1][0] != '-') {
        options.profile_key = argv[1];
    }

    for (int i = (argc > 1 && argv[1][0] != '-') ? 2 : 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            usage();
            return 0;
        }
        if (arg == "--list-workloads") {
            for (const auto& key : hil::available_workloads()) {
                const auto workload = hil::build_workload(key);
                std::cout << key << " - " << workload.name << " (" << hil::to_string(workload.type) << ")\n";
            }
            return 0;
        }
        if (arg == "--cycles" && i + 1 < argc) {
            options.cycles = parse_cycles(argv[++i]);
        } else if (arg == "--hz" && i + 1 < argc) {
            options.hz = parse_frequency(argv[++i]);
        } else if (arg == "--workload" && i + 1 < argc) {
            options.workload_key = argv[++i];
        } else if (arg == "--readiness-report") {
            readiness_report = true;
        } else if (arg == "--no-stop") {
            options.stop_on_critical = false;
        } else if (arg == "--no-faults") {
            inject_faults = false;
        } else if (arg == "--fast") {
            options.fast = true;
        } else if (arg == "--no-csv") {
            options.write_csv = false;
        } else if (arg == "--telemetry-dir" && i + 1 < argc) {
            options.telemetry_dir = argv[++i];
        } else if (arg == "--fail-on-critical") {
            options.fail_on_critical = true;
        } else if (arg == "--cpu") {
            if (!options.cpu) options.cpu.emplace();
        } else if (arg == "--cpu-ghz" && i + 1 < argc) {
            if (!options.cpu) options.cpu.emplace();
            options.cpu->ghz = parse_frequency(argv[++i]);
        } else if ((arg == "--cpu-width" || arg == "--cpu-cores") && i + 1 < argc) {
            if (!options.cpu) options.cpu.emplace();
            const auto value = parse_cycles(argv[++i]);
            if (value > 256) throw std::invalid_argument(arg + " too large");
            (arg == "--cpu-width" ? options.cpu->width : options.cpu->cores) = static_cast<unsigned>(value);
        } else {
            throw std::invalid_argument("unknown or incomplete option: " + arg);
        }
    }

    auto profile = hil::build_profile(options.profile_key);
    if (!inject_faults) profile.fault_schedule.clear();
    if (readiness_report) {
        if (options.cpu) {
            (void)hil::CpuModel(*options.cpu);
            hil::add_cpu_domain(profile);
        }
        std::cout << hil::render_readiness_report_json(profile);
        return 0;
    }
    hil::BenchRuntime runtime(std::move(profile), options);
    return runtime.run();
} catch (const std::exception& error) {
    std::cerr << "error: " << error.what() << "\n";
    usage();
    return 1;
}
