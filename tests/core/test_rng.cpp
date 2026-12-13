#include <catch2/catch_test_macros.hpp>

#include "core/rng.h"

// dsp.js:21-29, mulberry32. The expected values come from running the JS (node) with seed 1.
TEST_CASE("rng: mulberry32 seed 1 matches the JS draws exactly", "[rng]")
{
    tt::Rng r (1);
    CHECK (r() == 0.62707394058816135);
    CHECK (r() == 0.0027357211802154779);
    CHECK (r() == 0.52744703995995224);
}

TEST_CASE("rng: state can be saved and restored", "[rng]")
{
    tt::Rng a (12345);
    a();
    a();
    tt::Rng b;
    b.setState (a.state());
    CHECK (a() == b());
    CHECK (a() == b());
    CHECK (a.state() == b.state());
}

TEST_CASE("rng: draws stay in [0, 1)", "[rng]")
{
    tt::Rng r (0xFFFFFFFFu);
    for (int i = 0; i < 10000; ++i)
    {
        const double v = r();
        REQUIRE (v >= 0.0);
        REQUIRE (v < 1.0);
    }
}
