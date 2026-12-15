#include "hil/domains.hpp"

#include <cmath>
#include <random>
#include <set>
#include <stdexcept>

namespace hil {
namespace {

double wave(double time_s, double period_s) {
    return 0.5 + 0.5 * std::sin(time_s * 2.0 * 3.14159265358979323846 / period_s);
}

double pulse(double time_s, double period_s, double width_s) {
    return std::fmod(time_s, period_s) < width_s ? 1.0 : 0.0;
}

Thresholds thresholds(
    double nominal_min,
    double nominal_max,
    std::optional<double> warning_min,
    std::optional<double> warning_max,
    std::optional<double> critical_min,
    std::optional<double> critical_max) {
    return Thresholds{nominal_min, nominal_max, warning_min, warning_max, critical_min, critical_max};
}

void add_domain_channel_and_signal(
    DomainProfile& profile,
    const DomainCounter& counter,
    std::set<std::string>& known_channels) {
    if (known_channels.find(counter.name) != known_channels.end()) {
        return;
    }

    std::optional<double> warning_max;
    std::optional<double> critical_max;
    std::optional<double> warning_min;
    std::optional<double> critical_min;
    if (counter.warning_min) {
        warning_min = counter.warning_min;
    }
    if (counter.warning_max && *counter.warning_max > counter.nominal_max) {
        warning_max = counter.warning_max;
    }
    if (counter.critical_min) {
        critical_min = counter.critical_min;
    }
    if (counter.critical_max && *counter.critical_max > counter.nominal_max) {
        critical_max = counter.critical_max;
    }

    profile.channels.push_back({
        counter.name,
        counter.units,
        thresholds(counter.nominal_min, counter.nominal_max, warning_min, warning_max, critical_min, critical_max),
    });

    const double nominal_span = std::max(0.0, counter.nominal_max - counter.nominal_min);
    const double center = counter.nominal_min + nominal_span * 0.45;
    const double amplitude = nominal_span > 0.0 ? nominal_span * 0.12 : 0.0;
    const double period = 7.0 + static_cast<double>((known_channels.size() % 11) * 3);

    profile.signals.push_back({
        counter.name,
        counter.units,
        [center, amplitude, period](Seconds t) {
            return std::max(0.0, center + amplitude * std::sin(t / period));
        },
        amplitude > 0.0 ? amplitude * 0.01 : 0.0,
    });

    known_channels.insert(counter.name);
}

void materialize_domain_telemetry(DomainProfile& profile) {
    std::set<std::string> known_channels;
    for (const auto& channel : profile.channels) {
        known_channels.insert(channel.name);
    }
    for (const auto& signal : profile.signals) {
        known_channels.insert(signal.channel);
    }
    for (const auto& domain : profile.soc_domains) {
        for (const auto& counter : domain.counters) {
            add_domain_channel_and_signal(profile, counter, known_channels);
        }
    }
}

void add_workload_channels(DomainProfile& profile) {
    std::set<std::string> known_channels;
    for (const auto& channel : profile.channels) {
        known_channels.insert(channel.name);
    }

    const std::vector<ChannelSpec> workload_channels = {
        {"workload_intensity", "ratio", thresholds(0, 0.92, {}, 0.98, {}, 1.0)},
        {"ai_tokens_per_s", "tokens/s", thresholds(0, 50000, {}, 65000, {}, 85000)},
        {"ai_batch_size", "count", thresholds(1, 128, {}, 192, {}, 256)},
        {"ai_p99_latency_ms", "ms", thresholds(0, 95, {}, 140, {}, 220)},
        {"customer_slo_violation_count", "count", thresholds(0, 0, {}, 1, {}, 5)},
    };

    for (const auto& channel : workload_channels) {
        if (known_channels.insert(channel.name).second) {
            profile.channels.push_back(channel);
        }
    }
}

void filter_workloads_for_profile(DomainProfile& profile) {
    std::vector<std::string> domain_names;
    std::vector<std::string> network_names;
    for (const auto& domain : profile.soc_domains) {
        domain_names.push_back(domain.name);
    }
    for (const auto& network : profile.networks) {
        network_names.push_back(network.name());
    }

    std::vector<CustomerWorkload> compatible;
    for (const auto& workload : profile.workloads) {
        const auto issues = validate_workload_coverage({workload}, domain_names, network_names);
        if (issues.empty()) {
            compatible.push_back(workload);
        }
    }
    profile.workloads = std::move(compatible);
}

}  // namespace

double SignalModel::read(Seconds time_s, std::uint64_t cycle) {
    static thread_local std::mt19937 rng(4242);
    return apply_fault(sample(time_s, rng), cycle);
}

double SignalModel::sample(Seconds time_s, std::mt19937& rng) const {
    std::uniform_real_distribution<double> noise(-noise_amplitude, noise_amplitude);

    double value = nominal(time_s) + noise(rng);
    if (fault == FaultMode::ClockSkew) value = nominal(time_s + 0.25) + noise(rng);
    return value;
}

double SignalModel::apply_fault(double value, std::uint64_t cycle) {
    switch (fault) {
        case FaultMode::Stuck:
            return last_value;
        case FaultMode::Spike:
            value *= 1.65;
            break;
        case FaultMode::Dropout:
            value = 0.0;
            break;
        case FaultMode::Drift:
            value += static_cast<double>(cycle) * 0.012;
            break;
        case FaultMode::MemoryPoison:
            value += (cycle % 8 == 0) ? 99.0 : 0.0;
            break;
        default:
            break;
    }

    last_value = value;
    return value;
}

DomainProfile build_soc_gpu_profile() {
    DomainProfile profile;
    profile.key = "soc-gpu";
    profile.name = "SoC/GPU System Software HIL";
    profile.description =
        "GPU firmware, power management, kernel driver, DMA/IOMMU, PCIe/NVLink, thermal, and frame pipeline validation.";
    profile.soc_domains = build_soc_validation_domains();
    profile.workloads = build_customer_workloads();

    profile.components = {
        {"gpu-gsp-firmware", "firmware scheduler and recovery controller", {"gsp_heartbeat_ms", "gpu_reset_count"}},
        {"linux-kernel-driver", "ioctl, DMA, memory fault, and interrupt surface", {"dma_faults", "interrupt_latency_us"}},
        {"power-management-ic", "rail sequencing and telemetry", {"vdd_gpu_v", "vdd_soc_v", "gpu_power_w"}},
        {"thermal-controller", "fan, throttle, and shutdown policy", {"gpu_core_temp_c", "hbm_temp_c", "fan_pwm_pct"}},
        {"render-workload-agent", "graphics and compute workload generator", {"frame_latency_ms", "sm_occupancy_pct"}},
        {"pcie-root-complex", "host interconnect fault model", {"pcie_correctable_errors", "pcie_replay_counter"}},
        {"nvlink-fabric", "multi-GPU fabric supervision", {"nvlink_crc_errors", "nvlink_util_pct"}},
    };

    profile.channels = {
        {"gpu_core_temp_c", "degC", thresholds(35, 82, {}, 88, {}, 96)},
        {"hbm_temp_c", "degC", thresholds(35, 88, {}, 94, {}, 102)},
        {"vdd_gpu_v", "V", thresholds(0.84, 0.98, 0.80, 1.03, 0.74, 1.08)},
        {"vdd_soc_v", "V", thresholds(0.92, 1.04, 0.88, 1.08, 0.82, 1.12)},
        {"gpu_power_w", "W", thresholds(60, 285, {}, 320, {}, 380)},
        {"sm_occupancy_pct", "%", thresholds(0, 98, {}, 99.5, {}, 100)},
        {"frame_latency_ms", "ms", thresholds(4, 18, {}, 25, {}, 40)},
        {"interrupt_latency_us", "us", thresholds(5, 120, {}, 250, {}, 500)},
        {"dma_faults", "count", thresholds(0, 0, {}, 2, {}, 8)},
        {"iommu_tlb_miss_pct", "%", thresholds(0, 4, {}, 8, {}, 14)},
        {"gsp_heartbeat_ms", "ms", thresholds(0, 60, {}, 95, {}, 150)},
        {"pcie_correctable_errors", "count", thresholds(0, 2, {}, 5, {}, 15)},
        {"pcie_replay_counter", "count", thresholds(0, 3, {}, 8, {}, 20)},
        {"nvlink_crc_errors", "count", thresholds(0, 2, {}, 5, {}, 12)},
        {"nvlink_util_pct", "%", thresholds(0, 92, {}, 98, {}, 100)},
        {"fan_pwm_pct", "%", thresholds(20, 92, 10, 98, 0, 100)},
        {"gpu_reset_count", "count", thresholds(0, 0, {}, 1, {}, 3)},
    };

    profile.signals = {
        {"gpu_core_temp_c", "degC", [](Seconds t) { return 48 + 34 * wave(t, 18) + 3 * std::sin(t / 2.5); }, 0.12},
        {"hbm_temp_c", "degC", [](Seconds t) { return 52 + 31 * wave(t + 2, 22); }, 0.18},
        {"vdd_gpu_v", "V", [](Seconds t) { return 0.91 + 0.045 * std::sin(t / 2) - 0.018 * wave(t, 18); }, 0.003},
        {"vdd_soc_v", "V", [](Seconds t) { return 0.98 + 0.026 * std::sin(t / 2.8); }, 0.003},
        {"gpu_power_w", "W", [](Seconds t) { return 110 + 190 * wave(t, 18) + 12 * std::sin(t / 1.4); }, 0.6},
        {"sm_occupancy_pct", "%", [](Seconds t) { return 44 + 51 * wave(t, 10); }, 0.3},
        {"frame_latency_ms", "ms", [](Seconds t) { return 7.5 + 10.0 * wave(t + 3, 12); }, 0.08},
        {"interrupt_latency_us", "us", [](Seconds t) { return 28 + 80 * pulse(t, 14, 0.35) + 6 * wave(t, 3); }, 0.4},
        {"dma_faults", "count", [](Seconds t) { return t > 1.0 && std::fmod(t, 41) < 0.1 ? 1.0 : 0.0; }, 0.0},
        {"iommu_tlb_miss_pct", "%", [](Seconds t) { return 1.2 + 3.2 * wave(t, 16); }, 0.05},
        {"gsp_heartbeat_ms", "ms", [](Seconds t) { return 22 + 24 * wave(t, 9); }, 0.2},
        {"pcie_correctable_errors", "count", [](Seconds t) { return t > 1.0 && std::fmod(t, 31) < 0.2 ? 2.0 : 0.0; }, 0.0},
        {"pcie_replay_counter", "count", [](Seconds t) { return t > 1.0 && std::fmod(t, 37) < 0.2 ? 3.0 : 0.0; }, 0.0},
        {"nvlink_crc_errors", "count", [](Seconds t) { return t > 1.0 && std::fmod(t, 43) < 0.2 ? 1.0 : 0.0; }, 0.0},
        {"nvlink_util_pct", "%", [](Seconds t) { return 28 + 65 * wave(t, 13); }, 0.25},
        {"fan_pwm_pct", "%", [](Seconds t) { return 42 + 45 * wave(t + 4, 18); }, 0.1},
        {"gpu_reset_count", "count", [](Seconds) { return 0.0; }, 0.0},
    };

    profile.networks = {
        VirtualNetwork("pcie-gen5-x16", BusType::Pcie, 63000),
        VirtualNetwork("nvlink-fabric", BusType::NvLink, 900000),
        VirtualNetwork("bench-udp-telemetry", BusType::UdpTelemetry, 1000),
        VirtualNetwork("board-i2c-telemetry", BusType::I2c, 1),
        VirtualNetwork("fault-gpio-harness", BusType::Gpio, 0.1),
    };
    profile.networks[0].configure_latency(1.4, 0.4);
    profile.networks[1].configure_latency(0.8, 0.2);
    profile.networks[2].configure_latency(80, 30);

    profile.watchdogs = {
        {"gsp-watchdog", "gsp_heartbeat_ms", 100, 0, false},
        {"kernel-isr-watchdog", "interrupt_latency_us", 300, 0, false},
        {"telemetry-uplink-watchdog", "frame_latency_ms", 50, 0, false},
    };

    profile.fault_schedule = {
        {120, "frame_latency_ms", FaultMode::Spike},
        {180, "vdd_gpu_v", FaultMode::Dropout},
        {220, "pcie-gen5-x16", FaultMode::PacketLoss},
        {260, "gsp_heartbeat_ms", FaultMode::ClockSkew},
        {320, "dma_faults", FaultMode::MemoryPoison},
        {380, "gpu_core_temp_c", FaultMode::Drift},
    };

    profile.safety_policy[Severity::Warning] = {
        {"capture-etw-ftrace-window", "linux-kernel-driver", 1},
        {"raise-fan-curve", "thermal-controller", 85},
        {"enable-extra-ecc-scrub", "gpu-gsp-firmware", 1},
    };
    profile.safety_policy[Severity::Critical] = {
        {"quiesce-dma-engines", "linux-kernel-driver", 1},
        {"assert-gpu-reset", "gpu-gsp-firmware", 1},
        {"disable-power-stage", "power-management-ic", 0},
        {"persist-crashdump", "bench-udp-telemetry", 1},
    };

    // Reuse the measured GSP channels without adding synthetic evidence.
    SoCDomain firmware;
    firmware.type = SoCDomainType::Firmware;
    firmware.name = "firmware";
    firmware.mission = "Monitor firmware progress and recovery after handoff.";
    firmware.owners = {"platform-firmware"};
    firmware.dependencies = {"reset", "ubox", "memory"};
    firmware.counters = {
        {"gsp_heartbeat_ms", "ms", 0, 60, {}, 95, {}, 150},
        {"gpu_reset_count", "count", 0, 0, {}, 1, {}, 3},
    };
    firmware.checks = {
        {"firmware-progress", "Check heartbeat and unexpected resets.",
         {"gsp_heartbeat_ms", "gpu_reset_count"}, {"heartbeat_timeout", "reset_loop"}, false},
    };
    profile.soc_domains.push_back(std::move(firmware));
    filter_workloads_for_profile(profile);
    materialize_domain_telemetry(profile);
    add_workload_channels(profile);
    return profile;
}

DomainProfile build_automotive_profile() {
    DomainProfile profile;
    profile.key = "automotive";
    profile.name = "Autonomous Vehicle and ECU HIL";
    profile.description =
        "ECU, ADAS compute, vehicle dynamics, powertrain, braking, CAN-FD, Automotive Ethernet, SOME/IP, and DDS validation.";
    profile.soc_domains = build_soc_validation_domains();
    profile.workloads = build_customer_workloads();

    profile.components = {
        {"adas-compute", "perception, planning, and system health", {"perception_latency_ms", "dds_drop_pct"}},
        {"vehicle-control-ecu", "torque, brake, and steering command supervision", {"torque_command_nm", "brake_pressure_bar"}},
        {"body-domain-controller", "low-voltage and GPIO state", {"battery_voltage_v", "fault_lamp_state"}},
        {"gateway-ecu", "CAN-FD to Ethernet routing", {"can_bus_load_pct", "someip_latency_us"}},
        {"drive-by-wire", "steer/brake/throttle plant", {"steering_angle_deg", "vehicle_speed_kph"}},
        {"gnss-imu", "localization sensor model", {"imu_yaw_rate_dps", "gnss_age_ms"}},
        {"safety-supervisor", "watchdogs and safe-state arbitration", {"safety_heartbeat_ms", "contactor_state"}},
    };

    profile.channels = {
        {"vehicle_speed_kph", "kph", thresholds(0, 135, {}, 155, {}, 180)},
        {"steering_angle_deg", "deg", thresholds(-35, 35, -55, 55, -75, 75)},
        {"brake_pressure_bar", "bar", thresholds(0, 60, {}, 90, {}, 120)},
        {"battery_voltage_v", "V", thresholds(12.2, 14.8, 11.7, 15.2, 10.8, 16.0)},
        {"imu_yaw_rate_dps", "deg/s", thresholds(-18, 18, -30, 30, -45, 45)},
        {"torque_command_nm", "Nm", thresholds(-90, 280, -140, 340, -200, 420)},
        {"can_bus_load_pct", "%", thresholds(0, 70, {}, 85, {}, 95)},
        {"someip_latency_us", "us", thresholds(50, 2200, {}, 4000, {}, 8000)},
        {"perception_latency_ms", "ms", thresholds(20, 95, {}, 130, {}, 180)},
        {"dds_drop_pct", "%", thresholds(0, 1.5, {}, 4, {}, 10)},
        {"gnss_age_ms", "ms", thresholds(0, 120, {}, 250, {}, 500)},
        {"safety_heartbeat_ms", "ms", thresholds(0, 40, {}, 75, {}, 120)},
        {"contactor_state", "bool", thresholds(0.5, 1.5, 0.5, {}, 0.5, {})},
        {"fault_lamp_state", "bool", thresholds(0, 0, {}, 1, {}, 1)},
    };

    profile.signals = {
        {"vehicle_speed_kph", "kph", [](Seconds t) { return std::max(0.0, 72 + 24 * std::sin(t / 8) - 15 * std::sin(t / 21)); }, 0.2},
        {"steering_angle_deg", "deg", [](Seconds t) { return 12 * std::sin(t / 3) + 3 * std::sin(t / 0.9); }, 0.08},
        {"brake_pressure_bar", "bar", [](Seconds t) { return std::max(0.0, 5 * std::sin(t / 5) + 35 * pulse(t, 19, 2.5)); }, 0.15},
        {"battery_voltage_v", "V", [](Seconds t) { return 13.6 - 0.36 * pulse(t, 17, 4) + 0.08 * std::sin(t / 6); }, 0.01},
        {"imu_yaw_rate_dps", "deg/s", [](Seconds t) { return 4.8 * std::sin(t / 2.6) + 1.4 * std::sin(t / 0.7); }, 0.05},
        {"torque_command_nm", "Nm", [](Seconds t) { return 115 + 82 * wave(t, 9) - 96 * pulse(t, 19, 2.5); }, 0.6},
        {"can_bus_load_pct", "%", [](Seconds t) { return 32 + 25 * wave(t + 3, 11) + 5 * std::sin(t / 2); }, 0.25},
        {"someip_latency_us", "us", [](Seconds t) { return 700 + 900 * wave(t, 13) + 650 * pulse(t, 31, 0.6); }, 4.0},
        {"perception_latency_ms", "ms", [](Seconds t) { return 42 + 48 * wave(t, 15) + 12 * pulse(t, 23, 1.4); }, 0.2},
        {"dds_drop_pct", "%", [](Seconds t) { return 0.4 + 0.7 * wave(t, 17); }, 0.02},
        {"gnss_age_ms", "ms", [](Seconds t) { return 65 + 45 * wave(t, 14); }, 0.4},
        {"safety_heartbeat_ms", "ms", [](Seconds t) { return 20 + 12 * wave(t, 6); }, 0.1},
        {"contactor_state", "bool", [](Seconds) { return 1.0; }, 0.0},
        {"fault_lamp_state", "bool", [](Seconds) { return 0.0; }, 0.0},
    };

    profile.networks = {
        VirtualNetwork("powertrain-canfd", BusType::CanFd, 5),
        VirtualNetwork("chassis-canfd", BusType::CanFd, 5),
        VirtualNetwork("avb-automotive-ethernet", BusType::AutomotiveEthernet, 1000),
        VirtualNetwork("service-someip", BusType::SomeIp, 1000),
        VirtualNetwork("perception-dds", BusType::Dds, 10000),
        VirtualNetwork("bench-udp-telemetry", BusType::UdpTelemetry, 1000),
    };
    profile.networks[0].configure_latency(350, 80);
    profile.networks[2].configure_latency(70, 20);
    profile.networks[4].configure_latency(120, 50);

    profile.watchdogs = {
        {"safety-heartbeat-watchdog", "safety_heartbeat_ms", 100, 0, false},
        {"gnss-age-watchdog", "gnss_age_ms", 300, 0, false},
        {"perception-deadline-watchdog", "perception_latency_ms", 150, 0, false},
    };

    profile.fault_schedule = {
        {110, "battery_voltage_v", FaultMode::Dropout},
        {170, "steering_angle_deg", FaultMode::Stuck},
        {230, "perception-dds", FaultMode::PacketLoss},
        {280, "service-someip", FaultMode::ClockSkew},
        {330, "can_bus_load_pct", FaultMode::Spike},
        {390, "safety_heartbeat_ms", FaultMode::ClockSkew},
    };

    profile.safety_policy[Severity::Warning] = {
        {"degrade-autonomy-mode", "adas-compute", 1},
        {"mark-network-trace", "gateway-ecu", 1},
        {"request-driver-takeover", "vehicle-control-ecu", 1},
    };
    profile.safety_policy[Severity::Critical] = {
        {"command-zero-torque", "vehicle-control-ecu", 0},
        {"open-safety-contactor", "safety-supervisor", 0},
        {"enable-fault-lamps", "body-domain-controller", 1},
        {"persist-diagnostic-snapshot", "bench-udp-telemetry", 1},
    };

    filter_workloads_for_profile(profile);
    materialize_domain_telemetry(profile);
    add_workload_channels(profile);
    return profile;
}

DomainProfile build_profile(const std::string& key) {
    if (key == "soc-gpu") {
        return build_soc_gpu_profile();
    }
    if (key == "automotive") {
        return build_automotive_profile();
    }
    throw std::invalid_argument("unknown profile: " + key);
}

std::vector<std::string> available_profiles() {
    return {"soc-gpu", "automotive"};
}

std::string to_string(Severity severity) {
    switch (severity) {
        case Severity::Nominal:
            return "NOMINAL";
        case Severity::Warning:
            return "WARNING";
        case Severity::Critical:
            return "CRITICAL";
    }
    return "UNKNOWN";
}

std::string to_string(FaultMode mode) {
    switch (mode) {
        case FaultMode::None:
            return "none";
        case FaultMode::Stuck:
            return "stuck";
        case FaultMode::Spike:
            return "spike";
        case FaultMode::Dropout:
            return "dropout";
        case FaultMode::Drift:
            return "drift";
        case FaultMode::PacketLoss:
            return "packet_loss";
        case FaultMode::BusOff:
            return "bus_off";
        case FaultMode::ClockSkew:
            return "clock_skew";
        case FaultMode::MemoryPoison:
            return "memory_poison";
    }
    return "unknown";
}

FaultMode parse_fault_mode(const std::string& value) {
    if (value == "stuck") return FaultMode::Stuck;
    if (value == "spike") return FaultMode::Spike;
    if (value == "dropout") return FaultMode::Dropout;
    if (value == "drift") return FaultMode::Drift;
    if (value == "packet_loss") return FaultMode::PacketLoss;
    if (value == "bus_off") return FaultMode::BusOff;
    if (value == "clock_skew") return FaultMode::ClockSkew;
    if (value == "memory_poison") return FaultMode::MemoryPoison;
    return FaultMode::None;
}

}  // namespace hil
