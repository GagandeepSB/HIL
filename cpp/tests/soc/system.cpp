#include "hil/soc/system.hpp"
#include "check.hpp"
using namespace hil::soc;
int main() try {
    Core core;
    REQUIRE(core.op(1,0,0,7) == 7);
    REQUIRE(core.op(2,0,0,1) == 8);
    REQUIRE(core.op(3,1,2,4) == 11);
    REQUIRE(core.op(0,0,0,7) == 15);
    REQUIRE(core.op(4,0,0,9) == 18);

    System single, dual({2});
    for (unsigned i=0; i<4; ++i) {
        single.send({i,0,0,0});
        dual.send({i,0,i,i%2});
    }
    single.advance(100148);
    REQUIRE(single.drain().empty());
    auto copy = single;
    single.advance(200250);
    copy.advance(200250);
    dual.advance(200500);
    auto responses = single.drain();
    REQUIRE(responses.size() == 2);
    REQUIRE(responses[0].finished == 100149);
    REQUIRE(responses[1].finished == 200250);
    REQUIRE(copy.drain().at(1).finished == 200250);
    REQUIRE(dual.drain().size() == 4);
    System broken({1,1,100,150});
    for (unsigned i=0; i<3; ++i) broken.send({i,0,0,0});
    broken.advance(500000);
    auto failures = broken.drain();
    REQUIRE(failures.size() == 3);
    REQUIRE(failures[0].status == Status::full);
    REQUIRE(failures[1].status == Status::lost);
    REQUIRE(failures[2].status == Status::lost);
} catch (const std::exception& error) {
    return soc_test::report(error);
}
