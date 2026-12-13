#include "core/export_bundle.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include "core/jsmath.h"
#include "core/midi.h"
#include "core/render.h"
#include "core/state_json.h"

namespace tt
{

namespace
{
    constexpr std::string_view kDot = "\xC2\xB7";  // U+00B7, the middle dot of the tiles

    bool isAlnum (char c) noexcept
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    }

    // String(n) of JS for the numbers that can be a tempo: integers without a point, others the shortest digits.
    std::string jsNumber (double v)
    {
        if (v != v)
            return "NaN";
        if (std::isinf (v))
            return v < 0 ? "-Infinity" : "Infinity";
        if (v == 0)
            return "0";
        // the shortest digits that read back as the same double
        char buf[64];
        int p = 1;
        for (; p <= 17; ++p)
        {
            std::snprintf (buf, sizeof buf, "%.*e", p - 1, v);
            if (std::strtod (buf, nullptr) == v)
                break;
        }
        std::snprintf (buf, sizeof buf, "%.*e", std::min (p, 17) - 1, v);
        std::string m (buf);                                     // d.ddde+XX
        const std::size_t ePos = m.find ('e');
        const int e = std::atoi (m.c_str() + ePos + 1);
        const bool neg = m[0] == '-';
        std::string digits;
        for (std::size_t i = neg ? 1 : 0; i < ePos; ++i)
            if (m[i] != '.')
                digits += m[i];
        const int n = static_cast<int> (digits.size());
        std::string out;
        if (e >= n - 1 && e < 21)
            out = digits + std::string (static_cast<std::size_t> (e - (n - 1)), '0');
        else if (e >= 0 && e < 21)
            out = digits.substr (0, static_cast<std::size_t> (e) + 1) + "." + digits.substr (static_cast<std::size_t> (e) + 1);
        else if (e < 0 && e >= -6)
            out = "0." + std::string (static_cast<std::size_t> (-e - 1), '0') + digits;
        else
            out = m;                                             // exponent form: not a tempo
        return neg ? "-" + out : out;
    }

    // n.toFixed(2): the exact decimal value of the double, a tie rounds up (printf would round it to even).
    std::string toFixed2 (double v)
    {
        char buf[600];
        std::snprintf (buf, sizeof buf, "%.80f", std::fabs (v));
        std::string s (buf);
        const std::size_t dot = s.find ('.');
        const bool up = s[dot + 3] >= '5';
        s.erase (dot + 3);
        if (up)
        {
            std::size_t i = s.size();
            while (i-- > 0)
            {
                if (s[i] == '.')
                    continue;
                if (s[i] == '9')
                    s[i] = '0';
                else
                {
                    s[i]++;
                    break;
                }
                if (i == 0)
                {
                    s.insert (s.begin(), '1');
                    break;
                }
            }
        }
        const bool neg = v < 0 && s.find_first_not_of ("0.") != std::string::npos;
        return neg ? "-" + s : s;
    }

    // plural(n, w) of index.html:1008
    std::string plural (long n, const char* w)
    {
        return std::to_string (n) + " " + w + (n == 1 ? "" : "s");
    }

    std::string stemName (const std::string& base, int lane)
    {
        return base + "-" + std::to_string (lane + 1) + "-" + kLaneNames[static_cast<std::size_t> (lane)] + ".wav";
    }
}

// index.html:1587
std::string sourceName (std::string_view f)
{
    const std::size_t p = f.rfind ('.');
    if (p == std::string_view::npos || p + 1 >= f.size())
        return std::string (f);
    return std::string (f.substr (0, p));
}

