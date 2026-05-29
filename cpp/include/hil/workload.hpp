#pragma once

#include <map>
#include <string>
#include <vector>

#include "hil/types.hpp"

namespace hil {

enum class WorkloadType {
    AiTraining,
    AiInference,
    AiMultimodal,
    AiRecommendation,
    AutonomousDriving,
    Robotics,
    GraphicsAi,
    DataCenterTenant,
    StorageNetwork,
    MixedCustomer
};

struct WorkloadPhase {
    std::string name;
    double start_s = 0.0;
    double duration_s = 0.0;
    double intensity = 1.0;
    std::map<std::string, double> domain_pressure;
    std::map<std::string, double> telemetry_overrides;
};

struct CustomerWorkload {
    std::string key;
    std::string name;
    WorkloadType type = WorkloadType::MixedCustomer;
    std::string customer_story;
    std::vector<std::string> required_domains;
    std::vector<std::string> network_dependencies;
    std::vector<std::string> success_criteria;
    std::vector<WorkloadPhase> phases;
    std::map<std::string, double> steady_state_pressure;
};

struct WorkloadSample {
    std::string workload_key;
    std::string phase_name;
    double intensity = 0.0;
    std::map<std::string, double> domain_pressure;
    TelemetryFrame telemetry;
};

struct WorkloadCoverageIssue {
    std::string workload_key;
    std::string missing_kind;
    std::string missing_name;
};

std::string to_string(WorkloadType type);
std::vector<CustomerWorkload> build_customer_workloads();
std::map<std::string, CustomerWorkload> workload_catalog();
std::vector<std::string> available_workloads();
CustomerWorkload build_workload(const std::string& key);
WorkloadSample sample_workload(const CustomerWorkload& workload, Seconds time_s);
std::vector<WorkloadCoverageIssue> validate_workload_coverage(
    const std::vector<CustomerWorkload>& workloads,
    const std::vector<std::string>& domain_names,
    const std::vector<std::string>& network_names);

}  // namespace hil
