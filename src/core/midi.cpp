#include "core/midi.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <set>

#include "core/jsmath.h"
#include "core/tables.h"

namespace tt
{

namespace
{
    // const KIT_HINT = { tups: 'kick', taps: 'snare', percs: 'hat', tones: 'tone', texture: 'fx' }   (dsp.js:1108)
    constexpr const char* kKitHint[kLanes] { "kick", "snare", "hat", "tone", "fx" };

    // The first UTF-16 unit of every code point of a UTF-8 text: what `Array.from(str, c => c.charCodeAt(0))` gives.
    // A broken sequence counts as U+FFFD (one per bad byte), the way a decoder replaces it.
    std::vector<uint32_t> firstUnits (std::string_view s)
    {
        std::vector<uint32_t> out;
        std::size_t i = 0;
        while (i < s.size())
        {
            const uint32_t c = static_cast<uint8_t> (s[i]);
            const std::size_t len = c < 0x80 ? 1 : (c >= 0xC2 && c < 0xE0) ? 2 : (c >= 0xE0 && c < 0xF0) ? 3 : (c >= 0xF0 && c < 0xF5) ? 4 : 0;
            uint32_t cp = 0xFFFD;
            std::size_t step = 1;
            if (len == 1)
                cp = c;
            else if (len > 1 && i + len <= s.size())
            {
                uint32_t v = c & (0xFFu >> (len + 1));
                bool ok = true;
                for (std::size_t k = 1; k < len; ++k)
                {
                    const uint32_t cc = static_cast<uint8_t> (s[i + k]);
                    ok = ok && (cc & 0xC0) == 0x80;
                    v = (v << 6) | (cc & 0x3F);
                }
                if (ok && v <= 0x10FFFF && ! (v >= 0xD800 && v < 0xE000))
                {
                    cp = v;
                    step = len;
                }
            }
            i += step;
            out.push_back (cp >= 0x10000 ? 0xD800u + ((cp - 0x10000) >> 10) : cp);
        }
        return out;
    }
} // namespace

// const noteName = n => NOTE_NAMES[n % 12] + (Math.floor(n / 12) - 2)   (dsp.js:1106)
std::string noteName (int n)
{
    const int m = ((n % 12) + 12) % 12;
    const int oct = static_cast<int> (std::floor (static_cast<double> (n) / 12.0)) - 2;
    return std::string (kNoteNames[static_cast<std::size_t> (m)]) + std::to_string (oct);
}

// (dsp.js:1109-1119)
std::vector<KitPad> kitMap (const Pools& pools, KitMode mode)
{
    std::set<int> used;
    std::vector<KitPad> out;
    for (std::size_t l = 0; l < kLanes; ++l)
        for (std::size_t j = 0; j < pools[l].size(); ++j)
        {
            int note = 0;
            bool defined = true;
            if (mode == KitMode::Gm)
            {
                if (j < kGm[l].size())
                    note = kGm[l][j];
                else
                    defined = false;                 // GM[LANES[l]][j] is undefined
            }
            else
                note = 36 + static_cast<int> (out.size());
            if (! defined || used.count (note) != 0)
            {
                note = 60;
                while (used.count (note) != 0)
                    ++note;
            }
            used.insert (note);

            KitPad p;
            p.slice = pools[l][j];
            p.lane = static_cast<int> (l);
            p.idx = static_cast<int> (out.size());
            p.note = note;
            std::string num = std::to_string (out.size() + 1);       // padStart(2, '0')
            if (num.size() < 2)
                num.insert (0, 2 - num.size(), '0');
            p.name = num + " " + std::string (kLaneNameViews[l]) + " " + kKitHint[l] + " " + noteName (note) + ".wav";
            out.push_back (std::move (p));
        }
    return out;
}

// (dsp.js:1124-1149)
MidiNotes midiNotes (const Pattern& pat, const std::vector<KitPad>& kit, int ppqIn)
{
    const int ppq = ppqIn != 0 ? ppqIn : 480;
    const double tps = static_cast<double> (ppq) / 4.0 / pat.sd;
    const double total = static_cast<double> (pat.steps * ppq) / 4.0;

    std::map<int, int> noteOf;                           // new Map(kit.map(k => [k.slice.id, k.note]))
    for (const KitPad& k : kit)
        noteOf[k.slice] = k.note;

    std::vector<MidiNote> all;
    for (std::size_t l = 0; l < kLanes; ++l)
    {
        std::vector<const Hit*> hs;                      // ln.hits.filter(h => h.slice && noteOf.has(h.slice.id))
        for (const Hit& h : pat.lanes[l].hits)
            if (h.slice >= 0 && noteOf.count (h.slice) != 0)
                hs.push_back (&h);

        for (std::size_t i = 0; i < hs.size(); ++i)
        {
            const Hit& h = *hs[i];
            const double next = i + 1 < hs.size() ? hs[i + 1]->t : hs[0]->t + pat.dur;
            const int n = h.rat > 1 ? h.rat : 1;
            const double sub = jsMin (jsMax (0.02, next - h.t), pat.sd) / n;
            for (int j = 0; j < n; ++j)
            {
                MidiNote m;
                m.tick = toI32 (jsMin (total - 1.0, jsMax (0.0, jsRound ((h.t + j * sub) * tps))));
                m.len = toI32 (jsMax (1.0, jsRound (sub * tps)));
                m.note = noteOf[h.slice];
                m.vel = toI32 (jsMax (1.0, jsMin (127.0, jsRound (h.gain * jsm::pow (0.82, j) * 127.0))));
                m.lane = static_cast<int> (l);
                m.s = h.s;
                all.push_back (m);
            }
        }
    }

    std::stable_sort (all.begin(), all.end(), [] (const MidiNote& a, const MidiNote& b)
    {
        if (a.tick != b.tick) return a.tick < b.tick;
        if (a.note != b.note) return a.note < b.note;
        return a.vel > b.vel;
    });

    MidiNotes res;
    res.ppq = ppq;
    res.total = static_cast<int> (total);
    // one note per pad at a time: the same pad twice on one tick keeps the louder, a long note ends where the next starts
    std::map<int, std::size_t> last;
    for (MidiNote n : all)
    {
        const auto it = last.find (n.note);
        if (it != last.end())
        {
            MidiNote& p = res.notes[it->second];
            if (p.tick == n.tick)
                continue;
            if (p.tick + p.len > n.tick)
                p.len = n.tick - p.tick;
        }
        n.len = std::min (n.len, res.total - n.tick);
        last[n.note] = res.notes.size();
        res.notes.push_back (n);
    }
    return res;
}

// (dsp.js:1153-1169)
std::vector<uint8_t> midiFile (const MidiNotes& m, double bpm, std::string_view name)
{
    struct Ev
    {
        int tick, order, status, note, vel;
    };
    std::vector<Ev> ev;
    for (const MidiNote& n : m.notes)
    {
        ev.push_back ({ n.tick, 1, 0x99, n.note, n.vel });
        ev.push_back ({ n.tick + n.len, 0, 0x89, n.note, 64 });
    }
    std::stable_sort (ev.begin(), ev.end(), [] (const Ev& a, const Ev& b)
    {
        if (a.tick != b.tick) return a.tick < b.tick;
        return a.order < b.order;
    });

    std::vector<uint8_t> b;
    auto vlq = [&b] (int32_t v)
    {
        std::vector<uint8_t> o { static_cast<uint8_t> (v & 127) };
        while ((v >>= 7) != 0)
            o.insert (o.begin(), static_cast<uint8_t> ((v & 127) | 128));
        b.insert (b.end(), o.begin(), o.end());
    };

    std::vector<uint8_t> nm;
    for (const uint32_t u : firstUnits (name.empty() ? std::string_view ("tupstaps") : name))
        nm.push_back (static_cast<uint8_t> (u & 127));
    if (nm.size() > 100)
        nm.resize (100);
    const int32_t us = toI32 (jsRound (60e6 / bpm));

    b.insert (b.end(), { 0, 0xff, 0x03, static_cast<uint8_t> (nm.size()) });
    b.insert (b.end(), nm.begin(), nm.end());
    b.insert (b.end(), { 0, 0xff, 0x51, 3, static_cast<uint8_t> ((us >> 16) & 255), static_cast<uint8_t> ((us >> 8) & 255),
                         static_cast<uint8_t> (us & 255) });
    b.insert (b.end(), { 0, 0xff, 0x58, 4, 4, 2, 24, 8 });
    int at = 0;
    for (const Ev& e : ev)
    {
        vlq (e.tick - at);
        at = e.tick;
        b.push_back (static_cast<uint8_t> (e.status));
        b.push_back (static_cast<uint8_t> (e.note));
        b.push_back (static_cast<uint8_t> (e.vel));
    }
    vlq (std::max (0, m.total - at));
    b.insert (b.end(), { 0xff, 0x2f, 0 });

    std::vector<uint8_t> out;
    out.reserve (22 + b.size());
    auto be32 = [&out] (uint32_t v)
    {
        for (int s = 24; s >= 0; s -= 8)
            out.push_back (static_cast<uint8_t> ((v >> s) & 255));
    };
    auto be16 = [&out] (uint32_t v)
    {
        out.push_back (static_cast<uint8_t> ((v >> 8) & 255));
        out.push_back (static_cast<uint8_t> (v & 255));
    };
    out.insert (out.end(), { 0x4d, 0x54, 0x68, 0x64 });
    be32 (6);
    be16 (0);
    be16 (1);
    be16 (static_cast<uint32_t> (m.ppq));
    out.insert (out.end(), { 0x4d, 0x54, 0x72, 0x6b });
    be32 (static_cast<uint32_t> (b.size()));
    out.insert (out.end(), b.begin(), b.end());
    return out;
}

} // namespace tt
