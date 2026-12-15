#include "hil/network.hpp"
#include <cmath>
#include <stdexcept>

#include <algorithm>
#include <utility>

namespace hil {

VirtualNetwork::VirtualNetwork(std::string name, BusType type, double bandwidth_mbps)
    : name_(std::move(name)),
      type_(type),
      bandwidth_mbps_(bandwidth_mbps),
      rng_(1337) {}

void VirtualNetwork::configure_loss(double probability) {
    packet_loss_probability_ = std::clamp(probability, 0.0, 1.0);
}

void VirtualNetwork::configure_latency(double base_us, double jitter_us) {
    base_latency_us_ = base_us;
    jitter_us_ = jitter_us;
}

void VirtualNetwork::inject_fault(FaultMode mode) {
    fault_ = mode;
}

void VirtualNetwork::publish(NetworkMessage message) {
    transmit(message);
    if (!message.dropped) queue_.push_back(std::move(message));
}

void VirtualNetwork::account_traffic(std::size_t payload_bytes, double period_ms) {
    NetworkMessage message;
    message.payload_bytes = payload_bytes;
    message.period_ms = period_ms;
    transmit(message);
}

void VirtualNetwork::transmit(NetworkMessage& message) {
    if (!std::isfinite(message.period_ms) || message.period_ms < 0)
        throw std::invalid_argument("invalid packet period");
    const double period_ms = message.period_ms == 0 ? 1.0 : message.period_ms;
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::uniform_real_distribution<double> jitter(-jitter_us_, jitter_us_);

    const bool bus_off = fault_ == FaultMode::BusOff;
    const bool packet_loss = fault_ == FaultMode::PacketLoss || unit(rng_) < packet_loss_probability_;
    message.dropped = bus_off || packet_loss;
    double latency_multiplier = 1.0;
    if (fault_ == FaultMode::ClockSkew) {
        latency_multiplier = 4.0;
    }
    message.latency_us = std::max(0.0, (base_latency_us_ + jitter(rng_)) * latency_multiplier);

    stats_.transmitted++;
    if (message.dropped) {
        stats_.dropped++;
        return;
    }

    const double payload_bits = static_cast<double>(message.payload_bytes) * 8;
    const double bus_capacity_bits_per_ms = bandwidth_mbps_ * 1000.0;
    stats_.utilization_pct = std::min(100.0, stats_.utilization_pct * 0.92 + (payload_bits / bus_capacity_bits_per_ms / period_ms) * 8.0);
    stats_.avg_latency_us = stats_.avg_latency_us * 0.92 + message.latency_us * 0.08;
}

std::vector<NetworkMessage> VirtualNetwork::drain() {
    std::vector<NetworkMessage> out;
    while (!queue_.empty()) {
        out.push_back(queue_.front());
        queue_.pop_front();
    }
    return out;
}

NetworkStats VirtualNetwork::stats() const {
    return stats_;
}

std::string VirtualNetwork::name() const {
    return name_;
}

BusType VirtualNetwork::type() const {
    return type_;
}

std::string to_string(BusType type) {
    switch (type) {
        case BusType::CanFd:
            return "CAN-FD";
        case BusType::AutomotiveEthernet:
            return "Automotive Ethernet";
        case BusType::SomeIp:
            return "SOME/IP";
        case BusType::Dds:
            return "DDS";
        case BusType::UdpTelemetry:
            return "UDP Telemetry";
        case BusType::Pcie:
            return "PCIe";
        case BusType::NvLink:
            return "NVLink";
        case BusType::I2c:
            return "I2C";
        case BusType::Spi:
            return "SPI";
        case BusType::Gpio:
            return "GPIO";
    }
    return "Unknown";
}

}  // namespace hil
