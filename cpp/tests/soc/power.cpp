#include "hil/soc/system.hpp"
#include "hil/soc/power.hpp"
#include "check.hpp"
using namespace hil::soc;
int main() try {
    Thermal cfg;
    cfg.tau_ns = 10000;
    Power p(cfg);
    REQUIRE(p.begin(0,20000) == 20000);
    p.idle(20000);
    REQUIRE(std::abs(p.temperature()-94.17317734) < 1e-6);
    REQUIRE(p.begin(22000,100) == 200);
    p.idle(22200);
    REQUIRE(std::abs(p.temperature()-81.14641758518546) < 1e-6);
    REQUIRE(p.begin(100000,100) == 100);
    Config hot;
    hot.thermal = cfg;
    System sim(hot);
    sim.send({0,0,0,0});
    sim.send({1,0,0,0});
    sim.advance(300250);
    auto out = sim.drain();
    REQUIRE(out.at(0).finished == 100149);
    REQUIRE(out.at(1).finished == 300250);
} catch (const std::exception& error) {
    return soc_test::report(error);
}
