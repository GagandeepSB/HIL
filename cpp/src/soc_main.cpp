#include "hil/soc/system.hpp"
#include "hil/workload.hpp"
#include <charconv>
#include <fstream>
#include <iostream>
#include <string_view>

using namespace hil::soc;
static unsigned number(std::string_view arg, unsigned limit) {
    unsigned n{};
    auto end = arg.data() + arg.size();
    auto parsed = std::from_chars(arg.data(), end, n);
    if (parsed.ec != std::errc{} || parsed.ptr != end || !n || n > limit)
        throw std::invalid_argument("invalid positive number");
    return n;
}

int main(int argc, char** argv) try {
    if (argc < 4 || argc > 5)
        throw std::invalid_argument("usage: hil-soc CORES DURATION_MS OUTPUT.csv [down]");
    Config cfg;
    cfg.cores = number(argv[1], 256);
    Tick end = Tick(number(argv[2], 120000)) * 1000000;
    if (argc == 5) {
        if (std::string_view(argv[4]) != "down") throw std::invalid_argument("unknown scenario");
        cfg.down_until = end;
    }
    System sim(cfg);
    auto workload = hil::build_workload("llm-inference");
    Tick offered = 0, completed = 0, rejected = 0;
    std::vector<Tick> latency;
    std::ofstream output;
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output.open(argv[3]);
    output << "id,issued_ns,finished_ns,status\n";
    Tick next = 0;
    for (Tick ms = 0; ms < end; ms += 1000000) {
        auto sample = hil::sample_workload(workload, ms / 1e9);
        Tick step = static_cast<Tick>(40000 / std::clamp(sample.intensity, 0.01, 2.0));
        while (next < ms + 1000000) {
            sim.send({offered, next, offered % 96, unsigned(offered % cfg.cores), offered % 7 == 0});
            ++offered;
            next += step;
        }
        sim.advance(ms + 1000000);
        for (const auto& result : sim.drain()) {
            auto req = result.request;
            if (result.status == Status::completed) {
                ++completed;
                latency.push_back(result.finished - req.issued);
            } else ++rejected;
            output << req.id << ',' << req.issued << ',' << result.finished << ','
                   << (result.status == Status::completed ? "completed" :
                       result.status == Status::full ? "full" :
                       result.status == Status::uncorrectable ? "uncorrectable" :
                       result.status == Status::poisoned ? "poisoned" : "lost") << '\n';
        }
    }
    output.close();
    std::sort(latency.begin(), latency.end());
    std::cout << "{\"offered\":" << offered << ",\"completed\":" << completed
              << ",\"failed\":" << rejected << ",\"pending\":" << offered-completed-rejected
              << ",\"p99_ns\":" << (completed ? std::to_string(latency[completed-1-completed/100]) : "null")
              << "}\n";
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
