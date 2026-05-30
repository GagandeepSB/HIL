#include "hil/telemetry.hpp"

#include <filesystem>
#include <iomanip>
#include <sstream>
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

    out_ << "cycle,time_s,severity";
    for (const auto& channel : channels_) {
        out_ << ',' << channel;
    }
    out_ << ",actions,network_summary\n";
}

void CsvTelemetrySink::write(const BenchRecord& record) {
    out_ << record.cycle << ','
         << std::fixed << std::setprecision(6) << record.time_s << ','
         << to_string(record.severity);

    for (const auto& channel : channels_) {
        const auto it = record.frame.find(channel);
        if (it == record.frame.end()) {
            out_ << ',';
        } else {
            out_ << ',' << std::setprecision(6) << it->second;
        }
    }

    out_ << ',';
    for (std::size_t i = 0; i < record.actions.size(); ++i) {
        if (i > 0) out_ << '|';
        out_ << record.actions[i].name << ':' << record.actions[i].target;
    }

    out_ << ',';
    for (std::size_t i = 0; i < record.network_stats.size(); ++i) {
        if (i > 0) out_ << '|';
        out_ << "tx=" << record.network_stats[i].transmitted
             << "/drop=" << record.network_stats[i].dropped
             << "/lat_us=" << std::setprecision(2) << record.network_stats[i].avg_latency_us
             << "/util=" << record.network_stats[i].utilization_pct;
    }
    out_ << '\n';
}

std::string CsvTelemetrySink::path() const {
    return path_;
}

}  // namespace hil
