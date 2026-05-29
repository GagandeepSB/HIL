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

## Hardware Expansion

The Python `RaspberryPiBridge` is the integration point for physical I/O. For a professional bench, the next likely additions are:

- `python-can` or SocketCAN for CAN-FD traffic
- `spidev` for ADC and DAC boards
- `smbus2` for PMIC and sensor emulation
- GPIO relays for power and reset fault insertion
- PTP or monotonic-clock correlation between the Pi and the device under test

The C++ layer can later receive a matching physical bridge behind the same profile model.
