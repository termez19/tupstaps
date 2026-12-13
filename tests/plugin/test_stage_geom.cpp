// The stage geometry (src/plugin/ui/StageGeom.h): hitX of every kind of hit on 16, 32 and 64 step grids against the
// numbers of the page's own hitX (proto/index.html:526-530, evaluated by node on the same inputs), the inverse maps,
// and the edges.
#include <cmath>
#include <string>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/types.h"
#include "plugin/ui/StageGeom.h"

namespace st = tt::plugin::ui::stage;
using Catch::Approx;

namespace
{
tt::Hit makeHit (int s, double t, const std::string& kind)
{
    tt::Hit h;
    h.s = s;
    h.t = t;
    if (kind == "roll") h.roll = 1;
    else if (kind == "triplet") h.sub = 2;
    else if (kind == "reverse") h.rev = true;
    else if (kind == "stutter") h.rat = 3;
    return h;
}

struct HitCase
{
    int steps, s;
    double frac;        // where inside its cell the hit really is, in cells (t = (s + frac) * sd)
    const char* kind;
    double expected;    // the page's hitX
};

// Generated from the JS formula (sd = 0.125).
const HitCase kHitCases[] {
    { 16, 0, 0, "normal", 77.000000000000000 },
    { 16, 3, 0.5, "normal", 328.12500000000000 },
    { 16, 15, 0.9, "normal", 1217.5000000000000 },
    { 16, 5, -0.2, "normal", 435.75000000000000 },
    { 16, 7, 1.0 / 3.0, "normal", 603.16666666666663 },
    { 16, 0, 0, "roll", 77.000000000000000 },
    { 16, 3, 0.5, "roll", 328.12500000000000 },
    { 16, 15, 0.9, "roll", 1217.8250000000000 },
    { 16, 5, -0.2, "roll", 435.75000000000000 },
    { 16, 7, 1.0 / 3.0, "roll", 603.16666666666663 },
    { 16, 0, 0, "triplet", 77.000000000000000 },
    { 16, 3, 0.5, "triplet", 328.12500000000000 },
    { 16, 15, 0.9, "triplet", 1217.8250000000000 },
    { 16, 5, -0.2, "triplet", 435.75000000000000 },
    { 16, 7, 1.0 / 3.0, "triplet", 603.16666666666663 },
    { 16, 0, 0, "reverse", 77.000000000000000 },
    { 16, 3, 0.5, "reverse", 328.12500000000000 },
    { 16, 15, 0.9, "reverse", 1215.5000000000000 },
    { 16, 5, -0.2, "reverse", 435.75000000000000 },
    { 16, 7, 1.0 / 3.0, "reverse", 603.16666666666663 },
    { 16, 0, 0, "stutter", 77.000000000000000 },
    { 16, 3, 0.5, "stutter", 328.12500000000000 },
    { 16, 15, 0.9, "stutter", 1213.5000000000000 },
    { 16, 5, -0.2, "stutter", 435.75000000000000 },
    { 16, 7, 1.0 / 3.0, "stutter", 603.16666666666663 },
    { 32, 0, 0, "normal", 77.000000000000000 },
    { 32, 3, 0.5, "normal", 202.56250000000000 },
    { 32, 31, 0.9, "normal", 1217.5000000000000 },
    { 32, 5, -0.2, "normal", 256.37500000000000 },
    { 32, 7, 1.0 / 3.0, "normal", 340.08333333333331 },
    { 32, 0, 0, "roll", 77.000000000000000 },
    { 32, 3, 0.5, "roll", 202.56250000000000 },
    { 32, 31, 0.9, "roll", 1219.9000000000001 },
    { 32, 5, -0.2, "roll", 256.37500000000000 },
    { 32, 7, 1.0 / 3.0, "roll", 340.08333333333331 },
    { 32, 0, 0, "triplet", 77.000000000000000 },
    { 32, 3, 0.5, "triplet", 202.56250000000000 },
    { 32, 31, 0.9, "triplet", 1218.9000000000001 },
    { 32, 5, -0.2, "triplet", 256.37500000000000 },
    { 32, 7, 1.0 / 3.0, "triplet", 340.08333333333331 },
    { 32, 0, 0, "reverse", 77.000000000000000 },
    { 32, 3, 0.5, "reverse", 202.56250000000000 },
    { 32, 31, 0.9, "reverse", 1215.5000000000000 },
    { 32, 5, -0.2, "reverse", 256.37500000000000 },
    { 32, 7, 1.0 / 3.0, "reverse", 340.08333333333331 },
    { 32, 0, 0, "stutter", 77.000000000000000 },
    { 32, 3, 0.5, "stutter", 202.56250000000000 },
    { 32, 31, 0.9, "stutter", 1213.5000000000000 },
    { 32, 5, -0.2, "stutter", 256.37500000000000 },
    { 32, 7, 1.0 / 3.0, "stutter", 340.08333333333331 },
    { 64, 0, 0, "normal", 77.000000000000000 },
    { 64, 3, 0.5, "normal", 139.78125000000000 },
    { 64, 63, 0.9, "normal", 1217.5000000000000 },
    { 64, 5, -0.2, "normal", 166.68750000000000 },
    { 64, 7, 1.0 / 3.0, "normal", 208.54166666666666 },
    { 64, 0, 0, "roll", 77.000000000000000 },
    { 64, 3, 0.5, "roll", 139.78125000000000 },
    { 64, 63, 0.9, "roll", 1219.9000000000001 },
    { 64, 5, -0.2, "roll", 166.68750000000000 },
    { 64, 7, 1.0 / 3.0, "roll", 208.54166666666666 },
    { 64, 0, 0, "triplet", 77.000000000000000 },
    { 64, 3, 0.5, "triplet", 139.78125000000000 },
    { 64, 63, 0.9, "triplet", 1218.9000000000001 },
    { 64, 5, -0.2, "triplet", 166.68750000000000 },
    { 64, 7, 1.0 / 3.0, "triplet", 208.54166666666666 },
    { 64, 0, 0, "reverse", 77.000000000000000 },
    { 64, 3, 0.5, "reverse", 139.25000000000000 },
    { 64, 63, 0.9, "reverse", 1215.5000000000000 },
    { 64, 5, -0.2, "reverse", 166.68750000000000 },
    { 64, 7, 1.0 / 3.0, "reverse", 208.54166666666666 },
    { 64, 0, 0, "stutter", 77.000000000000000 },
    { 64, 3, 0.5, "stutter", 137.25000000000000 },
    { 64, 63, 0.9, "stutter", 1213.5000000000000 },
    { 64, 5, -0.2, "stutter", 166.68750000000000 },
    { 64, 7, 1.0 / 3.0, "stutter", 208.54166666666666 },
};
}

