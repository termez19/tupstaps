// kind export (ref/docs/export.md): the plan of the export (names of the files, live lanes, the four tiles), the text of
// the meta line and the names of the files against the prototype. All exact, no known-diffs: every case must match.
#include <cstddef>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/export_bundle.h"
#include "core/json.h"
#include "core/state_json.h"
#include "support/fixtures_grid.h"
#include "support/golden.h"

namespace g = tt::test::golden;
namespace tg = tt::test::grid;
using tt::json::Value;

namespace
{
    // the pattern of the input: hits as objects, slice = id or null (ref/docs/export.md)
    tt::Pattern patternOf (const Value& p)
    {
        tt::Pattern pat;
        pat.steps = static_cast<int> (p.num ("steps"));
        pat.sd = p.num ("sd");
        pat.dur = p.num ("dur");
        const auto& lanes = p.arr ("lanes");
        for (std::size_t l = 0; l < lanes.size() && l < tt::kLanes; ++l)
        {
            auto& lp = pat.lanes[l];
            for (const Value& v : lanes[l].arr ("on"))
                lp.on.push_back (v.asBool() ? 1 : 0);
            for (const Value& v : lanes[l].arr ("rep"))
                lp.rep.push_back (v.asBool() ? 1 : 0);
            for (const Value& hv : lanes[l].arr ("hits"))
            {
                tt::Hit h;
                h.s = static_cast<int> (hv.num ("s"));
                h.t = hv.num ("t");
                h.rep = hv.boolean ("rep");
                h.forced = hv.boolean ("forced");
                const Value* sl = hv.find ("slice");
                h.slice = (sl == nullptr || sl->isNull()) ? -1 : static_cast<int> (sl->asNum());
                h.gain = hv.num ("gain");
                h.rev = hv.boolean ("rev");
                h.rat = static_cast<int> (hv.num ("rat", 1));
                h.rate = hv.num ("rate", 1);
                h.semis = static_cast<int> (hv.num ("semis"));
                lp.hits.push_back (h);
            }
        }
        return pat;
    }

    tt::Pools poolsOf (const Value::Array& v)
    {
        tt::Pools out;
        for (std::size_t l = 0; l < tt::kLanes && l < v.size(); ++l)
            for (const Value& id : v[l].items())
                out[l].push_back (static_cast<int> (id.asNum()));
        return out;
    }

    void sameFiles (tg::Diffs& d, const std::string& what, const Value& want, const std::vector<tt::PlanFile>& got, bool withKit)
    {
        const auto& w = want.arr ("files");
        if (w.size() != got.size())
        {
            d.add (what + ": " + std::to_string (got.size()) + " files, expected " + std::to_string (w.size()));
            return;
        }
        for (std::size_t i = 0; i < w.size(); ++i)
        {
            const std::string at = what + "[" + std::to_string (i) + "]";
            d.str (at + ".name", w[i].str ("name"), got[i].name);
            if (w[i].has ("lane"))
                d.num (at + ".lane", w[i].num ("lane"), got[i].lane, 0);
            if (withKit && w[i].has ("note"))
            {
                d.num (at + ".note", w[i].num ("note"), got[i].note, 0);
                d.num (at + ".slice", w[i].num ("slice"), got[i].slice, 0);
            }
        }
        d.num (what + ".n", want.num ("n"), static_cast<double> (got.size()), 0);
    }
}

TEST_CASE ("golden export: the plan, the tiles and the meta line match the prototype", "[golden][export]")
{
    const auto list = g::cases ("export");
    if (list.empty())
        SKIP ("no golden cases of kind export");

    int ran = 0;
    for (const auto& c : list)
    {
        const std::string id = c.str ("id");
        if (id == "export-names")
            continue;
        ++ran;
        INFO ("case " << id);
        const Value in = g::loadJson (tg::caseFile (c, "input"));
        const Value res = g::loadJson (tg::caseFile (c, "result"));

        tt::State S;
        std::string err;
        REQUIRE (tt::fromJson (in.obj ("S"), S, err));
        const std::string src = in.str ("srcName");
        const auto plan = tt::exportPlan (src, S, patternOf (in.obj ("pat")), poolsOf (in.arr ("pools")));
        const Value& want = res.obj ("plan");

        tg::Diffs d;
        d.str ("base", want.str ("base"), plan.base);
        const auto& live = want.arr ("live");
        REQUIRE (live.size() == tt::kLanes);
        for (std::size_t l = 0; l < tt::kLanes; ++l)
            d.flag ("live[" + std::to_string (l) + "]", live[l].asBool(), plan.live[l]);
        d.str ("beat.name", want.obj ("beat").str ("name"), plan.beatName);
        d.str ("stems.name", want.obj ("stems").str ("name"), plan.stemsZipName);
        sameFiles (d, "stems", want.obj ("stems"), plan.stems, false);
        d.str ("kit.name", want.obj ("kit").str ("name"), plan.kitZipName);
        sameFiles (d, "kit", want.obj ("kit"), plan.kit, true);
        d.str ("midi.name", want.obj ("midi").str ("name"), plan.midiName);
        const auto& tiles = want.arr ("tiles");
        REQUIRE (tiles.size() == plan.tiles.size());
        for (std::size_t i = 0; i < tiles.size(); ++i)
        {
            const std::string at = "tiles[" + std::to_string (i) + "]";
            d.str (at + ".id", tiles[i].str ("id"), plan.tiles[i].id);
            d.str (at + ".file", tiles[i].str ("file"), plan.tiles[i].file);
            d.str (at + ".sub", tiles[i].str ("sub"), plan.tiles[i].sub);
        }
        d.str ("takeText", res.str ("takeText"), tt::takeText (src));
        d.str ("metaText", res.str ("metaText"), tt::metaText (S, static_cast<std::size_t> (in.num ("sliceCount"))));

        // the manifest repeats the live lanes
        const auto& pl = c.obj ("params").arr ("live");
        for (std::size_t l = 0; l < pl.size() && l < tt::kLanes; ++l)
            d.flag ("params.live[" + std::to_string (l) + "]", pl[l].asBool(), plan.live[l]);
        d.report ("export", id);
    }
    CHECK (ran == 5);
}

TEST_CASE ("golden export: names of the files (baseName, fileName, sourceName, takeText)", "[golden][export]")
{
    const auto list = g::cases ("export");
    if (list.empty())
        SKIP ("no golden cases of kind export");

    int rows = 0;
    for (const auto& c : list)
    {
        if (c.str ("id") != "export-names")
            continue;
        const Value res = g::loadJson (tg::caseFile (c, "result"));
        REQUIRE (res.size() == static_cast<std::size_t> (c.obj ("params").num ("rows")));
        tg::Diffs d;
        for (const Value& r : res.items())
        {
            const Value* file = r.find ("file");
            const std::string at = "file " + (file && ! file->isNull() ? file->asStr() : std::string ("null")) + " bpm " + std::to_string (static_cast<int> (r.num ("bpm")));
            const std::string src = (file && ! file->isNull()) ? tt::sourceName (file->asStr()) : std::string();
            d.str (at + " srcName", r.str ("srcName"), src);
            d.str (at + " baseName", r.str ("baseName"), tt::baseName (r.str ("srcName"), r.num ("bpm")));
            d.str (at + " fileName", r.str ("fileName"), tt::fileName (r.str ("srcName"), r.num ("bpm")));
            d.str (at + " takeText", r.str ("takeText"), tt::takeText (r.str ("srcName")));
            ++rows;
        }
        d.report ("export", "export-names");
    }
    CHECK (rows == 34);
}
