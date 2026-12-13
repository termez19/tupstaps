// kind rhythm (ref/docs/rhythm.md): sourceRhythm against the prototype (dsp.js:533-569) on the slices of every case:
// null or not, bpm exact, fit and base rel 1e-9 (abs 1e-12 near zero). The input is the file the reference wrote
// (files.input), not slices made here. A case listed in tests/golden/known-diffs/rhythm.txt prints WARN instead of failing.
#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"
#include "core/rhythm.h"
#include "core/state_json.h"
#include "core/types.h"
#include "support/fixtures_grid.h"
#include "support/golden.h"

namespace g = tt::test::golden;
using tt::json::Value;
using tt::test::grid::Diffs;
using tt::test::grid::kRel9;

TEST_CASE ("golden rhythm: sourceRhythm on the slices of every case", "[golden][rhythm]")
{
    const auto cases = g::cases ("rhythm");
    if (cases.empty())
        SKIP ("no golden cases of kind rhythm");
    REQUIRE (cases.size() == 29);

    int nulls = 0, found = 0;
    for (const auto& c : cases)
    {
        const std::string id = c.str ("id");
        const Value in = g::loadJson (g::goldenDir() / c.obj ("files").str ("input"));
        const Value want = g::loadJson (g::goldenDir() / c.obj ("files").str ("result"));

        std::vector<tt::Slice> slices;
        double sr = 0;
        std::string error;
        INFO (id);
        REQUIRE (tt::test::grid::slicesFromRhythmInput (in, slices, sr, error));
        REQUIRE (slices.size() == static_cast<std::size_t> (c.obj ("params").num ("slices", -1)));

        const auto got = tt::sourceRhythm (slices, sr);
        Diffs d;
        if (want.isNull())
        {
            nulls++;
            if (got)
                d.add ("expected null (fewer than 6 events), got bpm " + std::to_string (got->bpm));
        }
        else if (!got)
        {
            d.add ("expected a rhythm, got null");
        }
        else
        {
            found++;
            d.num ("bpm", want.num ("bpm", -1), got->bpm, 0);
            d.num ("fit", want.num ("fit", -1), got->fit, kRel9);
            const Value& base = want.obj ("base");
            REQUIRE (base.size() == 5);
            for (std::size_t l = 0; l < 5; ++l)
            {
                const auto& row = base.arr (tt::kLaneNames[l]);
                REQUIRE (row.size() == 16);
                for (std::size_t p = 0; p < 16; ++p)
                    d.num (std::string ("base.") + tt::kLaneNames[l] + "[" + std::to_string (p) + "]", row[p].asNum(), got->base[l][p], kRel9);
            }
        }
        d.report ("rhythm", id);
    }
    // the reference has both kinds of result: null for syn-null5 and syn-null-off, a rhythm for the other 27
    CHECK (nulls == 2);
    CHECK (found == 27);
}
