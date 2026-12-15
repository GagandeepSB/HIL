#include "hil/network.hpp"
#include "check.hpp"
#include <cmath>
using namespace hil;

int main() try {
    VirtualNetwork slow("slow",BusType::Pcie,100), fast("fast",BusType::Pcie,100);
    NetworkMessage packet;
    packet.payload_bytes = 1250;
    packet.period_ms = 10;
    for (int i=0; i<500; ++i) {
        slow.publish(packet);
        fast.account_traffic(1250,1);
    }
    REQUIRE(std::abs(slow.stats().utilization_pct-1) < 1e-9);
    REQUIRE(std::abs(fast.stats().utilization_pct-10) < 1e-9);
    try { slow.account_traffic(1250,-1); REQUIRE(false); }
    catch (const std::invalid_argument&) {}
    REQUIRE(slow.stats().transmitted == 500);
} catch (const std::exception& error) {
    return soc_test::report(error);
}
