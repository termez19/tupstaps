// kind render (ref/docs/render.md): renderStems, mix (fast and full), laneStems, renderHit, tilt, room and playInto
// against the prototype. The input of every case is what the reference wrote (S, pattern, slices), not something made here.
// Audio: maxAbs <= 1e-5 and residual <= -100 dB, the length exactly. peak, laneGain: rel 1e-6.
// A case listed in tests/golden/known-diffs/render.txt prints WARN instead of failing.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/jsmath.h"
#include "core/render.h"
#include "core/state_json.h"
#include "support/fixtures.h"
#include "support/golden.h"

namespace g = tt::test::golden;
using tt::json::Value;

namespace
{
    constexpr double kPeakRel = 1e-6;

    bool startsWith (const std::string& s, const char* prefix) { return s.rfind (prefix, 0) == 0; }

    // Collects the differences of one case; report() decides between FAIL and WARN (known diff).
    struct Diffs
    {
        std::vector<std::string> lines;
        std::size_t total = 0;

        void add (const std::string& line)
        {
            total++;
            if (lines.size() < 25)
                lines.push_back (line);
        }

        void audio (const std::string& what, const std::vector<float>& ref, const std::vector<float>& got)
        {
            const g::Result r = g::compareAudio (ref, got);
            if (r.pass)
                return;
            std::ostringstream o;
            if (r.lengthMismatch)
                o << what << ": length " << got.size() << ", expected " << ref.size();
            else
                o << what << ": maxAbs " << r.maxAbs << ", residual " << r.residualDb << " dB, first bad sample " << r.firstBadIndex;
            add (o.str());
        }

        void number (const std::string& what, double want, double got)
        {
            if (g::relEq (want, got, kPeakRel))
                return;
            std::ostringstream o;
            o.precision (17);
            o << what << ": expected " << want << ", got " << got;
            add (o.str());
        }

        std::string text() const
        {
            std::string s;
            for (const auto& l : lines)
                s += "\n  " + l;
            if (total > lines.size())
                s += "\n  ... " + std::to_string (total - lines.size()) + " more";
            return s;
        }
    };

    void report (const std::string& id, const Diffs& d)
    {
        if (d.total == 0)
            return;
        if (g::isKnownDiff ("render", id))
        {
            WARN ("known diff " << id << ": " << d.total << " differences" << d.text());
            std::printf ("WARN known-diff render %s\n", id.c_str());
            return;
        }
        FAIL ("case " << id << ": " << d.total << " differences" << d.text());
    }

    // The slices of a case, loaded once per slicesFrom file.
    const std::vector<tt::Slice>& slicesOf (const Value& c)
    {
        static std::map<std::string, std::vector<tt::Slice>> cache;
        const std::string key = c.obj ("files").str ("slicesFrom");
        auto it = cache.find (key);
        if (it == cache.end())
            it = cache.emplace (key, tt::test::loadSlices (c)).first;
        return it->second;
    }

    // `pattern` of the input in the compressed format of ref/docs/pattern.md.
    tt::Pattern patternOf (const Value& p)
    {
        tt::Pattern pat;
        pat.steps = static_cast<int> (p.num ("steps"));
        pat.sd = p.num ("sd");
        pat.dur = p.num ("dur");
        const auto& lanes = p.arr ("lanes");
        for (std::size_t l = 0; l < lanes.size() && l < tt::kLanes; l++)
        {
            auto& lp = pat.lanes[l];
            for (const Value& v : lanes[l].arr ("on"))
                lp.on.push_back (static_cast<uint8_t> (v.asNum()));
            for (const Value& v : lanes[l].arr ("rep"))
                lp.rep.push_back (static_cast<uint8_t> (v.asNum()));
            for (const Value& hv : lanes[l].arr ("hits"))
            {
                const auto& a = hv.items();
                REQUIRE (a.size() == 13);
                tt::Hit h;
                h.s = static_cast<int> (a[0].asNum());
                h.t = a[1].asNum();
                h.rep = a[2].asNum() != 0;
                h.forced = a[3].asNum() != 0;
                h.slice = a[4].isNull() ? -1 : static_cast<int> (a[4].asNum());
                h.gain = a[5].asNum();
                h.rev = a[6].asNum() != 0;
                h.rat = static_cast<int> (a[7].asNum());
                h.rate = a[8].asNum();
                h.semis = static_cast<int> (a[9].asNum());
                h.roll = static_cast<int> (a[10].asNum());
                h.of = static_cast<int> (a[11].asNum());
                h.sub = static_cast<int> (a[12].asNum());
                lp.hits.push_back (h);
            }
        }
        return pat;
    }

