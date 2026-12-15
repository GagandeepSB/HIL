#include "hil/runtime.hpp"
#include "check.hpp"
#include <limits>
using namespace hil;

static int run(double sample, std::string units, double limit = 100) {
    DomainProfile profile;
    profile.channels.push_back({"age",units,{}});
    profile.signals.push_back({"age",units,[sample](Seconds){ return sample; },0});
    profile.watchdogs.push_back({"deadline","age",limit});
    RuntimeOptions opts;
    opts.fast = opts.fail_on_critical = true;
    opts.cycles = 1;
    opts.write_csv = false;
    return BenchRuntime(profile,opts).run();
}

int main() try {
    REQUIRE(run(99,"ms") == 0);
    REQUIRE(run(100,"ms") == 2);
    REQUIRE(run(120,"ms",130) == 0);
    REQUIRE(run(120,"ms") == 2);
    REQUIRE(run(99999,"us") == 0);
    REQUIRE(run(100000,"us") == 2);
    REQUIRE(run(-1,"us") == 2);
    REQUIRE(run(std::numeric_limits<double>::quiet_NaN(),"ms") == 2);
    try { run(1,"V"); REQUIRE(false); } catch (const std::invalid_argument&) {}
} catch (const std::exception& error) {
    return soc_test::report(error);
}
