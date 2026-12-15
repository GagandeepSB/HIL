#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace hil::rv32 {

using Word = std::uint32_t;

// Architectural effects of a single step. Traps commit no side effects.
struct Commit {
    Word pc = 0, instruction = 0, next_pc = 0;
    unsigned rd = 0;
    Word result = 0;
    char memory = '-';
    Word address = 0, data = 0;
    unsigned bytes = 0;
    const char* trap = nullptr;
    bool branch = false, taken = false;
};

class Core {
public:
    explicit Core(std::vector<Word> program);
    Commit step();
    void reset();
    Word reg(unsigned index) const { return registers_.at(index); }
private:
    std::vector<Word> program_;
    Word pc_ = 0;
    std::array<Word, 32> registers_{};
    std::array<std::uint8_t, 4096> ram_{};
};

// An observer only. Latency estimates never change architectural results.
enum class Pipeline { Serial, Forwarding, Interlocked };

class Timing {
public:
    explicit Timing(unsigned miss_penalty = 20, Pipeline pipeline = Pipeline::Serial)
        : penalty_(miss_penalty), pipeline_(pipeline) {}
    void observe(const Commit& event);
    std::uint64_t cycles = 0, retired = 0, misses = 0, mispredictions = 0;
    std::uint64_t data_stalls = 0, redirect_stalls = 0;
private:
    void issue(const Commit& event);
    unsigned penalty_;
    Pipeline pipeline_;
    std::array<std::uint64_t, 32> ready_{};
    std::uint64_t next_issue_ = 0;
    unsigned pending_redirect_ = 0;
    std::array<Word, 16> tags_{};
    std::array<bool, 16> predictor_{};
};

}  // namespace hil::rv32
