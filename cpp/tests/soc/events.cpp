#include "hil/soc/events.hpp"
#include "check.hpp"
#include <chrono>
#include <iostream>

using namespace hil::soc;

static void benchmark() {
    // Same queue, event stream and digest. Only the method of advancing differs.
    constexpr Tick end = 10000000;
    for (Tick stride : {Tick(1), end}) {
        Timeline<Tick> q;
        for (Tick t = 10000; t <= end; t += 10000) q.schedule(t, t);
        Tick sum = 0;
        auto start = std::chrono::steady_clock::now();
        for (Tick t = stride; t <= end; t += stride)
            q.advance(t, [&](Tick id) { REQUIRE(q.now() == id); sum += id; });
        auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start);
        REQUIRE(sum == 5005000000ULL && !q.pending());
        std::cout << "stride_ns=" << stride << " seconds=" << elapsed.count() << " checksum=" << sum << '\n';
    }
}

int main(int argc, char**) try {
    Timeline<int> q;
    q.schedule(10, 1);
    q.schedule(3, 2);
    q.schedule(10, 3);
    std::vector<int> seen;
    q.advance(9, [&](int n) { seen.push_back(n); });
    REQUIRE(q.now() == 9 && seen == std::vector<int>{2});
    auto snapshot = q;
    q.advance(10, [&](int n) { seen.push_back(n); if (n == 1) q.schedule(10, 4); });
    REQUIRE((seen == std::vector<int>{2, 1, 3, 4}));
    REQUIRE(snapshot.pending() == 2 && snapshot.now() == 9);
    try { q.schedule(9, 1); REQUIRE(false); } catch (const std::invalid_argument&) {}
    try { after(~Tick(0), 1); REQUIRE(false); } catch (const std::overflow_error&) {}
    q.schedule(11, 1);
    bool blocked = false;
    try { q.advance(11, [&](int n) { q.schedule(11, n); }, 3); }
    catch (const std::runtime_error&) { blocked = true; }
    REQUIRE(blocked && q.pending() == 1);
    if (argc == 2) benchmark();
} catch (const std::exception& error) {
    return soc_test::report(error);
}
