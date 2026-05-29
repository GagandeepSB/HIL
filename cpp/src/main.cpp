#include "hil/runtime.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void usage() {
    std::cout << "hil-sim [soc-gpu|automotive] [--cycles N] [--hz N] [--workload KEY] [--list-workloads] [--no-stop]\n";
}

}  // namespace

int main(int argc, char** argv) {
    hil::RuntimeOptions options;

    if (argc > 1 && argv[1][0] != '-') {
        options.profile_key = argv[1];
    }

    for (int i = 1; i < argc; ++i) {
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
            options.cycles = static_cast<std::uint64_t>(std::strtoull(argv[++i], nullptr, 10));
        } else if (arg == "--hz" && i + 1 < argc) {
            options.hz = std::atof(argv[++i]);
        } else if (arg == "--workload" && i + 1 < argc) {
            options.workload_key = argv[++i];
        } else if (arg == "--no-stop") {
            options.stop_on_critical = false;
        }
    }

    try {
        hil::BenchRuntime runtime(hil::build_profile(options.profile_key), options);
        return runtime.run();
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << "\n";
        usage();
        return 1;
    }
}
