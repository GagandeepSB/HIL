#include "hil/soc_domain.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>

namespace hil {
namespace {

DomainCounter counter(
    std::string name,
    std::string units,
    double nominal_min,
    double nominal_max,
    double warning_max,
    double critical_max) {
    return {std::move(name), std::move(units), nominal_min, nominal_max, {}, warning_max, {}, critical_max};
}

DomainCounter floor_counter(
    std::string name,
    std::string units,
    double nominal_min,
    double nominal_max,
    double warning_min,
    double critical_min) {
    return {std::move(name), std::move(units), nominal_min, nominal_max, warning_min, {}, critical_min, {}};
}

DomainInterface iface(
    std::string name,
    std::string protocol,
    std::string peer,
    double bandwidth_gbps,
    double latency_ns) {
    return {std::move(name), std::move(protocol), std::move(peer), bandwidth_gbps, latency_ns};
}

ValidationCheck check(
    std::string name,
    std::string objective,
    std::vector<std::string> counters,
    std::vector<std::string> faults,
    bool pre_os_required = true) {
    return {std::move(name), std::move(objective), std::move(counters), std::move(faults), pre_os_required};
}

}  // namespace

std::vector<SoCDomain> build_soc_validation_domains() {
    return {
        {
            SoCDomainType::Reset,
            "reset",
            "Own reset tree topology, retention intent, warm/cold reset semantics, and reset release ordering.",
            {"platform-firmware", "silicon-validation", "board-control"},
            {},
            {
                iface("por-reset", "GPIO/reset-controller", "board-harness", 0.0, 1000),
                iface("warm-reset", "MMIO", "management-controller", 0.0, 200),
                iface("domain-reset-lines", "reset-tree", "all-domains", 0.0, 100),
            },
            {
                counter("reset_assertion_us", "us", 10, 5000, 8000, 15000),
                counter("reset_release_skew_ns", "ns", 0, 20, 50, 100),
                counter("unexpected_reset_count", "count", 0, 0, 1, 3),
                counter("retention_restore_failures", "count", 0, 0, 1, 2),
            },
            {
                check("reset-tree-walk", "Verify every reset island asserts and releases in dependency order.", {"reset_release_skew_ns"}, {"stuck_reset", "early_release"}),
                check("warm-reset-retention", "Verify retained state survives warm reset and volatile state is cleared.", {"retention_restore_failures"}, {"retention_corruption"}),
            },
            {"stuck reset", "reset island escapes POR", "retention corruption", "reset storm"},
            Severity::Critical,
        },
        {
            SoCDomainType::PowerManagement,
            "power-management",
            "Validate PMIC rail policy, DVFS, clock gating, thermal coupling, and low-power state transitions.",
            {"pm-firmware", "board-power", "thermal"},
            {"reset"},
            {
                iface("pmic-i2c", "I2C", "pmic", 0.001, 80000),
                iface("dvfs-mailbox", "MMIO/mailbox", "firmware", 0.0, 250),
                iface("thermal-trip", "GPIO/interrupt", "board-harness", 0.0, 500),
            },
            {
                counter("rail_droop_mv", "mV", 0, 35, 65, 110),
                counter("dvfs_transition_us", "us", 5, 250, 500, 1000),
                counter("clock_gating_residency_pct", "%", 10, 95, 99, 100),
                counter("thermal_throttle_pct", "%", 0, 10, 25, 60),
            },
            {
                check("rail-margin-sweep", "Sweep load steps and verify rail droop and recovery.", {"rail_droop_mv"}, {"brownout", "load_step"}),
                check("dvfs-table-walk", "Walk OPP table and validate voltage/frequency lockstep.", {"dvfs_transition_us"}, {"pll_unlock", "pmic_nack"}),
                check("low-power-entry-exit", "Validate retention, wake source, and resume latency.", {"clock_gating_residency_pct"}, {"wake_miss"}),
            },
            {"brownout", "DVFS hang", "thermal runaway", "clock gate deadlock"},
            Severity::Critical,
        },
        {
            SoCDomainType::Memory,
            "memory",
            "Validate DRAM controller, PHY training, ECC, memory QoS, address decode, and bandwidth under load.",
            {"memory-controller", "ddr-phy", "ras"},
            {"reset", "power-management"},
            {
                iface("ddr-phy", "DDR/LPDDR/GDDR PHY", "dram-device", 1024, 70),
                iface("memnoc", "NoC", "fabric", 2048, 35),
                iface("ecc-syndrome", "interrupt", "ras", 0.0, 500),
            },
            {
                counter("dram_training_failures", "count", 0, 0, 1, 2),
                counter("memory_bw_gbps", "GB/s", 20, 1600, 1750, 1900),
                counter("dram_page_conflict_pct", "%", 0, 18, 30, 45),
                counter("ecc_correctable_count", "count", 0, 5, 20, 100),
                counter("ecc_uncorrectable_count", "count", 0, 0, 1, 2),
            },
            {
                check("phy-training-matrix", "Run cold/warm training across voltage, temp, and frequency corners.", {"dram_training_failures"}, {"training_timeout", "vref_margin"}),
                check("march-address-test", "Validate address decode, byte lanes, and stuck-at failures.", {"ecc_uncorrectable_count"}, {"address_alias", "bit_lane_stuck"}),
                check("bandwidth-qos-sweep", "Stress bandwidth while checking QoS isolation.", {"memory_bw_gbps", "dram_page_conflict_pct"}, {"qos_starvation"}),
            },
            {"training timeout", "ECC storm", "address aliasing", "QoS starvation"},
            Severity::Critical,
        },
        {
            SoCDomainType::Fabric,
            "fabric",
            "Validate NoC/mesh routing, arbitration, QoS, backpressure, credit flow, and clock-domain crossings.",
            {"noc", "performance-architecture"},
            {"reset", "power-management", "memory"},
            {
                iface("noc-primary", "NoC/mesh", "all-agents", 4096, 20),
                iface("cdc-boundaries", "CDC", "clock-domains", 0.0, 5),
                iface("qos-registers", "MMIO", "firmware", 0.0, 150),
            },
            {
                counter("mesh_util_pct", "%", 0, 85, 95, 99),
                counter("noc_latency_ns", "ns", 5, 120, 220, 400),
                counter("qos_starvation_events", "count", 0, 0, 2, 8),
                counter("fabric_deadlock_retries", "count", 0, 0, 1, 3),
            },
            {
                check("agent-route-walk", "Verify route reachability for every initiator and target.", {"noc_latency_ns"}, {"route_drop", "decode_error"}),
                check("qos-contention", "Stress priority classes and verify starvation freedom.", {"qos_starvation_events"}, {"priority_inversion"}),
                check("backpressure-deadlock", "Inject credit pressure and prove forward progress.", {"fabric_deadlock_retries"}, {"credit_leak"}),
            },
            {"deadlock", "QoS inversion", "decode hole", "CDC metastability"},
            Severity::Critical,
        },
        {
            SoCDomainType::Coherency,
            "coherency",
            "Validate snoop filters, cache states, atomics, barriers, ordering, and CPU/GPU/accelerator coherence.",
            {"cpu-architecture", "gpu-architecture", "fabric"},
            {"fabric", "memory"},
            {
                iface("chi-ace", "CHI/ACE-like", "cpu-clusters", 512, 25),
                iface("gpu-coherent-port", "C2C/coherent-fabric", "gpu", 1024, 35),
                iface("atomic-unit", "MMIO/fabric", "accelerators", 0.0, 40),
            },
            {
                counter("snoop_filter_miss_pct", "%", 0, 8, 14, 25),
                counter("cache_retry_count", "count", 0, 4, 20, 80),
                counter("atomic_failures", "count", 0, 0, 1, 4),
                counter("barrier_timeout_count", "count", 0, 0, 1, 3),
            },
            {
                check("litmus-suite", "Run memory-ordering litmus tests across CPU, GPU, and DMA agents.", {"atomic_failures", "barrier_timeout_count"}, {"ordering_violation"}),
                check("snoop-filter-pressure", "Stress sharing patterns and verify no stale reads.", {"snoop_filter_miss_pct", "cache_retry_count"}, {"stale_line"}),
            },
            {"stale data", "lost atomic", "barrier timeout", "snoop livelock"},
            Severity::Critical,
        },
        {
            SoCDomainType::Concurrency,
            "concurrency",
            "Validate scheduler pressure when CPU, GPU, NPU, DMA, display, ISP, storage, and network all fire together.",
            {"system-software", "performance-architecture"},
            {"fabric", "memory", "coherency"},
            {
                iface("workload-orchestrator", "bench-control", "hil-runtime", 10, 100000),
                iface("interrupt-fanout", "GIC/MSI", "all-agents", 0.0, 250),
                iface("dma-submit", "MMIO/doorbell", "dma-engines", 0.0, 100),
            },
            {
                counter("active_domain_count", "count", 1, 16, 20, 24),
                counter("interrupt_storm_rate", "irq/s", 0, 20000, 50000, 100000),
                counter("dma_backpressure_pct", "%", 0, 25, 45, 70),
                counter("scheduler_deadline_miss_pct", "%", 0, 2, 5, 12),
            },
            {
                check("all-domain-fire", "Run CPU/GPU/NPU/DMA/display/ISP/storage/network together and check deadlines.", {"active_domain_count", "scheduler_deadline_miss_pct"}, {"irq_storm", "dma_flood"}),
                check("interrupt-affinity", "Validate interrupt routing, affinity, and mitigation under burst load.", {"interrupt_storm_rate"}, {"msi_drop"}),
            },
            {"deadline collapse", "interrupt storm", "DMA starvation", "priority inversion"},
            Severity::Critical,
        },
        {
            SoCDomainType::Hsio,
            "hsio",
            "Validate high-speed I/O including PCIe, USB, Ethernet MAC/PHY, retimers, lane margining, and link recovery.",
            {"io-validation", "board-signal-integrity"},
            {"reset", "power-management", "fabric"},
            {
                iface("pcie", "PCIe/CXL", "host-root-complex", 256, 150),
                iface("ethernet", "MAC/PHY", "network-switch", 100, 800),
                iface("usb", "USB4/USB3", "fixture", 40, 1000),
            },
            {
                counter("pcie_replay_counter", "count", 0, 3, 8, 20),
                counter("pcie_correctable_errors", "count", 0, 2, 5, 15),
                floor_counter("serdes_eye_margin_mv", "mV", 25, 400, 20, 10),
                counter("link_retrain_count", "count", 0, 1, 3, 8),
            },
            {
                check("lane-margining", "Sweep SerDes margin and verify equalization robustness.", {"serdes_eye_margin_mv"}, {"jitter", "attenuation"}),
                check("link-recovery", "Inject electrical idle, packet loss, and retimer reset.", {"link_retrain_count"}, {"link_flap"}),
                check("pcie-dma-smoke", "Validate DMA, MSI/MSI-X, and completion timeout behavior.", {"pcie_replay_counter", "pcie_correctable_errors"}, {"completion_timeout"}),
            },
            {"link flap", "completion timeout", "retimer lock loss", "lane reversal"},
            Severity::Critical,
        },
        {
            SoCDomainType::Hiop,
            "hiop",
            "Validate host I/O processor behavior, boot services, mailbox routing, doorbells, and host-device ownership transitions.",
            {"firmware", "host-interface", "driver"},
            {"hsio", "fabric", "memory"},
            {
                iface("host-mailbox", "doorbell/mailbox", "host-driver", 0.0, 500),
                iface("boot-services", "firmware ABI", "boot-rom", 0.0, 1000),
                iface("msi-router", "MSI/MSI-X", "interrupt-controller", 0.0, 300),
            },
            {
                counter("mailbox_timeout_count", "count", 0, 0, 1, 4),
                counter("doorbell_latency_us", "us", 1, 80, 180, 400),
                counter("ownership_transition_us", "us", 10, 5000, 9000, 15000),
                counter("msi_drop_count", "count", 0, 0, 1, 4),
            },
            {
                check("mailbox-abi", "Validate firmware-driver mailbox protocol and timeout policy.", {"mailbox_timeout_count", "doorbell_latency_us"}, {"mailbox_hang"}),
                check("ownership-handoff", "Verify boot ROM, firmware, and host driver ownership transitions.", {"ownership_transition_us"}, {"handoff_race"}),
            },
            {"mailbox deadlock", "lost MSI", "ownership race", "host ABI mismatch"},
            Severity::Critical,
        },
        {
            SoCDomainType::Ubox,
            "ubox",
            "Validate uncore control block: configuration fabric, fuses, straps, clock policy, interrupts, and debug access.",
            {"uncore", "security", "firmware"},
            {"reset", "power-management"},
            {
                iface("strap-sampler", "strap/fuse", "board", 0.0, 1000),
                iface("debug-ap", "JTAG/SWD", "debugger", 0.0, 10000),
                iface("cfg-fabric", "MMIO", "all-domains", 0.0, 120),
            },
            {
                counter("strap_mismatch_count", "count", 0, 0, 1, 2),
                counter("fuse_read_crc_errors", "count", 0, 0, 1, 3),
                counter("debug_auth_failures", "count", 0, 0, 1, 5),
                counter("cfg_timeout_count", "count", 0, 0, 1, 4),
            },
            {
                check("strap-fuse-audit", "Validate boot straps, fuses, SKU disablement, and security state.", {"strap_mismatch_count", "fuse_read_crc_errors"}, {"strap_flip", "fuse_crc"}),
                check("debug-access-policy", "Verify locked/unlocked debug behavior by lifecycle state.", {"debug_auth_failures"}, {"debug_unlock"}),
            },
            {"bad strap", "fuse CRC", "debug policy bypass", "configuration timeout"},
            Severity::Critical,
        },
        {
            SoCDomainType::Ras,
            "ras",
            "Validate reliability, availability, and serviceability: ECC, poison, containment, error routing, and recovery.",
            {"ras", "firmware", "system-software"},
            {"memory", "fabric", "coherency"},
            {
                iface("error-signaling", "interrupt/SError/NMI", "system-software", 0.0, 500),
                iface("ras-registers", "MMIO", "firmware", 0.0, 150),
                iface("crashdump", "UDP/storage", "bench-recorder", 1, 500000),
            },
            {
                counter("ecc_correctable_count", "count", 0, 5, 20, 100),
                counter("ecc_uncorrectable_count", "count", 0, 0, 1, 2),
                counter("poison_containment_failures", "count", 0, 0, 1, 2),
                counter("ras_interrupt_latency_us", "us", 1, 150, 400, 800),
            },
            {
                check("ecc-injection", "Inject correctable and uncorrectable errors and validate routing.", {"ecc_correctable_count", "ecc_uncorrectable_count"}, {"ecc_inject"}),
                check("poison-containment", "Verify poisoned data is contained and reported.", {"poison_containment_failures"}, {"poison_escape"}),
                check("crashdump-capture", "Verify fatal errors persist enough state for triage.", {"ras_interrupt_latency_us"}, {"fatal_error"}),
            },
            {"poison escape", "silent data corruption", "missed fatal interrupt", "crashdump loss"},
            Severity::Critical,
        },
        {
            SoCDomainType::Accelerator,
            "accelerator",
            "Validate GPU/NPU/DLA/video/ISP/display engines, command processors, queues, preemption, and MMU behavior.",
            {"gpu", "npu", "media", "display", "driver"},
            {"memory", "fabric", "coherency", "power-management"},
            {
                iface("command-queue", "doorbell/MMIO", "driver", 0.0, 100),
                iface("shared-virtual-memory", "SMMU/IOMMU", "memory", 512, 50),
                iface("engine-interrupts", "MSI/GIC", "system-software", 0.0, 200),
            },
            {
                counter("engine_busy_pct", "%", 0, 96, 99, 100),
                counter("preemption_latency_us", "us", 1, 500, 1200, 2500),
                counter("mmu_fault_count", "count", 0, 0, 2, 8),
                counter("queue_timeout_count", "count", 0, 0, 1, 4),
            },
            {
                check("queue-submit-complete", "Submit workloads and verify completion, interrupts, and fences.", {"queue_timeout_count"}, {"queue_hang"}),
                check("preemption-reset", "Preempt and reset engines while preserving system stability.", {"preemption_latency_us"}, {"engine_wedge"}),
                check("smmu-fault-path", "Inject address faults and verify isolation.", {"mmu_fault_count"}, {"bad_dma"}),
            },
            {"engine wedge", "bad DMA", "lost fence", "preemption failure"},
            Severity::Critical,
        },
        {
            SoCDomainType::Security,
            "security",
            "Validate secure boot, lifecycle state, key ladders, authentication, memory firewalls, and debug restrictions.",
            {"security", "boot-rom", "firmware"},
            {"ubox", "memory", "reset"},
            {
                iface("secure-boot", "ROM/firmware", "boot-media", 0.0, 100000),
                iface("key-ladder", "crypto", "fuse-controller", 0.0, 1000),
                iface("firewall", "MMIO/IOMMU", "all-agents", 0.0, 100),
            },
            {
                counter("auth_failure_count", "count", 0, 0, 1, 3),
                counter("firewall_violation_count", "count", 0, 0, 1, 3),
                counter("secure_boot_latency_ms", "ms", 1, 500, 800, 1500),
                counter("debug_auth_failures", "count", 0, 0, 1, 5),
            },
            {
                check("secure-boot-negative", "Verify unsigned and rollback images are rejected.", {"auth_failure_count"}, {"bad_signature", "rollback"}),
                check("firewall-isolation", "Probe protected ranges from every bus master.", {"firewall_violation_count"}, {"illegal_access"}),
            },
            {"auth bypass", "rollback accepted", "firewall hole", "debug unlock"},
            Severity::Critical,
        },
        {
            SoCDomainType::Pnp,
            "pnp",
            "Track power, performance, thermals, efficiency, throttling, and benchmark repeatability.",
            {"performance", "power", "thermal"},
            {"power-management", "memory", "accelerator", "concurrency"},
            {
                iface("perf-counters", "PMU", "all-domains", 0.0, 100),
                iface("power-telemetry", "I2C/ADC", "board-harness", 0.001, 80000),
                iface("thermal-sensors", "I2C/MMIO", "thermal-controller", 0.001, 80000),
            },
            {
                floor_counter("perf_per_watt_score", "score", 1, 100000, 0.8, 0.5),
                counter("sustained_perf_drop_pct", "%", 0, 5, 12, 25),
                counter("idle_power_w", "W", 0, 25, 40, 65),
                counter("wake_latency_us", "us", 1, 500, 1200, 2500),
            },
            {
                check("perf-per-watt-suite", "Run repeatable workloads and compute efficiency.", {"perf_per_watt_score", "sustained_perf_drop_pct"}, {"thermal_soak"}),
                check("idle-wake-suite", "Validate idle residency, wake latency, and leakage proxy.", {"idle_power_w", "wake_latency_us"}, {"wake_source"}),
            },
            {"thermal cliff", "wake miss", "power regression", "benchmark non-repeatability"},
            Severity::Warning,
        },
        {
            SoCDomainType::Emulation,
            "emulation",
            "Support FPGA/prototype/emulator execution, transactors, speed adapters, assertions, and trace extraction.",
            {"emulation", "verification", "validation"},
            {"reset", "ubox"},
            {
                iface("transactors", "SCE-MI/PCIe/ethernet", "emulator", 10, 1000000),
                iface("trace-stream", "UDP/file", "bench-recorder", 10, 1000000),
                iface("assertion-control", "debug", "verification-harness", 0.0, 1000),
            },
            {
                floor_counter("emulation_speed_hz", "Hz", 1000, 100000000, 500, 100),
                counter("transactor_backlog", "count", 0, 1000, 5000, 20000),
                counter("assertion_failure_count", "count", 0, 0, 1, 5),
                counter("trace_drop_count", "count", 0, 0, 10, 100),
            },
            {
                check("transactor-health", "Verify host transactors do not distort DUT ordering.", {"transactor_backlog"}, {"host_backpressure"}),
                check("assertion-routing", "Confirm assertions are surfaced with enough trace context.", {"assertion_failure_count", "trace_drop_count"}, {"trace_overflow"}),
            },
            {"transactor deadlock", "trace loss", "assertion masking", "speed-adapter bug"},
            Severity::Warning,
        },
        {
            SoCDomainType::Telemetry,
            "telemetry",
            "Own observability: timestamps, counters, trace windows, logs, health packets, and bench evidence.",
            {"validation-infrastructure", "system-software"},
            {"ubox", "fabric"},
            {
                iface("health-stream", "UDP/CBOR/CSV", "bench-recorder", 1, 500000),
                iface("trace-window", "ETM/ftrace/vendor", "host-tools", 10, 1000000),
                iface("time-sync", "PTP/monotonic", "bench-controller", 0.0, 100),
            },
            {
                counter("telemetry_drop_pct", "%", 0, 0.1, 1.0, 5.0),
                counter("timestamp_skew_us", "us", 0, 50, 250, 1000),
                counter("trace_buffer_overrun_count", "count", 0, 0, 1, 10),
                counter("log_flush_latency_ms", "ms", 0, 20, 100, 500),
            },
            {
                check("timestamp-correlation", "Verify bench, firmware, and host timestamps can be correlated.", {"timestamp_skew_us"}, {"clock_skew"}),
                check("lossless-fatal-window", "Verify fatal events preserve pre/post trigger trace.", {"trace_buffer_overrun_count"}, {"fatal_storm"}),
            },
            {"lost evidence", "clock skew", "trace overrun", "dropped health packets"},
            Severity::Warning,
        },
    };
}

std::map<std::string, SoCDomain> domain_map(const std::vector<SoCDomain>& domains) {
    std::map<std::string, SoCDomain> out;
    for (const auto& domain : domains) {
        out.emplace(domain.name, domain);
    }
    return out;
}

std::vector<DomainHealth> evaluate_domain_health(
    const std::vector<SoCDomain>& domains,
    const TelemetryFrame& frame) {
    std::vector<DomainHealth> health;

    for (const auto& domain : domains) {
        DomainHealth result;
        result.domain = domain.name;

        for (const auto& counter_spec : domain.counters) {
            const auto value = frame.find(counter_spec.name);
            if (value == frame.end()) {
                continue;
            }

            if (!std::isfinite(value->second)) {
                result.severity = Severity::Critical;
                result.observations.push_back(counter_spec.name + " non-finite sample");
            } else if (counter_spec.critical_min && value->second < *counter_spec.critical_min) {
                result.severity = Severity::Critical;
                result.observations.push_back(counter_spec.name + " fell below critical threshold");
            } else if (counter_spec.critical_max && value->second > *counter_spec.critical_max) {
                result.severity = Severity::Critical;
                result.observations.push_back(counter_spec.name + " exceeded critical threshold");
            } else if (counter_spec.warning_min &&
                       value->second < *counter_spec.warning_min &&
                       result.severity != Severity::Critical) {
                result.severity = Severity::Warning;
                result.observations.push_back(counter_spec.name + " fell below warning threshold");
            } else if (counter_spec.warning_max &&
                       value->second > *counter_spec.warning_max &&
                       result.severity != Severity::Critical) {
                result.severity = Severity::Warning;
                result.observations.push_back(counter_spec.name + " exceeded warning threshold");
            } else if (value->second < counter_spec.nominal_min ||
                       value->second > counter_spec.nominal_max) {
                if (result.severity == Severity::Nominal) {
                    result.severity = Severity::Warning;
                }
                result.observations.push_back(counter_spec.name + " outside nominal range");
            }
        }

        for (const auto& check_spec : domain.checks) {
            const bool missing_counter = std::any_of(
                check_spec.required_counters.begin(),
                check_spec.required_counters.end(),
                [&frame](const std::string& counter_name) {
                    return frame.find(counter_name) == frame.end();
                });
            if (missing_counter) {
                result.failed_checks.push_back(check_spec.name + ": missing counter coverage");
                if (result.severity == Severity::Nominal) {
                    result.severity = Severity::Warning;
                }
            }
        }

        health.push_back(std::move(result));
    }

    return health;
}

std::string to_string(SoCDomainType type) {
    switch (type) {
        case SoCDomainType::Firmware:
            return "Firmware";
        case SoCDomainType::Cpu:
            return "CPU";
        case SoCDomainType::Hsio:
            return "HSIO";
        case SoCDomainType::Memory:
            return "Memory";
        case SoCDomainType::Concurrency:
            return "Concurrency";
        case SoCDomainType::Coherency:
            return "Coherency";
        case SoCDomainType::Ubox:
            return "Ubox";
        case SoCDomainType::Hiop:
            return "HIOP";
        case SoCDomainType::Ras:
            return "RAS";
        case SoCDomainType::Accelerator:
            return "Accelerator";
        case SoCDomainType::PowerManagement:
            return "PM";
        case SoCDomainType::Reset:
            return "Reset";
        case SoCDomainType::Pnp:
            return "PnP";
        case SoCDomainType::Emulation:
            return "EMU";
        case SoCDomainType::Security:
            return "Security";
        case SoCDomainType::Fabric:
            return "Fabric";
        case SoCDomainType::Telemetry:
            return "Telemetry";
    }
    return "Unknown";
}

}  // namespace hil
