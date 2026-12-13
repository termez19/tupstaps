// addPoint and freeX where the prototype's walk does not end (the numbers of the usual cases are checked by
// tests/golden/test_golden_curve_edit.cpp).
#include <cmath>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/curve_edit.h"

TEST_CASE ("curve_edit: a cluster at the right edge does not hang addPoint", "[curve_edit]")
{
    // dragMove keeps a gap of 0.005, so these are reachable; the walk 0.985, 0.99, 0.98, 0.985 ... never ended.
    std::vector<tt::CurvePt> pts { { 0, .5 }, { .98, .5 }, { .985, .5 }, { .99, .5 }, { 1, .5 } };

    double nx = 0.985;
    REQUIRE (tt::freeX (pts, nx));
    for (const auto& q : pts)
        CHECK (std::fabs (q.x - nx) >= 0.004);
    CHECK (nx >= 0.0);
    CHECK (nx <= 1.0);

    REQUIRE (tt::addPoint (pts, 0.985, .3, 4, "off", false));
    CHECK (pts.size() == 6);
    for (std::size_t i = 1; i < pts.size(); ++i)
        CHECK (pts[i - 1].x <= pts[i].x);   // still sorted by x
}

TEST_CASE ("curve_edit: freeX keeps the walk of the prototype where it ends", "[curve_edit]")
{
    const std::vector<tt::CurvePt> pts { { 0, .5 }, { .5, .5 }, { 1, .5 } };
    double a = 0.3;
    REQUIRE (tt::freeX (pts, a));
    CHECK (a == 0.3);            // free: stays
    double b = 0.5;
    REQUIRE (tt::freeX (pts, b));
    CHECK (std::fabs (b - 0.505) < 1e-12);        // 0.5 + 0.005 (index.html:796)
    double c = 1.0;
    REQUIRE (tt::freeX (pts, c));
    CHECK (std::fabs (c - 0.99) < 1e-12);         // from x >= 0.99 to the left by 0.01
}
