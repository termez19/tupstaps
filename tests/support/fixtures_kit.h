// Helpers of the golden tests of kinds kit, sounddice and bytes (header only): slices of a kit case, the variants of
// pickKit, relative comparison of numbers. The shared fixtures.* are kept as they are on purpose (other tests use them).
#pragma once

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/json.h"
#include "core/kit.h"
#include "core/state_json.h"
#include "core/types.h"
#include "support/fixtures_grid.h"
#include "support/golden.h"

namespace tt::test::kit
{

inline constexpr double kRel9 = 1e-9;

// The member of an object of any type (Value::obj only gives objects, arr only gives the items); null when missing.
inline const json::Value& member (const json::Value& o, std::string_view key)
{
    static const json::Value kNull;
    const json::Value* v = o.find (key);
    return v != nullptr ? *v : kNull;
}

inline std::vector<int> intList (const json::Value& v)
{
    std::vector<int> out;
    for (const auto& x : v.items())
        out.push_back (static_cast<int> (x.asNum()));
    return out;
}

// Rel 1e-9 on a number: equal values, or |a - b| <= 1e-9 * max(|a|, |b|).
inline void relNum (grid::Diffs& d, const std::string& what, double want, double got)
{
    if (! golden::relEq (want, got, kRel9))
        d.num (what, want, got, 0.0);
}

inline Feat loadFeat (const json::Value& f)
{
    Feat out;
    out.lowR = f.num ("lowR");
    out.centroid = f.num ("centroid");
    out.flat = f.num ("flat");
    out.conf = f.num ("conf");
    out.f0 = f.num ("f0");
    out.attack = f.num ("attack");
    out.rise = f.num ("rise");
    out.decay = f.num ("decay");
    out.dur = f.num ("dur");
    const auto& low = f.arr ("low");
    for (std::size_t i = 0; i < out.low.size() && i < low.size(); ++i)
        out.low[i] = low[i].asNum();
    const auto& nb = f.arr ("nb");
    for (std::size_t i = 0; i < out.nb.size() && i < nb.size(); ++i)
        out.nb[i] = nb[i].asNum();
    out.fresh = f.num ("fresh");
    out.lowNew = f.num ("lowNew", 1.0);
    return out;
}

// The slices of a kit case (files.slices): metadata only, no data. id is the index.
inline std::vector<Slice> loadKitSlices (const json::Value& arr)
{
    std::vector<Slice> out;
    for (const auto& s : arr.items())
    {
        Slice sl;
        sl.id = static_cast<int> (s.num ("id", static_cast<double> (out.size())));
        sl.start = static_cast<int> (s.num ("start"));
        sl.end = static_cast<int> (s.num ("end"));
        sl.strength = s.num ("strength");
        sl.pre = s.num ("pre");
        sl.autoLane = laneIndex (s.str ("auto"));
        const json::Value* cls = s.find ("cls");
        sl.cls = (cls == nullptr || cls->isNull()) ? -1 : laneIndex (cls->asStr());
        sl.off = s.boolean ("off");
        sl.fav = s.boolean ("fav");
        sl.feat = loadFeat (s.obj ("feat"));
        out.push_back (std::move (sl));
    }
    return out;
}

// A variant of pickKit as the reference describes it (params.variants.<name>): fav ids, the off id, keep.
struct Variant
{
    std::vector<int> fav;
    int off = -1;
    KeepKit keep;
    bool hasKeep = false;
};

inline Variant loadVariant (const json::Value& v)
{
    Variant out;
    out.fav = intList (member (v, "fav"));
    const json::Value* off = v.find ("off");
    if (off != nullptr && off->isNumber())
        out.off = static_cast<int> (off->asNum());
    const json::Value* keep = v.find ("keep");
    if (keep != nullptr && keep->isArray())
    {
        out.hasKeep = true;
        for (std::size_t l = 0; l < kLanes && l < keep->size(); ++l)
            if (keep->items()[l].isArray())
                out.keep[l] = intList (keep->items()[l]);
    }
    return out;
}

inline void applyVariant (std::vector<Slice>& slices, const Variant& v)
{
    for (const int id : v.fav)
        slices[static_cast<std::size_t> (id)].fav = true;
    if (v.off >= 0)
        slices[static_cast<std::size_t> (v.off)].off = true;
}

}  // namespace tt::test::kit