TEST_CASE ("stage geom: constants of the page", "[plugin][stage]")
{
    REQUIRE (st::SW == 1240);
    REQUIRE (st::SH == 392);
    REQUIRE (st::TL == 74);
    REQUIRE (st::TR == 1222);
    REQUIRE (st::TW == 1148);
    REQUIRE (st::WY0 == 44);
    REQUIRE (st::WY1 == 236);
    REQUIRE (st::LY0 == 250);
    REQUIRE (st::LH == 22);
    REQUIRE (st::AXY == 376);
    REQUIRE (st::LAST == 360);
    REQUIRE (st::stepWidth (16) == Approx (71.75));
    REQUIRE (st::stepWidth (64) == Approx (17.9375));
}

TEST_CASE ("stage geom: hit widths by kind", "[plugin][stage]")
{
    REQUIRE (st::hitWidth (makeHit (0, 0, "normal")) == 4.0);
    REQUIRE (st::hitWidth (makeHit (0, 0, "roll")) == 1.6);
    REQUIRE (st::hitWidth (makeHit (0, 0, "triplet")) == 2.6);
    REQUIRE (st::hitWidth (makeHit (0, 0, "reverse")) == 6.0);
    REQUIRE (st::hitWidth (makeHit (0, 0, "stutter")) == 8.0);
    // roll wins over everything, then sub 2, then rev, then rat > 1 (the page's order); rat 1 is a normal hit.
    tt::Hit h = makeHit (0, 0, "roll");
    h.sub = 2; h.rev = true; h.rat = 3;
    REQUIRE (st::hitWidth (h) == 1.6);
    h.roll = 0;
    REQUIRE (st::hitWidth (h) == 2.6);
    h.sub = 1;
    REQUIRE (st::hitWidth (h) == 6.0);
    h.rev = false;
    h.rat = 1;
    REQUIRE (st::hitWidth (h) == 4.0);
}

