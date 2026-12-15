#include "hil/soc/system.hpp"
#include "hil/soc/ras.hpp"
#include "check.hpp"
using namespace hil::soc;
int main() try {
    System sim({2});
    sim.send({0,0,0,0,false,false,Ecc::corrected});
    sim.send({1,110000,0,0,false,false,Ecc::fatal});
    sim.send({2,111000,0,1});
    sim.send({3,112000,1,0});
    sim.advance(115000);
    auto out = sim.drain();
    REQUIRE(out.size() == 3 && out[0].finished == 100157);
    REQUIRE(out[1].status == Status::uncorrectable);
    REQUIRE(out[2].status == Status::poisoned);
    REQUIRE(sim.ras().poisoned.count(0) == 1);
    REQUIRE(sim.ras().fatal == 1 && sim.ras().corrected == 1);
    sim.send({4,121000,0,1});
    sim.advance(230000);
    out = sim.drain();
    REQUIRE(out.size() == 2 && out[0].request.id == 3);
    REQUIRE(out[0].status == Status::completed && out[1].status == Status::completed);
    REQUIRE(sim.ras().poisoned.empty() && sim.ras().restored == 1);

    System recovery;
    recovery.send({0,0,0,0});
    recovery.send({1,110000,0,0,false,false,Ecc::fatal});
    recovery.send({2,121000,0,0});
    recovery.advance(230000);
    auto recovered = recovery.drain();
    REQUIRE(recovered.at(2).status == Status::completed);
    REQUIRE(recovered.at(2).finished == 221149);
} catch (const std::exception& error) {
    return soc_test::report(error);
}
