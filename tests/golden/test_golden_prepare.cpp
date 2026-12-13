// kind prepare (ref/docs/prepare.md): prepareSource against prepareFile of the reference (index.html:1584-1586):
// the length and the cut flag exactly, the signal with maxAbs <= 1e-6.
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"
#include "core/source_prep.h"
#include "support/fixtures_grid.h"
#include "support/golden.h"

namespace g = tt::test::golden;
using tt::json::Value;
using tt::test::grid::Diffs;
using tt::test::grid::caseFile;

TEST_CASE ("golden prepare: a dropped file becomes the source of the reference", "[golden][prepare]")
{
    const auto cases = g::cases ("prepare");
    if (cases.empty())
        SKIP ("no golden cases of kind prepare");
    REQUIRE (cases.size() == 3);

    for (const auto& c : cases)
    {
        const std::string id = c.str ("id");
        const Value& p = c.obj ("params");
        const int channels = static_cast<int> (p.num ("channels"));
        REQUIRE (channels >= 1);
        REQUIRE (channels <= 2);

        std::vector<std::vector<float>> ch;
        for (int i = 0; i < channels; ++i)
        {
            ch.push_back (g::loadF32 (caseFile (c, i == 0 ? "ch0" : "ch1")));
            REQUIRE (ch.back().size() == static_cast<std::size_t> (p.num ("inLength")));
        }
        const std::vector<float> want = g::loadF32 (caseFile (c, "result"));
        REQUIRE (want.size() == static_cast<std::size_t> (p.num ("outLength")));

        const tt::PreparedSource got = tt::prepareSource (ch, p.num ("rate"), p.num ("sr"));

        Diffs d;
        d.num (id + " length", static_cast<double> (want.size()), static_cast<double> (got.x.size()), 0.0);
        d.flag (id + " cut", p.boolean ("cut"), got.cut);
        if (want.size() == got.x.size())
        {
            double maxAbs = 0;
            std::size_t at = 0;
            for (std::size_t i = 0; i < want.size(); ++i)
            {
                const double e = std::fabs (static_cast<double> (want[i]) - static_cast<double> (got.x[i]));
                if (! (e <= maxAbs)) { maxAbs = e; at = i; }             // a NaN counts as a difference
            }
            if (! (maxAbs <= 1e-6))
                d.add (id + " signal: maxAbs " + std::to_string (maxAbs) + " at sample " + std::to_string (at) + " (limit 1e-6)");
        }
        d.report ("prepare", id);
    }
}

TEST_CASE ("prepareSource: wrong input gives an empty source", "[prepare]")
{
    const std::vector<std::vector<float>> none;
    CHECK (tt::prepareSource (none, 44100, 48000).x.empty());
    const std::vector<std::vector<float>> one { { 0.5f, -0.25f, 0.125f } };
    CHECK (tt::prepareSource (one, 0, 48000).x.empty());
    CHECK (tt::prepareSource (one, 44100, 0).x.empty());
    CHECK (tt::prepareSource (one, -1, 48000).x.empty());
    CHECK (tt::prepareSource (one, std::nan (""), 48000).x.empty());

    // the same rate: the samples divided by the peak; a NaN reads as silence
    const std::vector<std::vector<float>> withNan { { 0.5f, std::nanf (""), -0.25f } };
    const tt::PreparedSource p = tt::prepareSource (withNan, 48000, 48000);
    REQUIRE (p.x.size() == 3);
    CHECK (p.x[0] == 1.0f);
    CHECK (p.x[1] == 0.0f);
    CHECK (p.x[2] == -0.5f);
    CHECK_FALSE (p.cut);

    // a second channel that is shorter counts as silence past its end
    const std::vector<std::vector<float>> uneven { { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f } };
    const tt::PreparedSource u = tt::prepareSource (uneven, 48000, 48000);
    REQUIRE (u.x.size() == 4);
    CHECK (u.x[0] == 1.0f);
    CHECK (u.x[1] == 0.5f);
}
