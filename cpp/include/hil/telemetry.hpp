#pragma once

#include <fstream>
#include <string>
#include <vector>

#include "hil/network.hpp"
#include "hil/types.hpp"

namespace hil {

struct BenchRecord {
    std::uint64_t cycle = 0;
    Seconds time_s = 0.0;
    Severity severity = Severity::Nominal;
    TelemetryFrame frame;
    std::vector<ChannelStatus> statuses;
    std::vector<NetworkStats> network_stats;
    std::vector<SafetyAction> actions;
};

class CsvTelemetrySink {
public:
    CsvTelemetrySink(std::string path, std::vector<std::string> channels);
    void write(const BenchRecord& record);
    void write_row(std::uint64_t cycle, Seconds time_s, Severity severity,
                   const std::vector<const double*>& values,
                   const std::vector<SafetyAction>& actions,
                   const std::vector<NetworkStats>& stats);
    void finish();
    std::string path() const;

private:
    std::string path_;
    std::vector<std::string> channels_;
    std::ofstream out_;
    std::string row_;
};

}  // namespace hil
