#include <cmath>
#include <cstdint>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/jsmath.h"

TEST_CASE("jsmath: jsRound is Math.round", "[jsmath]")
{
    CHECK (tt::jsRound (2.5) == 3.0);
    CHECK (tt::jsRound (-2.5) == -2.0);     // std::round gives -3
    CHECK (tt::jsRound (-0.5) == 0.0);
    CHECK (std::signbit (tt::jsRound (-0.5)));
    CHECK (tt::jsRound (-0.3) == 0.0);
    CHECK (std::signbit (tt::jsRound (-0.3)));
    CHECK (tt::jsRound (0.49999999999999994) == 0.0);
    CHECK (tt::jsRound (1.4) == 1.0);
    CHECK (tt::jsRound (-1.6) == -2.0);
    CHECK (tt::jsRound (-3.5) == -3.0);
    CHECK (tt::jsRound (4503599627370497.0) == 4503599627370497.0);
    CHECK (std::isnan (tt::jsRound (std::nan (""))));
}

TEST_CASE("jsmath: imul, toU32, toI32, f32", "[jsmath]")
{
    CHECK (tt::imul (0xFFFFFFFFu, 5u) == -5);
    CHECK (tt::imul (0x7FFFFFFFu, 2u) == -2);
    CHECK (tt::imul (65536u, 65536u) == 0);
    CHECK (tt::toU32 (-1.0) == 0xFFFFFFFFu);
    CHECK (tt::toU32 (4294967296.0) == 0u);
    CHECK (tt::toU32 (4294967297.9) == 1u);
    CHECK (tt::toU32 (-1.9) == 0xFFFFFFFFu);
    CHECK (tt::toU32 (std::nan ("")) == 0u);
    CHECK (tt::toI32 (2147483648.0) == INT32_MIN);
    CHECK (tt::toI32 (-2147483649.0) == INT32_MAX);
    CHECK (tt::toI32 (3.9) == 3);
    CHECK (tt::f32 (0.1) == 0.1f);
    CHECK (static_cast<double> (tt::f32 (0.1)) != 0.1);
}

TEST_CASE("jsmath: hypot follows the V8 algorithm", "[jsmath]")
{
    using tt::jsm::hypot;
    const std::vector<double> zero{0.0, 0.0, 0.0};
    CHECK (hypot (zero) == 0.0);
    const std::vector<double> pyth{3.0, 4.0};
    CHECK (hypot (pyth) == 5.0);
    const std::vector<double> neg{-3.0, 4.0};
    CHECK (hypot (neg) == 5.0);
    const std::vector<double> big{1e200, 1e200};
    CHECK (std::isfinite (hypot (big)));
    CHECK (hypot (big) == Catch::Approx (std::sqrt (2.0) * 1e200).epsilon (1e-15));
    const std::vector<double> one{-7.0};
    CHECK (hypot (one) == 7.0);
}

TEST_CASE("jsmath: jsm wrappers call std", "[jsmath]")
{
    CHECK (tt::jsm::sin (1.0) == std::sin (1.0));
    CHECK (tt::jsm::log1p (0.5) == std::log1p (0.5));
    CHECK (tt::jsm::pow (2.0, 10.0) == 1024.0);
    CHECK (tt::jsm::tanh (0.3) == std::tanh (0.3));
}
