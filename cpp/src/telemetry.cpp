#include "hil/telemetry.hpp"

#include <filesystem>
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace hil {

CsvTelemetrySink::CsvTelemetrySink(std::string path, std::vector<std::string> channels)
    : path_(std::move(path)), channels_(std::move(channels)) {
    const auto parent = std::filesystem::path(path_).parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent);
    }
    out_.open(path_, std::ios::trunc);
    if (!out_) {
        throw std::runtime_error("failed to open telemetry sink: " + path_);
    }

    out_.exceptions(std::ios::badbit | std::ios::failbit);
    out_ << "cycle,time_s,severity";
    for (const auto& channel : channels_) {
        out_ << ',' << channel;
    }
    out_ << ",actions,network_summary\n";
}

void CsvTelemetrySink::write(const BenchRecord& record) {
    std::vector<const double*> values;
    for (const auto& name : channels_) {
        auto it = record.frame.find(name);
        values.push_back(it == record.frame.end() ? nullptr : &it->second);
    }
    write_row(record.cycle, record.time_s, record.severity, values, record.actions, record.network_stats);
}

void CsvTelemetrySink::write_row(std::uint64_t cycle, Seconds time_s, Severity severity,
                                 const std::vector<const double*>& values,
                                 const std::vector<SafetyAction>& actions,
                                 const std::vector<NetworkStats>& stats) {
    if (values.size() != channels_.size()) throw std::invalid_argument("CSV column count mismatch");
    auto number = [this](double value, int precision) {
        char buffer[336];  // includes room for DBL_MAX in fixed notation
        const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value,
                                          std::chars_format::fixed, precision);
        if (result.ec != std::errc{}) throw std::runtime_error("CSV number formatting failed");
        row_.append(buffer, result.ptr);
    };
    row_ = std::to_string(cycle);
    row_ += ',';
    number(time_s, 6);
    row_ += ',';
    row_ += to_string(severity);
    for (auto value : values) {
        row_ += ',';
        if (!value) continue;
        if (*value == 0 && !std::signbit(*value)) row_ += "0.000000";
        else number(*value, 6);
    }
    row_ += ',';
    for (std::size_t i = 0; i < actions.size(); ++i) {
        if (i) row_ += '|';
        row_ += actions[i].name;
        row_ += ':';
        row_ += actions[i].target;
    }
    row_ += ',';
    for (std::size_t i = 0; i < stats.size(); ++i) {
        if (i) row_ += '|';
        row_ += "tx=";
        row_ += std::to_string(stats[i].transmitted);
        row_ += "/drop=";
        row_ += std::to_string(stats[i].dropped);
        row_ += "/lat_us=";
        number(stats[i].avg_latency_us, 2);
        row_ += "/util=";
        number(stats[i].utilization_pct, 2);
    }
    row_ += '\n';
    out_.write(row_.data(), static_cast<std::streamsize>(row_.size()));
}

void CsvTelemetrySink::finish() {
    out_.close();
}

std::string CsvTelemetrySink::path() const {
    return path_;
}

}  // namespace hil
