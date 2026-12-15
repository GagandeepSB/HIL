#include "hil/soc/system.hpp"
#include "hil/soc/mesh.hpp"
#include "check.hpp"
using namespace hil::soc;
int main() try {
    Mesh mesh(3);
    REQUIRE(mesh.next(8,0) == 7 && mesh.next(7,0) == 6);
    REQUIRE(mesh.next(6,0) == 3 && mesh.next(3,0) == 0);
    REQUIRE(mesh.hop(0,8,0,false) == 5);
    REQUIRE(mesh.hop(0,8,7,false) == 7);
    REQUIRE(mesh.hop(0,8,6,false) == 17);
    REQUIRE(mesh.hop(0,8,6,true) == 5);
    REQUIRE(mesh.hop(0,7,8,false) == 5);
    System sim({9});
    sim.send({0,0,0,8});
    sim.advance(100200);
    REQUIRE(sim.drain().at(0).finished == 100159);
} catch (const std::exception& error) {
    return soc_test::report(error);
}
