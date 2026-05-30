#include "hil/report.hpp"

#include <sstream>

namespace hil {
namespace {

std::string json_escape(const std::string& value) {
    std::ostringstream out;
    for (const char c : value) {
        switch (c) {
            case '\\':
                out << "\\\\";
                break;
            case '"':
                out << "\\\"";
                break;
            case '\n':
                out << "\\n";
                break;
            case '\r':
                out << "\\r";
                break;
            case '\t':
                out << "\\t";
                break;
            default:
                out << c;
                break;
        }
    }
    return out.str();
}

void write_string_array(std::ostringstream& out, const std::vector<std::string>& values) {
    out << '[';
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i > 0) {
            out << ',';
        }
        out << '"' << json_escape(values[i]) << '"';
    }
    out << ']';
}

}  // namespace

std::string render_readiness_report_json(const DomainProfile& profile) {
    std::ostringstream out;
    out << "{\n";
    out << "  \"profile\": \"" << json_escape(profile.key) << "\",\n";
    out << "  \"name\": \"" << json_escape(profile.name) << "\",\n";
    out << "  \"summary\": {\n";
    out << "    \"components\": " << profile.components.size() << ",\n";
    out << "    \"soc_domains\": " << profile.soc_domains.size() << ",\n";
    out << "    \"channels\": " << profile.channels.size() << ",\n";
    out << "    \"networks\": " << profile.networks.size() << ",\n";
    out << "    \"workloads\": " << profile.workloads.size() << "\n";
    out << "  },\n";
    out << "  \"domains\": [\n";
    for (std::size_t i = 0; i < profile.soc_domains.size(); ++i) {
        const auto& domain = profile.soc_domains[i];
        if (i > 0) {
            out << ",\n";
        }
        out << "    {\n";
        out << "      \"name\": \"" << json_escape(domain.name) << "\",\n";
        out << "      \"type\": \"" << json_escape(to_string(domain.type)) << "\",\n";
        out << "      \"criticality\": \"" << json_escape(to_string(domain.bringup_criticality)) << "\",\n";
        out << "      \"dependencies\": ";
        write_string_array(out, domain.dependencies);
        out << ",\n";
        out << "      \"interfaces\": " << domain.interfaces.size() << ",\n";
        out << "      \"counters\": " << domain.counters.size() << ",\n";
        out << "      \"checks\": " << domain.checks.size() << "\n";
        out << "    }";
    }
    out << "\n  ],\n";
    out << "  \"workloads\": [\n";
    for (std::size_t i = 0; i < profile.workloads.size(); ++i) {
        const auto& workload = profile.workloads[i];
        if (i > 0) {
            out << ",\n";
        }
        out << "    {\n";
        out << "      \"key\": \"" << json_escape(workload.key) << "\",\n";
        out << "      \"name\": \"" << json_escape(workload.name) << "\",\n";
        out << "      \"type\": \"" << json_escape(to_string(workload.type)) << "\",\n";
        out << "      \"required_domains\": ";
        write_string_array(out, workload.required_domains);
        out << ",\n";
        out << "      \"network_dependencies\": ";
        write_string_array(out, workload.network_dependencies);
        out << ",\n";
        out << "      \"phases\": " << workload.phases.size() << "\n";
        out << "    }";
    }
    out << "\n  ]\n";
    out << "}\n";
    return out.str();
}

}  // namespace hil
