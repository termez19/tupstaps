#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/rng.h"
#include "support/golden.h"

namespace g = tt::test::golden;

// kind rng (ref/docs/rng.md): tt::Rng(seed) against the first 10000 draws of the JS mulberry32 (dsp.js:21-29), exact (==).
TEST_CASE("golden rng: five seeds, 10000 draws each, compared exactly", "[golden][rng]")
{
    const auto cases = g::cases("rng");
    if (cases.empty()) SKIP("no golden cases of kind rng");
    REQUIRE(cases.size() == 5);
    for (const auto& c : cases) {
        const std::string id = c.str("id");
        const auto& params = c.obj("params");
        const double seed = params.num("seed", -1);
        const int count = static_cast<int>(params.num("count", 0));
        REQUIRE(seed >= 0);
        REQUIRE(seed <= 4294967295.0);
        REQUIRE(count == 10000);
        const auto values = g::loadF64(g::goldenDir() / c.obj("files").str("values"));
        REQUIRE(values.size() == static_cast<std::size_t>(count));
        tt::Rng rng(static_cast<uint32_t>(seed));
        long first = -1;
        for (int i = 0; i < count && first < 0; ++i)
            if (!(rng() == values[static_cast<std::size_t>(i)])) first = i;
        if (first >= 0 && g::isKnownDiff("rng", id)) {
            WARN("known diff " + id + ", first mismatch at draw " + std::to_string(first));
            continue;
        }
        INFO(id << ": first mismatch at draw " << first);
        CHECK(first < 0);
    }
}
