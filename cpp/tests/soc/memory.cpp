#include "hil/soc/memory.hpp"
#include "check.hpp"
using namespace hil::soc;
int main() try {
    Memory ram;
    REQUIRE(ram.access(0,0) == 49);
    REQUIRE(ram.access(0,1) == 53);
    REQUIRE(ram.access(0,4) == 68);
    REQUIRE(ram.access(0,512) == 117);
    REQUIRE(ram.access(7440,512) == 7849);
    REQUIRE(ram.access(7849,512,Ecc::corrected) == 7876);
    Memory boundary;
    REQUIRE(boundary.access(7401,0) == 7450);
    REQUIRE(boundary.access(7800,0) == 7849);
    try { Memory invalid({0}); REQUIRE(false); }
    catch (const std::invalid_argument&) {}
} catch (const std::exception& error) {
    return soc_test::report(error);
}