TEST_CASE ("stage geom: hitX matches the page on 16, 32 and 64 steps", "[plugin][stage]")
{
    const double sd = 0.125;
    for (const auto& c : kHitCases)
    {
        tt::Pattern p;
        p.steps = c.steps;
        p.sd = sd;
        p.dur = sd * c.steps;
        const auto h = makeHit (c.s, (c.s + c.frac) * sd, c.kind);
        INFO (c.steps << " steps, step " << c.s << ", frac " << c.frac << ", " << c.kind);
        REQUIRE (st::hitX (h, p) == Approx (c.expected).margin (1e-9).epsilon (1e-12));
    }
}

TEST_CASE ("stage geom: hitX stays inside its cell", "[plugin][stage]")
{
    for (const int steps : { 16, 32, 64 })
        for (const char* kind : { "normal", "roll", "triplet", "reverse", "stutter" })
            for (int s = 0; s < steps; ++s)
                for (const double frac : { -1.0, 0.0, 0.3, 0.99, 3.0 })
                {
                    const double sd = 0.1;
                    const auto h = makeHit (s, (s + frac) * sd, kind);
                    const double x = st::hitX (s, h.t, sd, steps, h.roll, h.sub, h.rev, h.rat);
                    const double left = st::stepX (s, steps), sw = st::stepWidth (steps);
                    INFO (steps << " " << s << " " << kind << " " << frac);
                    REQUIRE (x >= left + st::HIT_IN - 1e-9);                                       // never left of the start
                    REQUIRE (x + st::hitWidth (h) <= left + sw + 1e-9);                            // never out of the cell
                }
}

TEST_CASE ("stage geom: a cell too narrow for the mark pins the hit to its start", "[plugin][stage]")
{
    // 256 steps: the cell is 4.48 px, a stutter mark (8 px) does not fit: the range collapses to 0 (Math.max(0, ...)).
    const double x = st::hitX (10, 10.9 * 0.01, 0.01, 256, 0, 0, false, 3);
    REQUIRE (x == Approx (st::TL + 10 * st::stepWidth (256) + st::HIT_IN).margin (1e-9));
}

TEST_CASE ("stage geom: hitMid adds the half of the mark the page uses", "[plugin][stage]")
{
    tt::Pattern p;
    p.steps = 16;
    p.sd = 0.25;
    auto h = makeHit (2, 0.5, "normal");
    REQUIRE (st::hitMid (h, p) == Approx (st::hitX (h, p) + 2.0));
    h = makeHit (2, 0.5, "roll");
    REQUIRE (st::hitMid (h, p) == Approx (st::hitX (h, p) + 0.8));
    h = makeHit (2, 0.5, "triplet");
    REQUIRE (st::hitMid (h, p) == Approx (st::hitX (h, p) + 1.3));
    h = makeHit (2, 0.5, "reverse");
    REQUIRE (st::hitMid (h, p) == Approx (st::hitX (h, p) + 2.0));
}