    // n lanes of N samples one after another -> Stems.
    tt::Stems splitStems (const std::vector<float>& all, std::size_t N)
    {
        tt::Stems s;
        for (std::size_t l = 0; l < tt::kLanes; l++)
            if (all.size() >= (l + 1) * N)
                s[l].assign (all.begin() + static_cast<std::ptrdiff_t> (l * N), all.begin() + static_cast<std::ptrdiff_t> ((l + 1) * N));
        return s;
    }

    bool isStemCase (const std::string& id)
    {
        return startsWith (id, "render-") && ! startsWith (id, "render-hit") && ! startsWith (id, "render-tilt-") &&
               ! startsWith (id, "render-room-") && id != "render-playinto";
    }
}

TEST_CASE ("golden render: stems, mix and laneStems match the prototype", "[golden][render]")
{
    const auto list = g::cases ("render");
    if (list.empty())
        SKIP ("no golden cases of kind render");

    int ran = 0;
    for (const auto& c : list)
    {
        const std::string id = c.str ("id");
        if (! isStemCase (id))
            continue;
        ran++;
        INFO ("case " << id);
        const auto& files = c.obj ("files");
        const Value in = g::loadJson (files.str ("input"));
        const Value ref = g::loadJson (files.str ("result"));
        const double sr = in.num ("sr");
        const std::size_t N = static_cast<std::size_t> (ref.num ("N"));

        tt::State S;
        std::string err;
        REQUIRE (tt::fromJson (in.obj ("S"), S, err));
        const tt::Pattern pat = patternOf (in.obj ("pattern"));
        const auto& slices = slicesOf (c);

        const std::vector<float> refStemsAll = g::loadF32 (g::goldenDir() / files.str ("stems"));
        const std::vector<float> refMixFast = g::loadF32 (g::goldenDir() / files.str ("mixFast"));
        const std::vector<float> refMix = g::loadF32 (g::goldenDir() / files.str ("mix"));
        const std::vector<float> refLaneAll = g::loadF32 (g::goldenDir() / files.str ("laneStems"));
        REQUIRE (refStemsAll.size() == N * tt::kLanes);
        REQUIRE (refLaneAll.size() == N * tt::kLanes);
        const tt::Stems refStems = splitStems (refStemsAll, N);

        Diffs d;
        // renderStems from the input
        const tt::Stems stems = tt::renderStems (pat, sr, S, slices);
        for (std::size_t l = 0; l < tt::kLanes; l++)
            d.audio ("stem " + std::to_string (l), refStems[l], stems[l]);

        // mix and laneStems from the recorded stems (they are Float32 in the reference too)
        const tt::MixResult fast = tt::mix (refStems, S, sr, true);
        const tt::MixResult full = tt::mix (refStems, S, sr, false);
        d.audio ("mixFast", refMixFast, fast.out);
        d.audio ("mix", refMix, full.out);
        d.number ("peakFast", ref.num ("peakFast"), fast.peak);
        d.number ("peak", ref.num ("peak"), full.peak);
        const tt::LaneStemsResult lanes = tt::laneStems (refStems, S, sr);
        for (std::size_t l = 0; l < tt::kLanes; l++)
            d.audio ("laneStems " + std::to_string (l),
                     std::vector<float> (refLaneAll.begin() + static_cast<std::ptrdiff_t> (l * N), refLaneAll.begin() + static_cast<std::ptrdiff_t> ((l + 1) * N)),
                     lanes.stems[l]);
        d.number ("laneGain", ref.num ("laneGain"), lanes.gain);

        // the whole chain from the input: the mix of our own stems
        d.audio ("mix of own stems", refMix, tt::mix (stems, S, sr, false).out);

        // without dirt the unmuted laneStems add up to the mix (dsp.js:1070-1072)
        if (! (S.dirt.amt > 0))
        {
            std::vector<float> sum (N, 0.0f);
            for (std::size_t l = 0; l < tt::kLanes; l++)
                if (! S.lanes[l].mute)
                    for (std::size_t i = 0; i < N; i++)
                        sum[i] = tt::f32 (static_cast<double> (sum[i]) + static_cast<double> (lanes.stems[l][i]));
            d.audio ("sum of laneStems against the mix", full.out, sum);
        }
        report (id, d);
    }
    if (ran == 0)
        SKIP ("no stem cases of kind render");
    CHECK (ran == 14);
}

