#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "hil/types.hpp"

namespace hil {

enum class BusType {
    CanFd,
    AutomotiveEthernet,
    SomeIp,
    Dds,
    UdpTelemetry,
    Pcie,
    NvLink,
    I2c,
    Spi,
    Gpio
};

struct NetworkMessage {
    BusType bus = BusType::UdpTelemetry;
    std::string topic;
    std::string producer;
    std::string consumer;
    std::uint32_t identifier = 0;
    std::size_t payload_bytes = 0;
    double period_ms = 0.0;
    double latency_us = 0.0;
    bool dropped = false;
};

struct NetworkStats {
    std::uint64_t transmitted = 0;
    std::uint64_t dropped = 0;
    double avg_latency_us = 0.0;
    double utilization_pct = 0.0;
};

class VirtualNetwork {
public:
    explicit VirtualNetwork(std::string name, BusType type, double bandwidth_mbps);

    void configure_loss(double probability);
    void configure_latency(double base_us, double jitter_us);
    void inject_fault(FaultMode mode);
    void publish(NetworkMessage message);
    void account_traffic(std::size_t payload_bytes, double period_ms = 1.0);
    std::vector<NetworkMessage> drain();
    NetworkStats stats() const;
    std::string name() const;
    BusType type() const;

private:
    void transmit(NetworkMessage& message);
    std::string name_;
    BusType type_;
    double bandwidth_mbps_;
    double packet_loss_probability_ = 0.0;
    double base_latency_us_ = 50.0;
    double jitter_us_ = 10.0;
    FaultMode fault_ = FaultMode::None;
    std::deque<NetworkMessage> queue_;
    NetworkStats stats_;
    std::mt19937 rng_;
};

std::string to_string(BusType type);

}  // namespace hil
