// kinds kit and sounddice (ref/docs/kit.md): scoreSlices (rel 1e-9), pickKit and pools (exact) on the slices the
// reference wrote (not on slices analysed here), soundDice (exact, decay rel 1e-9). A pick that differs and is listed in
// tests/golden/known-diffs/kit.txt as "<case id>/s<seed>-k<kitSize>-<variant>" (or the bare case id for the whole
// case) prints WARN instead of failing.
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"
#include "core/kit.h"
#include "core/rng.h"
#include "core/state.h"
#include "core/types.h"
#include "support/fixtures_grid.h"
#include "support/fixtures_kit.h"
#include "support/golden.h"

namespace g = tt::test::golden;
using tt::json::Value;
using tt::test::grid::Diffs;
using tt::test::grid::caseFile;
namespace tk = tt::test::kit;

namespace
{
    std::string idsText (const std::vector<int>& v)
    {
        std::string s = "[";
        for (std::size_t i = 0; i < v.size(); ++i)
            s += (i ? "," : "") + std::to_string (v[i]);
        return s + "]";
    }

    void comparePools (Diffs& d, const std::string& what, const Value::Array& want, const tt::Pools& got)
    {
        REQUIRE (want.size() == tt::kLanes);
        for (std::size_t l = 0; l < tt::kLanes; ++l)
        {
            const auto w = tk::intList (want[l]);
            if (w != got[l])
                d.add (what + " lane " + std::to_string (l) + ": expected " + idsText (w) + ", got " + idsText (got[l]));
        }
    }
}

TEST_CASE ("golden kit: scoreSlices and pickKit on the slices of the reference", "[golden][kit]")
{
    const auto cases = g::cases ("kit");
    if (cases.empty())
        SKIP ("no golden cases of kind kit");
    REQUIRE (cases.size() == 15);

    std::size_t picks = 0;
    for (const auto& c : cases)
    {
        const std::string id = c.str ("id");
        const auto slices = tk::loadKitSlices (g::loadJson (caseFile (c, "slices")));
        const Value res = g::loadJson (caseFile (c, "result"));
        REQUIRE (slices.size() == static_cast<std::size_t> (c.obj ("params").num ("slices")));

        // scoreSlices: fv and score, rel 1e-9
        {
            auto s = slices;
            tt::scoreSlices (s);
            Diffs d;
            const auto& want = res.arr ("score");
            REQUIRE (want.size() == s.size());
            for (std::size_t i = 0; i < s.size(); ++i)
            {
                const std::string at = id + " slice " + std::to_string (i);
                const auto& w = want[i];
                d.num (at + " id", w.num ("id"), s[i].id, 0.0);
                for (std::size_t k = 0; k < 5; ++k)
                    tk::relNum (d, at + " fv[" + std::to_string (k) + "]", w.arr ("fv")[k].asNum(), s[i].fv[k]);
                tk::relNum (d, at + " score", w.num ("score"), s[i].score);
            }
            d.report ("kit", id + "/score");
        }

        // pickKit and pools: exact
        const Value& variants = c.obj ("params").obj ("variants");
        for (const auto& p : res.arr ("picks"))
        {
            const int seed = static_cast<int> (p.num ("seed")), kitSize = static_cast<int> (p.num ("kitSize"));
            const std::string variant = p.str ("variant");
            const tk::Variant v = tk::loadVariant (variants.obj (variant));
            REQUIRE (variants.has (variant));

            auto s = slices;                                    // fresh copies for every call
            tk::applyVariant (s, v);
            tt::Rng r (static_cast<uint32_t> (seed));
            const tt::Pools kit = tt::pickKit (s, kitSize, r, v.hasKeep ? &v.keep : nullptr);

            tt::State st;
            st.kitSize = kitSize;
            st.kit = kit;
            const tt::Pools pl = tt::pools (s, st);

            const std::string key = "s" + std::to_string (seed) + "-k" + std::to_string (kitSize) + "-" + variant;
            Diffs d;
            comparePools (d, id + " " + key + " kit", p.arr ("kit"), kit);
            comparePools (d, id + " " + key + " pools", p.arr ("pools"), pl);
            if (d.total != 0 && g::isKnownDiff ("kit", id))
                WARN ("known diff (whole case) " << id);
            else
                d.report ("kit", id + "/" + key);
            ++picks;
        }
    }
    REQUIRE (picks == 15 * 5 * 3 * 4);
}

TEST_CASE ("golden sounddice: soundDice of seeds 1..8, free and with a locked lane", "[golden][sounddice]")
{
    const auto cases = g::cases ("sounddice");
    if (cases.empty())
        SKIP ("no golden cases of kind sounddice");
    REQUIRE (cases.size() == 6);

    for (const auto& c : cases)
    {
        const std::string id = c.str ("id");
        const Value in = g::loadJson (caseFile (c, "input"));
        const Value res = g::loadJson (caseFile (c, "result"));
        const double amt = in.num ("amt");

        std::array<std::optional<tt::Snd>, tt::kLanes> locked;
        bool hasLanes = false;
        const auto& lanes = in.arr ("lanes");
        for (std::size_t l = 0; l < lanes.size() && l < tt::kLanes; ++l)
            if (lanes[l].isObject())
            {
                locked[l] = tt::Snd { lanes[l].num ("pitch"), lanes[l].num ("decay"), lanes[l].num ("tone"), lanes[l].num ("space") };
                hasLanes = true;
            }

        const auto& seeds = in.arr ("seeds");
        REQUIRE (res.size() == seeds.size());
        REQUIRE (seeds.size() == 8);
        Diffs d;
        for (std::size_t i = 0; i < seeds.size(); ++i)
        {
            tt::Rng r (static_cast<uint32_t> (seeds[i].asNum()));
            const auto got = tt::soundDice (r, amt, hasLanes ? &locked : nullptr);
            const auto& want = res.items()[i];
            REQUIRE (want.size() == tt::kLanes);
            for (std::size_t l = 0; l < tt::kLanes; ++l)
            {
                const std::string at = id + " seed " + std::to_string (i + 1) + " lane " + std::to_string (l);
                const auto& w = want.items()[l];
                d.num (at + " pitch", w.num ("pitch"), got[l].pitch, 0.0);
                tk::relNum (d, at + " decay", w.num ("decay"), got[l].decay);
                d.num (at + " tone", w.num ("tone"), got[l].tone, 0.0);
                d.num (at + " space", w.num ("space"), got[l].space, 0.0);
            }
        }
        d.report ("sounddice", id);
    }
}
