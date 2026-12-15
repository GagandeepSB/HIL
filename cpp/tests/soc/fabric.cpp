#include "hil/soc/fabric.hpp"
#include "check.hpp"
using namespace hil::soc;
int main() try {
    Fabric bus(2, 2);
    REQUIRE(bus.submit({0,0,0,0}));
    REQUIRE(bus.submit({1,0,1,0}));
    REQUIRE(!bus.submit({2,0,2,0}));
    REQUIRE(bus.submit({3,0,3,1}));
    auto ready = [](Request){ return true; };
    REQUIRE(!bus.grant([](Request){ return false; }));
    REQUIRE(bus.grant(ready).value().id == 0);
    auto copy = bus;
    REQUIRE(bus.grant(ready).value().id == 3);
    REQUIRE(copy.grant([](Request r){ return r.core == 0; }).value().id == 1);
    REQUIRE(bus.grant(ready).value().id == 1);
    REQUIRE(!bus.grant(ready));
} catch (const std::exception& error) {
    return soc_test::report(error);
}
