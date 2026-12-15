#include "hil/cpu.hpp"
#include "hil/rv32.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void expect(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void check_design(hil::CpuConfig config) {
    hil::CpuModel model(config);
    // Derive available work from an independent cycle budget, in instructions.
    // Zero contention costs 70 ps/instruction. Full contention costs 1.2 ns.
    const double compute = (1.0 / config.width + 0.06) / config.ghz;
    const double capacity = config.cores / (compute + 0.07);
    const double stressed = config.cores / (2 * compute + 1.2);
    const auto idle = model.step(0.001, 0, 0, 0, 0);
    expect(idle.utilization_pct == 0 && idle.backlog_ms == 0, "idle");
    const auto partial = model.step(0.001, capacity / 2, 0, 0, 0);
    expect(std::abs(partial.utilization_pct - 50) < 1e-8 && partial.backlog_ms == 0, "partial load");
    expect(std::abs(partial.ipc * config.ghz * config.cores - capacity) < 1e-8, "active IPC");
    // Hold the fabric idle while increasing the miss rate, then isolate fabric latency.
    const auto memory = model.step(0.001, 0, 1, 0, 0);
    const auto fabric = model.step(0.001, 0, 0, 1, 0);
    expect(std::abs(memory.ipc * config.ghz - 1 / (compute + 0.42)) < 1e-8 &&
           std::abs(fabric.ipc * config.ghz - 1 / (compute + 0.20)) < 1e-8,
           "asymmetric pressure");
    const auto busy = model.step(0.001, 3 * stressed, 1, 1, 50);
    expect(std::abs(busy.retired_gips - stressed) < 1e-8, "service rate");
    expect(std::abs(busy.backlog_ms - 2) < 1e-8 && busy.stall_pct > partial.stall_pct, "queue delay");
    const auto drain = model.step(0.004, 0, 0, 0, 0);
    expect(drain.backlog_ms == 0 && std::abs(4 * drain.retired_gips - 2 * stressed) < 1e-8,
           "work lost during recovery");
}
}  // namespace

int main() try {
    unsigned designs = 0;
    for (unsigned cores : {1, 2, 4, 16}) {
        for (unsigned width : {1, 2, 4, 16}) {
            for (double ghz : {0.1, 2.0, 2.4, 10.0}) {
                check_design({cores, width, ghz});
                ++designs;
            }
        }
    }
    expect(designs == 64, "incomplete matrix");
    hil::CpuModel cpu({});
    try {
        cpu.step(0.01, 1, std::numeric_limits<double>::quiet_NaN(), 0, 0);
        throw std::runtime_error("accepted NaN");
    } catch (const std::invalid_argument&) {}
    hil::rv32::Core core({0x00002103, 0x00100093, 0x00102023, 0x00002103});
    for (int i = 0; i < 4; ++i) core.step();
    expect(core.reg(2) == 1, "store/load");
    core.reset();
    const auto first = core.step();
    expect(!first.trap && first.pc == 0 && first.next_pc == 4 && first.instruction == 0x00002103 &&
           first.memory == 'R' && first.bytes == 4 && first.address == 0 && first.rd == 2 &&
           first.result == 0 && core.reg(1) == 0 && core.reg(2) == 0, "reset PC, registers and RAM");
    std::cout << "Validated " << designs << " CPU configurations across idle, partial load, overload and recovery\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