TEST_CASE ("golden render: renderHit matches the prototype", "[golden][render]")
{
    const auto list = g::cases ("render");
    int ran = 0;
    for (const auto& c : list)
    {
        const std::string id = c.str ("id");
        if (! startsWith (id, "render-hit"))
            continue;
        ran++;
        INFO ("case " << id);
        const auto& files = c.obj ("files");
        const Value in = g::loadJson (files.str ("input"));
        const auto& slices = slicesOf (c);
        const int sliceId = static_cast<int> (in.num ("slice"));
        REQUIRE (sliceId >= 0);
        REQUIRE (static_cast<std::size_t> (sliceId) < slices.size());
        tt::Snd snd;  // NEUTRAL when `snd` is null
        if (const Value* sv = in.find ("snd"); sv != nullptr && sv->isObject())
        {
            snd.pitch = sv->num ("pitch");
            snd.decay = sv->num ("decay", 1);
            snd.tone = sv->num ("tone");
            snd.space = sv->num ("space");
        }
        Diffs d;
        d.audio ("hit", g::loadF32 (g::goldenDir() / files.str ("result")),
                 tt::renderHit (slices[static_cast<std::size_t> (sliceId)], snd, in.num ("sr")));
        report (id, d);
    }
    if (ran == 0)
        SKIP ("no renderHit cases");
}

TEST_CASE ("golden render: tilt and room match the prototype", "[golden][render]")
{
    const auto list = g::cases ("render");
    int ran = 0;
    for (const auto& c : list)
    {
        const std::string id = c.str ("id");
        const bool isTilt = startsWith (id, "render-tilt-"), isRoom = startsWith (id, "render-room-");
        if (! isTilt && ! isRoom)
            continue;
        ran++;
        INFO ("case " << id);
        const auto& files = c.obj ("files");
        const auto& params = c.obj ("params");
        std::vector<float> x = g::loadF32 (g::goldenDir() / files.str ("input"));
        REQUIRE (static_cast<double> (x.size()) == params.num ("length"));
        const std::vector<float> want = g::loadF32 (g::goldenDir() / files.str ("result"));
        Diffs d;
        if (isTilt)
        {
            tt::tilt (x, params.num ("t"), params.num ("sr"));
            d.audio ("tilt", want, x);
        }
        else
            d.audio ("room", want, tt::room (x, params.num ("sr")));
        report (id, d);
    }
    if (ran == 0)
        SKIP ("no tilt or room cases");
}

TEST_CASE ("golden render: playInto matches the prototype", "[golden][render]")
{
    const auto list = g::cases ("render");
    int ran = 0;
    for (const auto& c : list)
    {
        const std::string id = c.str ("id");
        if (id != "render-playinto")
            continue;
        ran++;
        INFO ("case " << id);
        const auto& files = c.obj ("files");
        const Value in = g::loadJson (files.str ("input"));
        const std::vector<float> data = g::loadF32 (g::goldenDir() / files.str ("data"));
        const std::vector<float> want = g::loadF32 (g::goldenDir() / files.str ("result"));
        const std::size_t ring = static_cast<std::size_t> (in.num ("ring"));
        const auto& calls = in.arr ("calls");
        REQUIRE (want.size() == ring * calls.size());

        std::vector<float> buf (ring, 0.0f);
        Diffs d;
        for (std::size_t k = 0; k < calls.size(); k++)
        {
            const Value& call = calls[k];
            const Value* fade = call.find ("fade");
            tt::playInto (buf, data, call.num ("rate"), call.num ("start"), call.num ("maxLen"), call.num ("g"),
                          fade != nullptr && fade->isNumber() ? fade->asNum() : 0.0);
            d.audio ("call " + std::to_string (k),
                     std::vector<float> (want.begin() + static_cast<std::ptrdiff_t> (k * ring), want.begin() + static_cast<std::ptrdiff_t> ((k + 1) * ring)),
                     buf);
        }
        report (id, d);
    }
    if (ran == 0)
        SKIP ("no playInto case");
}
