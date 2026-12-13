#include <limits>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "support/golden.h"

namespace g = tt::test::golden;

TEST_CASE("golden support: the manifest is not empty and has every kind", "[golden-support]")
{
    const auto manifest = g::loadManifest();
    REQUIRE (manifest.isObject());
    // An empty manifest (no node) would make every golden test skip, and ctest does not count a skip as a failure.
    // So here it is a failure.
    REQUIRE_FALSE (manifest.arr ("cases").empty());
    for (const char* kind : { "analysis", "bytes", "curve_edit", "demo", "export", "grid", "kit", "libm", "pattern",
                              "prepare", "render", "rhythm", "rng", "session", "sounddice", "source", "tables" })
    {
        INFO ("kind " << kind);
        CHECK_FALSE (g::cases (manifest, kind).empty());
    }
    CHECK (g::cases (manifest, "no-such-kind").empty());
}

TEST_CASE("golden support: compareAudio tolerances", "[golden-support]")
{
    const std::vector<float> ref{0.5f, -0.25f, 0.125f};
    CHECK (g::compareAudio (ref, ref).pass);
    std::vector<float> near = ref;
    near[1] += 1e-7f;
    CHECK (g::compareAudio (ref, near).pass);
    std::vector<float> far = ref;
    far[1] += 1e-3f;
    const auto r = g::compareAudio (ref, far);
    CHECK_FALSE (r.pass);
    CHECK (r.firstBadIndex == 1);
    CHECK_FALSE (g::compareAudio (ref, std::vector<float>{0.5f}).pass);
}

TEST_CASE("golden support: relEq and isKnownDiff", "[golden-support]")
{
    CHECK (g::relEq (0.0, 0.0, 1e-9));
    CHECK (g::relEq (1.0, 1.0 + 1e-12, 1e-9));
    CHECK_FALSE (g::relEq (1.0, 1.001, 1e-9));
    CHECK_FALSE (g::relEq (std::numeric_limits<double>::quiet_NaN(), 1.0, 1e-9));
    CHECK_FALSE (g::isKnownDiff ("no-such-kind", "x"));
}
