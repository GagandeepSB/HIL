# HIL Architecture

This project is organized as a bench kernel rather than a single-purpose demo. The goal is to support validation flows that feel familiar to teams working on GPU/SoC firmware, kernel drivers, vehicle ECUs, autonomous driving stacks, and networked embedded systems.

## Profile Layer

Each domain profile declares:

- components under test
- telemetry channels and engineering units
- nominal, warning, and critical thresholds
- deterministic signal models
- virtual networks and bus capacity
- watchdogs
- scheduled faults
- warning and critical safety actions

## SoC Domain Readiness

The SoC validation domain registry is the prerequisite layer for bring-up, mesh stress, and PnP. Bring-up should not invent one-off checks; it should consume these domain definitions and ask whether each prerequisite is ready.

Current domains:

- Reset: reset topology, warm/cold reset behavior, retention restore, reset storms.
- Power Management: rails, DVFS, clock gating, thermal policy, low-power states.
- Memory: DRAM PHY training, ECC, bandwidth, QoS, address decode.
- Fabric: NoC/mesh routing, arbitration, QoS, credits, deadlock freedom.
- Coherency: snoops, cache states, atomics, barriers, stale-line prevention.
- Concurrency: all-domain activity, interrupt pressure, DMA backpressure, deadline misses.
- HSIO: PCIe/CXL, USB, Ethernet MAC/PHY, SerDes margining, retimers.
- HIOP: host I/O processor, mailbox ABI, doorbells, MSI routing, host ownership handoff.
- Ubox: uncore configuration, straps, fuses, debug access, lifecycle state.
- RAS: ECC, poison containment, fatal routing, crashdump preservation.
- Accelerator: GPU/NPU/DLA/media/display engines, queues, preemption, MMU faults.
- Security: secure boot, rollback prevention, key ladder, firewalls, debug policy.
- PnP: perf-per-watt, idle power, wake latency, thermal and sustained performance behavior.
- EMU: emulator/prototype transactors, trace streams, assertions, speed adapters.
- Telemetry: evidence capture, timestamp correlation, trace windows, dropped health packets.

Every domain contains:

- dependencies on other domains
- external and internal interfaces
- counters with nominal, warning, and critical thresholds
- validation checks that consume those counters
- fault modes that can be injected later by bring-up, mesh, and PnP orchestration
- bring-up criticality

The smoke test enforces that every domain dependency resolves and every required domain counter is materialized as both a telemetry channel and a signal model. This prevents the higher-level flows from depending on invisible or missing evidence.

The current profiles are:

- `soc-gpu`: GSP firmware, Linux kernel driver, PMIC, thermal controller, render workload agent, PCIe root complex, and NVLink fabric.
- `automotive`: ADAS compute, vehicle control ECU, body domain controller, gateway ECU, drive-by-wire plant, GNSS/IMU source, and safety supervisor.

## System Software Emphasis

The SoC/GPU profile includes channels for interrupt latency, DMA faults, IOMMU TLB miss pressure, firmware heartbeat timing, GPU reset count, PCIe replay counters, NVLink CRC errors, and crashdump policy actions.

The automotive profile includes safety heartbeat timing, perception latency, DDS drops, SOME/IP latency, GNSS age, contactor state, CAN load, torque command, and fault-lamp state.

## Networking Emphasis

The virtual network layer models bus type, bandwidth, latency, jitter, packet loss, bus-off behavior, transmitted frames, dropped frames, rolling latency, and utilization. This keeps networking visible in the bench telemetry instead of treating it as an invisible implementation detail.

Supported modeled transports:

- CAN-FD
- Automotive Ethernet
- SOME/IP
- DDS
- UDP telemetry
- PCIe
- NVLink
- I2C
- SPI
- GPIO

## Customer AI Workloads

Customer workloads are modeled as named workload packs with phases, required domains, network dependencies, success criteria, steady-state pressure, and per-phase telemetry overrides.

Current workload packs:

- `llm-training`: tensor saturation, HBM pressure, NVLink collectives, checkpoint I/O, ECC/RAS sensitivity.
- `llm-inference`: prefill bursts, decode tail latency, KV-cache pressure, DVFS response, SLO violations.
- `multimodal-rag`: vision encoder, retrieval traffic, text decode, trace and network pressure.
- `autonomous-perception`: sensor ingress, perception fusion, planning/control, DDS drops, CAN-FD load, blackbox logging.
- `robotics-edge-ai`: SLAM, servo-loop timing, DVFS/wake latency, intermittent uplink.
- `graphics-ai-upscale`: rendering, AI upscaling/frame generation, shader stutter, preemption latency.
- `multi-tenant-ai`: training, inference, checkpointing, isolation probes, telemetry pressure, security/RAS containment.

When a workload is selected with `--workload`, the runtime samples its active phase and injects pressure into domain counters. AI workloads drive metrics such as tokens per second, batch size, p99 latency, SLO violation count, engine busy percentage, HBM bandwidth, mesh utilization, DMA backpressure, telemetry drops, RAS counters, PCIe replay counters, and perf-per-watt.

## Hardware Expansion

The Python `RaspberryPiBridge` is the integration point for physical I/O. For a professional bench, the next likely additions are:

- `python-can` or SocketCAN for CAN-FD traffic
- `spidev` for ADC and DAC boards
- `smbus2` for PMIC and sensor emulation
- GPIO relays for power and reset fault insertion
- PTP or monotonic-clock correlation between the Pi and the device under test

The C++ layer can later receive a matching physical bridge behind the same profile model.
