#include "hil/soc/system.hpp"
#include "hil/soc/coherence.hpp"
#include "check.hpp"
using namespace hil::soc;
int main() try {
    std::vector<Core> cores(3);
    cores[0].l1.fill(7);
    cores[0].l2.fill(7);
    cores[1].l2.fill(7);
    cores[1].l1.fill(23);
    REQUIRE(!Coherence::invalidate(cores,{0,0,7,2,false}));
    REQUIRE(Coherence::invalidate(cores,{1,0,7,2,true}) == 2);
    REQUIRE(!cores[0].l1.has(7) && !cores[0].l2.has(7));
    REQUIRE(!cores[1].l2.has(7) && cores[1].l1.has(23));
    System sim({2});
    sim.send({0,0,7,0});
    sim.send({1,0,7,1,true});
    sim.send({2,1,7,0});
    sim.advance(400000);
    auto out = sim.drain();
    REQUIRE(out.size() == 3);
    REQUIRE(out[0].request.id == 0 && out[1].request.id == 1 && out[2].request.id == 2);
    REQUIRE(out[1].finished > out[0].finished + 100100);
    REQUIRE(out[2].finished > out[1].finished + 100105);
    System conflict({3,16,1});
    conflict.send({0,0,0,1});
    conflict.send({1,100200,0,0,true});
    conflict.send({2,100200,512,2});
    conflict.advance(300000);
    auto ordered = conflict.drain();
    REQUIRE(ordered.at(1).request.id == 2);
    REQUIRE(ordered.at(2).request.id == 1);
    REQUIRE(ordered.at(2).finished == 200310);
} catch (const std::exception& error) {
    return soc_test::report(error);
}
