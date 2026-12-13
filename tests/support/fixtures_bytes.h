// Helpers of the golden tests of kind bytes (header only): cases by id prefix, the compressed pattern of the midi
// cases, the kit pads and pools of the kitmap cases, byte comparison. The shared fixtures.* are not touched on purpose.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"
#include "core/midi.h"
#include "core/types.h"
#include "support/fixtures_grid.h"
#include "support/fixtures_kit.h"
#include "support/golden.h"

namespace tt::test::bytes
{

// Cases of kind bytes whose id starts with prefix (manifest order).
inline std::vector<json::Value> casesWith (const std::string& prefix)
{
    std::vector<json::Value> out;
    for (const auto& c : golden::cases ("bytes"))
        if (c.str ("id").rfind (prefix, 0) == 0)
            out.push_back (c);
    return out;
}

inline Pools loadPools (const json::Value& v)
{
    Pools out;
    for (std::size_t l = 0; l < kLanes && l < v.size(); ++l)
        for (const auto& id : v.items()[l].items())
            out[l].push_back (static_cast<int> (id.asNum()));
    return out;
}

inline std::vector<KitPad> loadKit (const json::Value& arr)
{
    std::vector<KitPad> out;
    for (const auto& k : arr.items())
    {
        KitPad p;
        p.slice = static_cast<int> (k.num ("slice"));
        p.lane = static_cast<int> (k.num ("lane"));
        p.idx = static_cast<int> (k.num ("idx"));
        p.note = static_cast<int> (k.num ("note"));
        p.name = k.str ("name");
        out.push_back (std::move (p));
    }
    return out;
}

// The pattern of a midi case in the compressed form of ref/docs/pattern.md:
// { steps, sd, dur, lanes: [ { on, rep, hits: [ [s, t, rep, forced, slice id or null, gain, rev, rat, rate, semis, roll, of, sub] ] } ] }
inline Pattern loadPattern (const json::Value& v)
{
    Pattern p;
    p.steps = static_cast<int> (v.num ("steps"));
    p.sd = v.num ("sd");
    p.dur = v.num ("dur");
    const auto& lanes = v.arr ("lanes");
    for (std::size_t l = 0; l < kLanes && l < lanes.size(); ++l)
    {
        LanePattern& lp = p.lanes[l];
        for (const auto& x : lanes[l].arr ("on"))
            lp.on.push_back (x.asNum() != 0 ? 1 : 0);
        for (const auto& x : lanes[l].arr ("rep"))
            lp.rep.push_back (x.asNum() != 0 ? 1 : 0);
        for (const auto& a : lanes[l].arr ("hits"))
        {
            const auto& f = a.items();
            Hit h;
            h.s = static_cast<int> (f[0].asNum());
            h.t = f[1].asNum();
            h.rep = f[2].asNum() != 0;
            h.forced = f[3].asNum() != 0;
            h.slice = f[4].isNull() ? -1 : static_cast<int> (f[4].asNum());
            h.gain = f[5].asNum();
            h.rev = f[6].asNum() != 0;
            h.rat = static_cast<int> (f[7].asNum());
            h.rate = f[8].asNum();
            h.semis = static_cast<int> (f[9].asNum());
            h.roll = static_cast<int> (f[10].asNum());
            h.of = static_cast<int> (f[11].asNum());
            h.sub = static_cast<int> (f[12].asNum());
            lp.hits.push_back (h);
        }
    }
    return p;
}

// Exact comparison of two byte strings: the report names the first differing offset and the sizes.
inline void expectBytes (const std::string& what, const std::vector<unsigned char>& want, const std::vector<uint8_t>& got)
{
    bool same = want.size() == got.size();
    std::size_t at = 0;
    if (same)
        for (; at < want.size(); ++at)
            if (want[at] != got[at])
            {
                same = false;
                break;
            }
    if (same)
        return;
    if (want.size() != got.size() && at == want.size())
        at = std::min (want.size(), got.size());
    char buf[200];
    std::snprintf (buf, sizeof buf, "%s: bytes differ at offset %zu (expected %zu bytes, got %zu)", what.c_str(), at, want.size(), got.size());
    FAIL_CHECK (buf);
}

}  // namespace tt::test::bytes