// index.html:969
std::string baseName (std::string_view srcName, double bpm)
{
    const std::string_view src = srcName.empty() ? std::string_view ("beat") : srcName;
    std::string slug;
    bool run = false;
    for (const char c : src)
    {
        if (isAlnum (c))
        {
            if (run)
                slug += '-';
            run = false;
            slug += static_cast<char> (c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        }
        else
            run = true;
    }
    if (run)
        slug += '-';
    // .replace(/^-+|-+$/g, '')
    const std::size_t a = slug.find_first_not_of ('-');
    slug = a == std::string::npos ? std::string() : slug.substr (a, slug.find_last_not_of ('-') - a + 1);
    return "tupstaps-" + slug + "-" + jsNumber (bpm) + "bpm";
}

// index.html:970
std::string fileName (std::string_view srcName, double bpm)
{
    return baseName (srcName, bpm) + ".wav";
}

// index.html:1055
std::string takeText (std::string_view srcName)
{
    return srcName.empty() ? std::string ("tupstaps") : std::string (srcName);
}

// index.html:1056
std::string metaText (const State& S, std::size_t sliceCount)
{
    return jsNumber (S.bpm) + " bpm " + std::string (kDot) + " " + std::to_string (S.bars) + " bar" + (S.bars > 1 ? "s" : "") +
           " " + std::string (kDot) + " " + std::to_string (sliceCount) + " hits";
}

// index.html:987-995, 1009-1018
ExportPlan exportPlan (std::string_view srcName, const State& S, const Pattern& pat, const Pools& pools)
{
    ExportPlan plan;
    plan.base = baseName (srcName, S.bpm);
    const auto kit = kitMap (pools, KitMode::Pads);

    int laneCount = 0;
    for (int l = 0; l < kLanes; ++l)
    {
        const auto i = static_cast<std::size_t> (l);
        plan.live[i] = ! pools[i].empty() && ! pat.lanes[i].hits.empty();
        if (plan.live[i] && ! S.lanes[i].mute)
        {
            PlanFile f;
            f.name = stemName (plan.base, l);
            f.lane = l;
            plan.stems.push_back (std::move (f));
            ++laneCount;
        }
    }
    for (const KitPad& k : kit)
    {
        PlanFile f;
        f.name = k.name;
        f.lane = k.lane;
        f.note = k.note;
        f.slice = k.slice;
        plan.kit.push_back (std::move (f));
    }
    plan.midiName = plan.base + ".mid";
    plan.kit.push_back (PlanFile { plan.midiName });
    plan.beatName = plan.base + ".wav";
    plan.stemsZipName = plan.base + "-stems.zip";
    plan.kitZipName = plan.base + "-kit.zip";
    plan.notes = static_cast<int> (midiNotes (pat, kit).notes.size());

    const std::string dot (kDot);
    plan.tiles[0] = { "wav", plan.beatName, plural (S.bars, "bar") + " " + dot + " " + toFixed2 (pat.dur) + " s" };
    plan.tiles[1] = { "stems", plan.stemsZipName, plural (laneCount, "lane") + " " + dot + " zip" };
    plan.tiles[2] = { "kit", plan.kitZipName, plural (static_cast<long> (kit.size()), "hit") + " + mid" };
    plan.tiles[3] = { "midi", plan.midiName, plural (plan.notes, "note") };
    return plan;
}

// index.html:980-981: the full quality mix; a fast one is made again with room
ExportFile beatWav (std::string_view srcName, const State& S, const Products& P, double sr)
{
    ExportFile f;
    f.name = fileName (srcName, S.bpm);
    const auto rate = static_cast<uint32_t> (sr);
    if (P.fast && P.stems != nullptr)
        f.bytes = wav24 (mix (*P.stems, S, sr, false).out, rate);
    else if (P.mix != nullptr)
        f.bytes = wav24 (*P.mix, rate);
    return f;
}

// index.html:985-986, 989
std::vector<ExportFile> stemFiles (std::string_view srcName, const State& S, const Products& P, double sr)
{
    std::vector<ExportFile> out;
    if (P.stems == nullptr)
        return out;
    const std::string base = baseName (srcName, S.bpm);
    const LaneStemsResult ls = laneStems (*P.stems, S, sr);
    for (int l = 0; l < kLanes; ++l)
    {
        const auto i = static_cast<std::size_t> (l);
        if (P.pools[i].empty() || P.pat.lanes[i].hits.empty() || S.lanes[i].mute)
            continue;
        out.push_back ({ stemName (base, l), wav24 (ls.stems[i], static_cast<uint32_t> (sr)) });
    }
    return out;
}

// index.html:990
ExportFile midiBytes (std::string_view srcName, const State& S, const Products& P)
{
    const std::string base = baseName (srcName, S.bpm);
    const auto kit = kitMap (P.pools, KitMode::Pads);
    return { base + ".mid", midiFile (midiNotes (P.pat, kit), S.bpm, base) };
}

// index.html:991, 994
std::vector<ExportFile> kitFiles (std::string_view srcName, const State& S, const Products& P,
                                  std::span<const Slice> slices, double sr)
{
    std::vector<ExportFile> out;
    for (const KitPad& k : kitMap (P.pools, KitMode::Pads))
    {
        if (k.slice < 0 || static_cast<std::size_t> (k.slice) >= slices.size())
            continue;
        const auto hit = renderHit (slices[static_cast<std::size_t> (k.slice)], S.snd[static_cast<std::size_t> (k.lane)], sr);
        out.push_back ({ k.name, wav24 (hit, static_cast<uint32_t> (sr)) });
    }
    out.push_back (midiBytes (srcName, S, P));
    return out;
}

// index.html:993
ExportFile zipOf (std::string_view tag, std::string_view srcName, const State& S, std::span<const ExportFile> files,
                  const ZipDate& when)
{
    std::vector<ZipFile> zf;
    zf.reserve (files.size());
    for (const ExportFile& f : files)
        zf.push_back ({ f.name, f.bytes });
    return { baseName (srcName, S.bpm) + "-" + std::string (tag) + ".zip", zipStore (zf, when) };
}

ExportFile stemsZip (std::string_view srcName, const State& S, const Products& P, double sr, const ZipDate& when)
{
    const auto files = stemFiles (srcName, S, P, sr);
    return zipOf ("stems", srcName, S, files, when);
}

ExportFile kitZip (std::string_view srcName, const State& S, const Products& P, std::span<const Slice> slices, double sr,
                   const ZipDate& when)
{
    const auto files = kitFiles (srcName, S, P, slices, sr);
    return zipOf ("kit", srcName, S, files, when);
}

} // namespace tt
