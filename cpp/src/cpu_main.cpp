#include "hil/rv32.hpp"

#include <charconv>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
unsigned number(const std::string& text, int base = 10) {
    unsigned value = 0;
    auto end = text.data() + text.size();
    auto parsed = std::from_chars(text.data(), end, value, base);
    if (parsed.ec != std::errc{} || parsed.ptr != end) throw std::invalid_argument("bad number: " + text);
    return value;
}

std::string row(const hil::rv32::Commit& e) {
    std::ostringstream out;
    out << e.pc << ',' << e.instruction << ',' << e.next_pc << ',' << e.rd << ',' << e.result
        << ',' << e.memory << ',' << e.address << ',' << e.bytes << ',' << e.data
        << ',' << (e.trap ? e.trap : "-");
    return out.str();
}
}  // namespace

int main(int argc, char** argv) try {
    if (argc < 2 || std::string(argv[1]) == "--help") {
        std::cout << "hil-cpu PROGRAM.hex [--check DUT.csv] [--limit N] [--miss-penalty N] [--pipeline forwarding|interlocked]\n";
        return argc < 2 ? 1 : 0;
    }
    unsigned limit = 100000, penalty = 20;
    auto pipeline = hil::rv32::Pipeline::Serial;
    std::ifstream dut;
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (++i == argc) throw std::invalid_argument("missing value for " + arg);
        if (arg == "--limit") limit = number(argv[i]);
        else if (arg == "--miss-penalty") penalty = number(argv[i]);
        else if (arg == "--pipeline") {
            const std::string mode = argv[i];
            if (mode == "forwarding") pipeline = hil::rv32::Pipeline::Forwarding;
            else if (mode == "interlocked") pipeline = hil::rv32::Pipeline::Interlocked;
            else throw std::invalid_argument("unknown pipeline mode");
        } else if (arg == "--check") {
            dut.open(argv[i]);
            if (!dut) throw std::runtime_error("cannot open DUT trace");
        } else throw std::invalid_argument("unknown option: " + arg);
    }
    std::ifstream file(argv[1]);
    std::vector<hil::rv32::Word> program;
    std::string token;
    while (file >> token) {
        if (token.size() != 8) throw std::invalid_argument("expected eight hex digits per instruction");
        program.push_back(number(token, 16));
    }
    if (!file.eof() || program.empty() || !limit) throw std::invalid_argument("invalid program or limit");
    hil::rv32::Core core(std::move(program));
    hil::rv32::Timing timing(penalty, pipeline);
    auto emit = [&](const std::string& expected) {
        std::cout << expected << '\n';
        if (!dut.is_open()) return true;
        std::string actual;
        if (!std::getline(dut, actual)) actual = "<missing>";
        if (!actual.empty() && actual.back() == '\r') actual.pop_back();
        if (actual == expected) return true;
        std::cerr << "mismatch after " << timing.retired << " retired instructions\nexpected "
                  << expected << "\nobserved " << actual << '\n';
        return false;
    };
    if (!emit("pc,instruction,next_pc,rd,result,memory,address,bytes,data,trap")) return 2;
    for (unsigned i = 0; i < limit; ++i) {
        const auto e = core.step();
        if (!emit(row(e))) return 2;
        timing.observe(e);
        if (e.trap) {
            if (dut.is_open() && (dut.peek() != EOF || dut.bad())) {
                std::cerr << "unexpected trailing DUT data or read error\n";
                return 2;
            }
            std::cout.flush();
            if (!std::cout) throw std::runtime_error("trace write failed");
            std::cerr << "retired=" << timing.retired << " cycles=" << timing.cycles
                      << " misses=" << timing.misses << " mispredictions=" << timing.mispredictions
                      << " trap=" << e.trap << '\n';
            if (pipeline != hil::rv32::Pipeline::Serial) {
                std::cerr << "data_stalls=" << timing.data_stalls
                          << " redirect_stalls=" << timing.redirect_stalls << '\n';
            }
            return std::string(e.trap) == "breakpoint" ? 0 : 2;
        }
    }
    std::cerr << "step limit reached\n";
    return 2;
} catch (const std::exception& error) {
    std::cerr << "error: " << error.what() << '\n';
    return 1;
}