TEST_CASE ("stage geom: step and lane under a point", "[plugin][stage]")
{
    for (const int steps : { 16, 32, 64 })
    {
        const double sw = st::stepWidth (steps);
        for (int s = 0; s < steps; ++s)
        {
            REQUIRE (st::stepAt (st::stepX (s, steps) + 0.001, steps) == s);
            REQUIRE (st::stepAt (st::stepX (s, steps) + sw / 2, steps) == s);
            REQUIRE (st::stepAt (st::stepX (s, steps) + sw - 0.001, steps) == s);
        }
        REQUIRE (st::stepAt (st::TL - 0.001, steps) == -1);
        REQUIRE (st::stepAt (st::TR, steps) == -1);
        REQUIRE (st::stepAt (st::TL, steps) == 0);
        REQUIRE (st::stepAt (st::TR - 0.001, steps) == steps - 1);
    }

    REQUIRE (st::laneAt (st::LY0 - 0.001) == -1);
    REQUIRE (st::laneAt (st::LY0) == 0);
    REQUIRE (st::laneAt (st::LY0 + st::LH - 0.001) == 0);
    REQUIRE (st::laneAt (st::LY0 + st::LH) == 1);
    REQUIRE (st::laneAt (st::LAST - 0.001) == 4);
    REQUIRE (st::laneAt (st::LAST) == -1);
    for (int l = 0; l < 5; ++l)
    {
        REQUIRE (st::laneAt (st::laneY (l)) == l);
        REQUIRE (st::laneAt (st::laneMidY (l)) == l);
    }

    const auto c = st::cellAt (st::TL + 3 * st::stepWidth (16) + 5, st::laneMidY (2), 16);
    REQUIRE (c);
    REQUIRE (c.lane == 2);
    REQUIRE (c.step == 3);
    REQUIRE_FALSE (c.label);
    const auto lab = st::cellAt (30, st::laneMidY (4), 16);
    REQUIRE (lab.lane == 4);
    REQUIRE (lab.label);
    REQUIRE (lab.step == -1);
    REQUIRE_FALSE (st::cellAt (st::TR + 1, st::laneMidY (0), 16));
    REQUIRE_FALSE (st::cellAt (500, st::WY0, 16));
}

TEST_CASE ("stage geom: loop fraction and curve value, both ways", "[plugin][stage]")
{
    REQUIRE (st::xToLoop (st::TL) == 0.0);
    REQUIRE (st::xToLoop (st::TR) == 1.0);
    REQUIRE (st::xToLoop (st::TL - 50) == 0.0);     // a point is clamped
    REQUIRE (st::xToLoop (st::TR + 50) == 1.0);
    REQUIRE (st::loopToX (0.0) == st::TL);
    REQUIRE (st::loopToX (1.0) == st::TR);
    REQUIRE (st::loopToX (0.5) == Approx (648.0));
    for (const double f : { 0.0, 0.125, 0.3333, 0.5, 0.875, 1.0 })
        REQUIRE (st::xToLoop (st::loopToX (f)) == Approx (f).margin (1e-12));

    REQUIRE (st::yToValue (st::WY0) == 1.0);
    REQUIRE (st::yToValue (st::WY1) == 0.0);
    REQUIRE (st::yToValue (st::WY0 - 20) == 1.0);
    REQUIRE (st::yToValue (st::WY1 + 20) == 0.0);
    REQUIRE (st::valueToY (1.0) == st::WY0);
    REQUIRE (st::valueToY (0.0) == st::WY1);
    REQUIRE (st::valueToY (0.5) == Approx (140.0));
    for (const double v : { 0.0, 0.1, 0.5, 0.77, 1.0 })
        REQUIRE (st::yToValue (st::valueToY (v)) == Approx (v).margin (1e-12));
}

TEST_CASE ("stage geom: zones of the curves and of the lanes", "[plugin][stage]")
{
    // The curve zone is WY0-8 .. WY1+8 and TL .. TR, edges included.
    REQUIRE (st::inCurveZone (st::TL, st::WY0 - 8));
    REQUIRE (st::inCurveZone (st::TR, st::WY1 + 8));
    REQUIRE_FALSE (st::inCurveZone (st::TL - 0.1, 100));
    REQUIRE_FALSE (st::inCurveZone (st::TR + 0.1, 100));
    REQUIRE_FALSE (st::inCurveZone (500, st::WY0 - 8.1));
    REQUIRE_FALSE (st::inCurveZone (500, st::WY1 + 8.1));
    REQUIRE_FALSE (st::inCurveZone (500, st::LY0 + 3));

    REQUIRE (st::inLaneZone (0, st::LY0));
    REQUIRE (st::inLaneZone (st::TR, st::LAST - 0.1));
    REQUIRE_FALSE (st::inLaneZone (st::TR + 0.1, st::LY0 + 1));
    REQUIRE_FALSE (st::inLaneZone (500, st::LAST));
    REQUIRE_FALSE (st::inLaneZone (500, st::LY0 - 0.1));
    // The two zones do not overlap.
    REQUIRE_FALSE (st::inCurveZone (500, st::LY0 + 1));
}
