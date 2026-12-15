#include "hil/soc/system.hpp"
#include "hil/soc/watchdog.hpp"
#include "check.hpp"
using namespace hil::soc;
int main() try {
    Config cfg;
    cfg.timeout = 1000;
    cfg.reboot = 500;
    System sim(cfg);
    sim.heartbeat(950);
    sim.send({0,2000,0,0});
    sim.advance(1949);
    REQUIRE(sim.resets() == 0);
    sim.advance(1950);
    REQUIRE(sim.resets() == 1);
    sim.heartbeat(2100);
    sim.advance(3450);
    REQUIRE(sim.resets() == 2);
    sim.advance(102599);
    auto out = sim.drain();
    REQUIRE(out.size() == 1 && out[0].finished == 102599);
} catch (const std::exception& error) {
    return soc_test::report(error);
}
