#include "hil/workload.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

namespace hil {
namespace {

double wave(Seconds time_s, double period_s) {
    return 0.5 + 0.5 * std::sin(time_s * 2.0 * 3.14159265358979323846 / period_s);
}

double active_phase_weight(const WorkloadPhase& phase, Seconds time_s) {
    if (time_s < phase.start_s || time_s > phase.start_s + phase.duration_s) {
        return 0.0;
    }
    const double local = time_s - phase.start_s;
    const double ramp = std::min({1.0, local / 1.0, (phase.duration_s - local) / 1.0});
    return std::max(0.0, ramp) * phase.intensity;
}

WorkloadPhase phase(
    std::string name,
    double start_s,
    double duration_s,
    double intensity,
    std::map<std::string, double> domain_pressure,
    std::map<std::string, double> telemetry_overrides) {
    return {
        std::move(name),
        start_s,
        duration_s,
        intensity,
        std::move(domain_pressure),
        std::move(telemetry_overrides),
    };
}

CustomerWorkload workload(
    std::string key,
    std::string name,
    WorkloadType type,
    std::string story,
    std::vector<std::string> domains,
    std::vector<std::string> networks,
    std::vector<std::string> success,
    std::map<std::string, double> pressure,
    std::vector<WorkloadPhase> phases) {
    return {
        std::move(key),
        std::move(name),
        type,
        std::move(story),
        std::move(domains),
        std::move(networks),
        std::move(success),
        std::move(phases),
        std::move(pressure),
    };
}

}  // namespace

std::vector<CustomerWorkload> build_customer_workloads() {
    return {
        workload(
            "llm-training",
            "Large Language Model Training",
            WorkloadType::AiTraining,
            "Data-center customer running transformer training with tensor parallelism, all-reduce, checkpointing, and sustained HBM pressure.",
            {"accelerator", "memory", "fabric", "coherency", "hsio", "ras", "pnp", "telemetry"},
            {"nvlink-fabric", "pcie-gen5-x16", "bench-udp-telemetry"},
            {
                "No uncorrectable ECC during sustained tensor-core saturation.",
                "NVLink utilization remains high without CRC storms.",
                "Checkpoint I/O does not starve training collectives.",
                "Perf-per-watt stays within customer regression budget.",
            },
            {
                {"accelerator", 0.96},
                {"memory", 0.92},
                {"fabric", 0.88},
                {"coherency", 0.62},
                {"hsio", 0.74},
                {"ras", 0.55},
                {"pnp", 0.90},
            },
            {
                phase("dataset-prefetch", 0, 12, 0.55, {{"hsio", 0.65}, {"memory", 0.55}}, {{"pcie_replay_counter", 1}, {"memory_bw_gbps", 780}}),
                phase("forward-backward", 8, 70, 1.0, {{"accelerator", 1.0}, {"memory", 0.95}, {"fabric", 0.86}}, {{"engine_busy_pct", 97}, {"memory_bw_gbps", 1450}, {"nvlink_util_pct", 91}}),
                phase("all-reduce", 18, 60, 0.92, {{"fabric", 1.0}, {"hsio", 0.82}, {"coherency", 0.70}}, {{"nvlink_util_pct", 96}, {"noc_latency_ns", 145}, {"qos_starvation_events", 0}}),
                phase("checkpoint", 48, 16, 0.75, {{"hsio", 0.96}, {"memory", 0.72}, {"telemetry", 0.80}}, {{"pcie_replay_counter", 4}, {"telemetry_drop_pct", 0.08}}),
            }),
        workload(
            "llm-inference",
            "Low-Latency LLM Inference",
            WorkloadType::AiInference,
            "Enterprise inference serving with prefill bursts, decode tail latency, KV-cache pressure, and strict service-level objectives.",
            {"accelerator", "memory", "fabric", "power-management", "pnp", "telemetry"},
            {"pcie-gen5-x16", "bench-udp-telemetry"},
            {
                "P99 token latency remains below SLO under burst traffic.",
                "KV-cache traffic does not trigger memory QoS starvation.",
                "DVFS response does not introduce decode jitter.",
            },
            {
                {"accelerator", 0.72},
                {"memory", 0.68},
                {"fabric", 0.55},
                {"power-management", 0.48},
                {"pnp", 0.66},
            },
            {
                phase("prefill-burst", 2, 10, 1.0, {{"accelerator", 0.92}, {"memory", 0.86}}, {{"frame_latency_ms", 18}, {"wake_latency_us", 650}}),
                phase("decode-stream", 8, 70, 0.68, {{"accelerator", 0.70}, {"memory", 0.72}, {"pnp", 0.68}}, {{"scheduler_deadline_miss_pct", 1.4}, {"memory_bw_gbps", 980}}),
                phase("tenant-spike", 34, 12, 0.86, {{"concurrency", 0.80}, {"fabric", 0.75}}, {{"active_domain_count", 13}, {"interrupt_storm_rate", 24000}}),
            }),
        workload(
            "multimodal-rag",
            "Multimodal RAG Inference",
            WorkloadType::AiMultimodal,
            "Customer pipeline combining vision encoder, text model, retrieval, storage/network ingestion, and safety telemetry.",
            {"accelerator", "memory", "hsio", "fabric", "concurrency", "telemetry"},
            {"pcie-gen5-x16", "bench-udp-telemetry"},
            {
                "Embedding retrieval traffic does not disturb inference latency.",
                "Vision encoder and text decoder can share memory bandwidth safely.",
                "Trace evidence remains intact during multi-stage pipeline bursts.",
            },
            {
                {"accelerator", 0.82},
                {"memory", 0.78},
                {"hsio", 0.62},
                {"fabric", 0.68},
                {"concurrency", 0.73},
                {"telemetry", 0.60},
            },
            {
                phase("image-encoder", 0, 20, 0.80, {{"accelerator", 0.78}, {"memory", 0.68}}, {{"engine_busy_pct", 82}, {"memory_bw_gbps", 1050}}),
                phase("retrieval-io", 10, 28, 0.78, {{"hsio", 0.86}, {"memory", 0.60}}, {{"pcie_correctable_errors", 2}, {"telemetry_drop_pct", 0.18}}),
                phase("text-decode", 24, 48, 0.72, {{"accelerator", 0.76}, {"fabric", 0.70}}, {{"scheduler_deadline_miss_pct", 1.8}}),
            }),
        workload(
            "autonomous-perception",
            "Autonomous Driving Perception Stack",
            WorkloadType::AutonomousDriving,
            "Vehicle customer running camera, radar, lidar, perception DNN, localization, planning, and logging in one timing-critical loop.",
            {"accelerator", "memory", "concurrency", "hsio", "fabric", "ras", "telemetry", "pnp"},
            {"perception-dds", "avb-automotive-ethernet", "powertrain-canfd", "chassis-canfd", "bench-udp-telemetry"},
            {
                "Perception latency meets frame deadline while logging is active.",
                "DDS drops remain below safety budget.",
                "CAN-FD control traffic is not starved by sensor ingress.",
                "Safety heartbeat remains bounded during accelerator resets.",
            },
            {
                {"accelerator", 0.84},
                {"memory", 0.76},
                {"concurrency", 0.88},
                {"hsio", 0.80},
                {"fabric", 0.78},
                {"ras", 0.50},
                {"telemetry", 0.76},
            },
            {
                phase("sensor-ingress", 0, 80, 0.86, {{"hsio", 0.92}, {"memory", 0.68}}, {{"can_bus_load_pct", 68}, {"dds_drop_pct", 1.2}}),
                phase("perception-fusion", 3, 76, 0.94, {{"accelerator", 0.90}, {"concurrency", 0.86}}, {{"perception_latency_ms", 92}, {"active_domain_count", 14}}),
                phase("planning-control", 8, 70, 0.62, {{"coherency", 0.48}, {"fabric", 0.55}}, {{"safety_heartbeat_ms", 36}, {"someip_latency_us", 2100}}),
                phase("blackbox-logging", 15, 65, 0.78, {{"telemetry", 0.92}, {"hsio", 0.80}}, {{"telemetry_drop_pct", 0.25}, {"trace_buffer_overrun_count", 0}}),
            }),
        workload(
            "robotics-edge-ai",
            "Robotics Edge AI Control Loop",
            WorkloadType::Robotics,
            "Edge robotics workload with vision, servo control, SLAM, safety stops, and intermittent network uplinks.",
            {"accelerator", "memory", "concurrency", "power-management", "telemetry", "hsio"},
            {"perception-dds", "bench-udp-telemetry", "chassis-canfd"},
            {
                "Control loop remains stable across DVFS transitions.",
                "Wake latency and thermal throttle stay inside robotics safety budget.",
                "Network uplink does not cause actuator deadline misses.",
            },
            {
                {"accelerator", 0.65},
                {"memory", 0.55},
                {"concurrency", 0.72},
                {"power-management", 0.74},
                {"telemetry", 0.52},
            },
            {
                phase("slam-update", 0, 50, 0.74, {{"accelerator", 0.74}, {"memory", 0.58}}, {{"perception_latency_ms", 78}}),
                phase("servo-loop", 0, 80, 0.82, {{"concurrency", 0.80}, {"power-management", 0.62}}, {{"scheduler_deadline_miss_pct", 1.2}, {"wake_latency_us", 480}}),
                phase("uplink", 30, 18, 0.70, {{"hsio", 0.76}, {"telemetry", 0.72}}, {{"telemetry_drop_pct", 0.18}}),
            }),
        workload(
            "graphics-ai-upscale",
            "Graphics plus AI Upscaling",
            WorkloadType::GraphicsAi,
            "Consumer and workstation workload combining rendering, AI frame generation/upscaling, display, media, and driver scheduling.",
            {"accelerator", "memory", "concurrency", "coherency", "pnp", "telemetry"},
            {"pcie-gen5-x16", "bench-udp-telemetry"},
            {
                "Frame-time spikes stay below customer-visible threshold.",
                "AI upscaler does not starve graphics queue.",
                "Thermal throttling remains graceful under sustained play.",
            },
            {
                {"accelerator", 0.86},
                {"memory", 0.70},
                {"concurrency", 0.76},
                {"coherency", 0.48},
                {"pnp", 0.82},
            },
            {
                phase("render-pass", 0, 80, 0.82, {{"accelerator", 0.82}, {"memory", 0.62}}, {{"frame_latency_ms", 15}, {"engine_busy_pct", 88}}),
                phase("ai-upscale", 5, 75, 0.78, {{"accelerator", 0.86}, {"coherency", 0.55}}, {{"preemption_latency_us", 620}}),
                phase("shader-compile-stutter", 38, 5, 0.90, {{"concurrency", 0.88}, {"hsio", 0.45}}, {{"frame_latency_ms", 24}, {"scheduler_deadline_miss_pct", 3.8}}),
            }),
        workload(
            "multi-tenant-ai",
            "Multi-Tenant Cloud AI Consolidation",
            WorkloadType::DataCenterTenant,
            "Cloud customer consolidating training, inference, telemetry, and storage tenants on shared GPU/SoC resources.",
            {"accelerator", "memory", "fabric", "coherency", "concurrency", "hsio", "ras", "security", "telemetry"},
            {"nvlink-fabric", "pcie-gen5-x16", "bench-udp-telemetry"},
            {
                "Tenant isolation prevents QoS starvation.",
                "RAS and security events are contained per tenant.",
                "Telemetry remains usable during oversubscription.",
            },
            {
                {"accelerator", 0.90},
                {"memory", 0.86},
                {"fabric", 0.90},
                {"coherency", 0.72},
                {"concurrency", 0.94},
                {"hsio", 0.78},
                {"ras", 0.60},
                {"security", 0.42},
                {"telemetry", 0.88},
            },
            {
                phase("tenant-a-training", 0, 90, 0.90, {{"accelerator", 0.90}, {"memory", 0.86}}, {{"engine_busy_pct", 94}, {"memory_bw_gbps", 1320}}),
                phase("tenant-b-inference", 15, 70, 0.72, {{"concurrency", 0.82}, {"fabric", 0.70}}, {{"scheduler_deadline_miss_pct", 2.4}}),
                phase("tenant-c-checkpoint", 35, 25, 0.84, {{"hsio", 0.92}, {"telemetry", 0.84}}, {{"pcie_replay_counter", 5}, {"telemetry_drop_pct", 0.6}}),
                phase("isolation-probe", 55, 10, 0.50, {{"security", 0.58}, {"ras", 0.50}}, {{"firewall_violation_count", 0}, {"poison_containment_failures", 0}}),
            }),
    };
}

std::map<std::string, CustomerWorkload> workload_catalog() {
    std::map<std::string, CustomerWorkload> out;
    for (auto workload : build_customer_workloads()) {
        out.emplace(workload.key, std::move(workload));
    }
    return out;
}

std::vector<std::string> available_workloads() {
    std::vector<std::string> keys;
    for (const auto& item : workload_catalog()) {
        keys.push_back(item.first);
    }
    return keys;
}

CustomerWorkload build_workload(const std::string& key) {
    const auto catalog = workload_catalog();
    const auto found = catalog.find(key);
    if (found == catalog.end()) {
        throw std::invalid_argument("unknown workload: " + key);
    }
    return found->second;
}

WorkloadSample sample_workload(const CustomerWorkload& workload, Seconds time_s) {
    WorkloadSample sample;
    sample.workload_key = workload.key;
    sample.phase_name = "steady-state";
    sample.intensity = 0.0;
    sample.domain_pressure = workload.steady_state_pressure;

    for (const auto& pressure : workload.steady_state_pressure) {
        sample.intensity = std::max(sample.intensity, pressure.second);
    }

    for (const auto& phase : workload.phases) {
        const double weight = active_phase_weight(phase, time_s);
        if (weight <= 0.0) {
            continue;
        }
        sample.phase_name = phase.name;
        sample.intensity = std::max(sample.intensity, weight);
        for (const auto& pressure : phase.domain_pressure) {
            sample.domain_pressure[pressure.first] += pressure.second * weight;
        }
        for (const auto& override_value : phase.telemetry_overrides) {
            const double jitter = 0.05 * wave(time_s, 3.0 + static_cast<double>(override_value.first.size() % 7));
            sample.telemetry[override_value.first] = override_value.second * (1.0 + jitter);
        }
    }

    for (auto& pressure : sample.domain_pressure) {
        pressure.second = std::clamp(pressure.second, 0.0, 1.0);
    }

    return sample;
}

std::vector<WorkloadCoverageIssue> validate_workload_coverage(
    const std::vector<CustomerWorkload>& workloads,
    const std::vector<std::string>& domain_names,
    const std::vector<std::string>& network_names) {
    const std::set<std::string> domains(domain_names.begin(), domain_names.end());
    const std::set<std::string> networks(network_names.begin(), network_names.end());
    std::vector<WorkloadCoverageIssue> issues;

    for (const auto& workload : workloads) {
        for (const auto& domain : workload.required_domains) {
            if (domains.find(domain) == domains.end()) {
                issues.push_back({workload.key, "domain", domain});
            }
        }
        for (const auto& network : workload.network_dependencies) {
            if (networks.find(network) == networks.end()) {
                issues.push_back({workload.key, "network", network});
            }
        }
        for (const auto& pressure : workload.steady_state_pressure) {
            if (domains.find(pressure.first) == domains.end()) {
                issues.push_back({workload.key, "steady-domain", pressure.first});
            }
        }
        for (const auto& phase : workload.phases) {
            for (const auto& pressure : phase.domain_pressure) {
                if (domains.find(pressure.first) == domains.end()) {
                    issues.push_back({workload.key, "phase-domain", pressure.first});
                }
            }
        }
    }

    return issues;
}

std::string to_string(WorkloadType type) {
    switch (type) {
        case WorkloadType::AiTraining:
            return "AI Training";
        case WorkloadType::AiInference:
            return "AI Inference";
        case WorkloadType::AiMultimodal:
            return "Multimodal AI";
        case WorkloadType::AiRecommendation:
            return "Recommendation AI";
        case WorkloadType::AutonomousDriving:
            return "Autonomous Driving";
        case WorkloadType::Robotics:
            return "Robotics";
        case WorkloadType::GraphicsAi:
            return "Graphics AI";
        case WorkloadType::DataCenterTenant:
            return "Data Center Tenant";
        case WorkloadType::StorageNetwork:
            return "Storage/Network";
        case WorkloadType::MixedCustomer:
            return "Mixed Customer";
    }
    return "Unknown";
}

}  // namespace hil
