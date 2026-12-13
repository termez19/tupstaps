// Port of ref/session.mjs (the logic of proto/index.html). The order of the calls of rand() is a part of the
// reference: do not reorder statements here.
#include "core/session.h"

#include <cmath>
#include <memory>
#include <utility>

#include "core/analysis/analysis.h"
#include "core/jsmath.h"
#include "core/kit.h"
#include "core/pattern.h"
#include "core/rhythm.h"
#include "core/state.h"
#include "core/state_json.h"
#include "core/styles.h"
#include "core/tables.h"

namespace tt
{

namespace
{
    bool laneOk (int l) noexcept { return l >= 0 && l < kLanes; }

    double clampNum (double v, double lo, double hi) noexcept { return v < lo ? lo : v > hi ? hi : v; }   // index.html:273

    // A state that came from a file: every value inside the range its control has, so that nothing downstream
    // (the pattern, the render) sees a tempo of 0 or a curve without points.
    void keepInRange (State& s)
    {
        const State def = defaultState();
        s.bpm = clampNum (s.bpm, 20.0, 400.0);                      // the host's tempo may be outside 60..180
        if (s.bars != 1 && s.bars != 2 && s.bars != 4) s.bars = def.bars;
        s.swing = clampNum (s.swing, 0.0, 1.0);
        if (s.swingGrid != 8 && s.swingGrid != 16) s.swingGrid = 16;
        s.tight = clampNum (s.tight, 0.0, 1.0);
        s.sens = clampNum (s.sens, 0.0, 1.0);
        s.push = clampNum (s.push, 0.0, 2.0);
        s.skel = clampNum (s.skel, 0.0, 1.0);
        s.rolls = clampNum (s.rolls, 0.0, 1.0);
        s.kitSize = s.kitSize < 3 ? 3 : s.kitSize > 8 ? 8 : s.kitSize;
        for (auto& n : s.snd)
        {
            n.pitch = clampNum (n.pitch, -12.0, 12.0);
            n.decay = clampNum (n.decay, 0.1, 1.0);
            n.tone = clampNum (n.tone, -1.0, 1.0);
            n.space = clampNum (n.space, 0.0, 1.0);
        }
        s.tape.amt = clampNum (s.tape.amt, 0.0, 1.0);
        s.tape.rev = clampNum (s.tape.rev, 0.0, 1.0);
        s.tape.rat = clampNum (s.tape.rat, 0.0, 1.0);
        s.tape.pitch = clampNum (s.tape.pitch, 0.0, 12.0);
        s.dirt.amt = clampNum (s.dirt.amt, 0.0, 1.0);
        if (s.dirt.ch != "soft" && s.dirt.ch != "hard" && s.dirt.ch != "fold") s.dirt.ch = "soft";
        for (auto& l : s.lanes)
        {
            l.db = clampNum (l.db, -36.0, 6.0);
            l.busy = clampNum (l.busy, 0.0, 2.0);
        }
        const auto curve = [] (std::vector<CurvePt>& c, const std::vector<CurvePt>& d)
        {
            if (c.size() < 2) { c = d; return; }
            for (auto& p : c) { p.x = clampNum (p.x, 0.0, 1.0); p.y = clampNum (p.y, 0.0, 1.0); }
        };
        curve (s.curves.density, def.curves.density);
        curve (s.curves.offbeat, def.curves.offbeat);
        curve (s.curves.repeat, def.curves.repeat);
        for (auto& lane : s.forced)
            for (auto& f : lane)
                if (f != -1 && f != 0 && f != 1) f = -1;
    }

    // A whole number 0..2^32-1 of a JSON object; a missing key keeps `out`.
    bool readU32 (const json::Value& o, std::string_view key, uint32_t& out, std::string& error)
    {
        const json::Value* v = o.find (key);
        if (v == nullptr) return true;
        const double d = v->asNum (-1.0);
        if (! v->isNumber() || ! (d >= 0.0 && d <= 4294967295.0) || d != std::floor (d))
        {
            error = std::string (key) + ": a whole number 0..4294967295 expected";
            return false;
        }
        out = static_cast<uint32_t> (d);
        return true;
    }
}

Session::Session (uint32_t seed, double sr, bool hostTempo)
    : sr_ (sr), hostTempo_ (hostTempo), rand_ (seed), S_ (defaultState()), R_ (randAll (2))   // index.html:311
{
}

// index.html:275  const rnd32 = () => (Math.random() * 4294967296) >>> 0;
uint32_t Session::rnd32() noexcept
{
    return toU32 (rand() * 4294967296.0);
}

SliceFlags Session::sliceFlags (std::size_t i) const
{
    if (i >= slices_.size()) return {};
    const Slice& s = slices_[i];
    return { s.cls, s.off, s.fav };
}

// index.html:332
Tables Session::tables() const
{
    return styleTables (S_.style, rhythm());
}

// ---------------------------------------------------------------------------------------------------------------
// undo (index.html:318-327)
// ---------------------------------------------------------------------------------------------------------------

// index.html:318
Session::Snapshot Session::snapshot() const
{
    Snapshot s { S_, R_, {} };
    s.sl.reserve (slices_.size());
    for (const Slice& sl : slices_) s.sl.push_back ({ sl.cls, sl.off, sl.fav });
    return s;
}

// index.html:319
void Session::before()
{
    undo_.push_back (snapshot());
    if (undo_.size() > kUndoMax) undo_.pop_front();
    redo_.clear();
}

// index.html:320-325
void Session::restore (Snapshot&& o)
{
    S_ = std::move (o.S);
    R_ = o.R;
    // Undo of a sensitivity change: the slices are of the new cut, the snapshot is of the old one. Cut again with
    // the sens of the snapshot (the same slices as then), the flags below are theirs. Not in index.html:320-325,
    // which leaves the new slices under the old slider.
    const bool recut = hasSource_ && S_.sens != cutSens_;
    if (recut) cut();
    if (o.sl.size() == slices_.size())
        for (std::size_t i = 0; i < o.sl.size(); ++i)
        {
            slices_[i].cls = o.sl[i].cls;
            slices_[i].off = o.sl[i].off;
            slices_[i].fav = o.sl[i].fav;
        }
    if (recut) scoreSlices (slices_);                                   // what pickKit does first (dsp.js:672)
    dirtyP();
}

// index.html:326
bool Session::undo()
{
    if (undo_.empty()) return false;
    redo_.push_back (snapshot());
    Snapshot s = std::move (undo_.back());
    undo_.pop_back();
    restore (std::move (s));
    return true;
}

// index.html:327
bool Session::redo()
{
    if (redo_.empty()) return false;
    undo_.push_back (snapshot());
    Snapshot s = std::move (redo_.back());
    redo_.pop_back();
    restore (std::move (s));
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// the main view (index.html:336, :343-355)
// ---------------------------------------------------------------------------------------------------------------

void Session::flush()
{
    if (dirty_ == 0) return;
    if (dirty_ == 2 || ! M_)
    {
        SessionView v;
        v.pools = pools (slices_, S_);                                  // index.html:336
        v.pat = buildPattern (S_, R_, v.pools, tables());
        M_ = std::move (v);
    }
    if (dirty_ == 2) famDirty_ = true;
    dirty_ = 0;
}

const SessionView* Session::main()
{
    flush();
    return M_ ? &*M_ : nullptr;
}

// index.html:734  !!ln && (!!ln.on[s] || ln.hits.some(q => q.s === s))
bool Session::stepOn (int lane, int step)
{
    flush();
    if (! M_ || ! laneOk (lane) || step < 0) return false;
    const LanePattern& ln = M_->pat.lanes[static_cast<std::size_t> (lane)];
    if (static_cast<std::size_t> (step) < ln.on.size() && ln.on[static_cast<std::size_t> (step)] != 0) return true;
    for (const Hit& q : ln.hits)
        if (q.s == step) return true;
    return false;
}

// ---------------------------------------------------------------------------------------------------------------
// the stage (index.html:749-765, :1338-1348)
// ---------------------------------------------------------------------------------------------------------------

// index.html:757-765
bool Session::stepClick (int lane, int step, bool shift)
{
    flush();
    if (! M_) return false;                                             // index.html:736
    if (! laneOk (lane)) return false;
    if (! (step >= 0 && step < M_->pat.steps && step < kMaxSteps)) return false;   // index.html:647-648 (laneAt)
    int8_t& f = S_.forced[static_cast<std::size_t> (lane)][static_cast<std::size_t> (step)];
    if (shift)
    {
        if (f == -1) return false;
        before();
        f = -1;
    }
    else
    {
        before();
        f = stepOn (lane, step) ? 0 : 1;
    }
    dirtyP();
    return true;
}

void Session::toggleLock (int lane)
{
    if (! laneOk (lane)) return;
    before();
    LaneState& L = S_.lanes[static_cast<std::size_t> (lane)];
    L.lock = ! L.lock;
    dirtyP();
}

bool Session::setLock (int lane, bool on)
{
    if (! laneOk (lane) || S_.lanes[static_cast<std::size_t> (lane)].lock == on) return false;
    toggleLock (lane);
    return true;
}

// index.html:1338
void Session::toggleMute (int lane)
{
    if (! laneOk (lane)) return;
    before();
    LaneState& L = S_.lanes[static_cast<std::size_t> (lane)];
    L.mute = ! L.mute;
    dirtyM();
}

// index.html:1345
void Session::setLevel (int lane, double db)
{
    if (! laneOk (lane)) return;
    S_.lanes[static_cast<std::size_t> (lane)].db = db;
    dirtyM();
}

// index.html:1240
void Session::setBusy (int lane, double v)
{
    if (! laneOk (lane)) return;
    S_.lanes[static_cast<std::size_t> (lane)].busy = v;
    dirtyP();
}

// ---------------------------------------------------------------------------------------------------------------
// panels (index.html:1178, :1206-1215, :1222-1231)
// ---------------------------------------------------------------------------------------------------------------

// s.cls = LN[(LN.indexOf(T.classOf(s)) + 1) % LN.length]; if (s.cls === s.auto) s.cls = null;
bool Session::nextKind (int i)
{
    if (i < 0 || static_cast<std::size_t> (i) >= slices_.size()) return false;   // index.html:1176
    before();
    Slice& s = slices_[static_cast<std::size_t> (i)];
    s.cls = (classOf (s) + 1) % kLanes;
    if (s.cls == s.autoLane) s.cls = -1;
    return true;
}

// index.html:1178
bool Session::sliceKindSource (int i)
{
    if (! nextKind (i)) return false;
    dirtyP();
    return true;
}

// index.html:1206
bool Session::sliceKind (int i)
{
    if (! nextKind (i)) return false;
    repickKit (true);
    return true;
}

// index.html:1207
bool Session::sliceOff (int i)
{
    if (i < 0 || static_cast<std::size_t> (i) >= slices_.size()) return false;
    before();
    Slice& s = slices_[static_cast<std::size_t> (i)];
    s.off = ! s.off;
    if (s.off) s.fav = false;
    repickKit (true);
    return true;
}

// index.html:1210
bool Session::sliceFav (int i)
{
    if (i < 0 || static_cast<std::size_t> (i) >= slices_.size()) return false;
    before();
    Slice& s = slices_[static_cast<std::size_t> (i)];
    s.fav = ! s.fav;
    if (s.fav) s.off = false;
    repickKit (true);
    return true;
}

// index.html:1215
void Session::setKitSize (int v)
{
    before();
    S_.kitSize = v;
    repickKit (false);
}

// index.html:1222-1223
void Session::setGenre (std::string_view genre)
{
    const std::string v (genre), cur = genreOf (S_.style);
    std::vector<std::string> inG;                                       // index.html:1222
    for (const StyleDef& s : styles())
        if (s.genre == v) inG.push_back (s.name);
    if (v == "free") inG.emplace_back (kSource);
    before();
    // the page would set an undefined style for a genre without styles; there is no such chip, so nothing happens
    if (v != cur && ! inG.empty()) applyStyle (inG[0], false);
}

// index.html:1224, :1226
bool Session::setStyle (std::string_view name)
{
    if (name == kSource && ! srcRhythm_) return false;
    before();
    applyStyle (name, false);
    return true;
}

// index.html:1228, :1231. Object.keys(HATS) starts with 'free' (dsp.js:492), hats() is the rest.
void Session::hatStep (int d)
{
    std::vector<std::string> hn { "free" };
    for (const HatDef& h : hats()) hn.push_back (h.name);
    int at = -1;
    for (std::size_t i = 0; i < hn.size(); ++i)
        if (hn[i] == S_.hat) { at = static_cast<int> (i); break; }
    const int n = static_cast<int> (hn.size());
    before();
    const int next = (at + d + n) % n;                                  // may be negative as in JS: then no figure
    S_.hat = next >= 0 ? hn[static_cast<std::size_t> (next)] : std::string ("free");
    dirtyP();
}

// index.html:1230
void Session::freeSteps()
{
    before();
    S_.forced = kNoForced;
    dirtyP();
}

// ---------------------------------------------------------------------------------------------------------------
// family (index.html:1383-1416)
// ---------------------------------------------------------------------------------------------------------------

// index.html:1383-1388. A locked lane of a child is the lane of R as it is now.
void Session::makeLitter()
{
    family_.clear();
    for (std::size_t i = 0; i < kFamilySize; ++i)
    {
        RSet child;
        for (std::size_t l = 0; l < kLanes; ++l)
        {
            if (S_.lanes[l].lock) { child[l] = R_[l]; continue; }
            Rng r (rnd32());
            child[l] = randLane (r);
        }
        family_.emplace_back (child);
    }
}

// index.html:1412-1416
bool Session::takeChild (int i)
{
    if (i < 0 || static_cast<std::size_t> (i) >= family_.size() || ! family_[static_cast<std::size_t> (i)]) return false;
    before();
    R_ = *family_[static_cast<std::size_t> (i)];
    family_[static_cast<std::size_t> (i)].reset();
    dirtyP();
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// dice and nudge (index.html:1436-1487)
// ---------------------------------------------------------------------------------------------------------------

// index.html:1438-1442
void Session::repickKit (bool fresh)
{
    if (fresh) kitSeed_ = rnd32();
    KeepKit keep;
    for (std::size_t l = 0; l < kLanes; ++l)
        if (S_.lanes[l].lock && ! S_.kit[l].empty()) keep[l] = S_.kit[l];
    Rng r (kitSeed_);
    S_.kit = pickKit (std::span<Slice> (slices_), S_, r, &keep);
    dirtyP();
}

// index.html:1443-1453. hostTempo is the one addition to the prototype.
void Session::applyStyle (std::string_view nameView, bool reseed)
{
    const std::string name (nameView);                                  // nameView may be S_.style itself
    S_.style = name;
    const StyleInfo info = styleInfo (name, rhythm());
    if (! S_.tempoLock && ! hostTempo_) S_.bpm = jsRound (info.bpm[0] + rand() * (info.bpm[1] - info.bpm[0]));
    S_.swing = info.swing;
    S_.swingGrid = info.swingGrid != 0 ? info.swingGrid : 16;
    S_.curves = styleCurves (name, rhythm());
    S_.skel = rand();
    if (! S_.lanes[kPerc].lock)
    {
        const double pick = rand();
        if (! info.hats.empty()) S_.hat = info.hats[static_cast<std::size_t> (std::floor (pick * static_cast<double> (info.hats.size())))];
        S_.rolls = info.rolls;
    }
    if (reseed)
        for (std::size_t l = 0; l < kLanes; ++l)                        // lockedOr, index.html:1437
        {
            if (S_.lanes[l].lock) continue;
            Rng r (rnd32());
            R_[l] = randLane (r);
        }
    makeLitter();
    dirtyP();
}

// index.html:1454
std::string Session::genreOf (std::string_view style) const
{
    return styleInfo (style, rhythm()).genre;
}

// index.html:1456-1462
std::string Session::pickStyle (const std::string* avoid)
{
    std::vector<std::string> pool;
    for (const StyleDef& s : styles())
        if (s.name != "loose") pool.push_back (s.name);
    if (srcRhythm_) pool.emplace_back (kSource);
    const bool has = avoid != nullptr && ! avoid->empty();
    if (has) std::erase (pool, *avoid);
    const std::string g = has ? genreOf (*avoid) : std::string ("free");
    std::vector<std::string> same;
    for (const std::string& n : pool)
        if (genreOf (n) == g) same.push_back (n);
    if (g != "free" && ! same.empty() && rand() < 0.7) pool = std::move (same);
    const double pick = rand();
    if (pool.empty()) return "loose";                                   // cannot happen with the styles of tables.h
    return pool[static_cast<std::size_t> (std::floor (pick * static_cast<double> (pool.size())))];
}

// index.html:1463
void Session::kitDice()
{
    before();
    repickKit (true);
}

// index.html:1464
void Session::grooveDice()
{
    before();
    const std::string cur = S_.style;
    const std::string next = pickStyle (&cur);
    applyStyle (next, true);
}

// index.html:1465-1468
void Session::soundDice (double amt)
{
    std::array<std::optional<Snd>, kLanes> keep;
    for (std::size_t l = 0; l < kLanes; ++l)
        if (S_.lanes[l].lock) keep[l] = S_.snd[l];
    Rng r (rnd32());
    S_.snd = tt::soundDice (r, amt, &keep);
    dirtyP();
}

// index.html:1469
void Session::soundDiceBtn()
{
    before();
    soundDice (0.8);
}

// index.html:1470-1476
void Session::dice()
{
    before();
    repickKit (true);
    const std::string cur = S_.style;
    const std::string next = pickStyle (&cur);
    applyStyle (next, true);
    soundDice (0.6);
}

// index.html:1477-1487
void Session::nudge()
{
    before();
    Rng r (rnd32());
    for (std::size_t l = 0; l < kLanes; ++l)
    {
        if (S_.lanes[l].lock) continue;
        for (auto& row : R_[l].k)                                       // for (const k of T.RK)
            for (double& v : row)
                if (r() < 0.12) v = r();
    }
    dirtyP();
}

// ---------------------------------------------------------------------------------------------------------------
// sources (index.html:1496-1527)
// ---------------------------------------------------------------------------------------------------------------

void Session::cut()
{
    slices_ = analyze (srcX_, sr_, S_.sens);
    srcRhythm_ = sourceRhythm (slices_, sr_);
    cutSens_ = S_.sens;
}

// index.html:1498-1514
void Session::setSource (std::vector<float> x, std::string name)
{
    srcX_ = std::move (x);
    srcName_ = std::move (name);
    S_.tape.rat = Tape {}.rat;   // a new sound starts with the stutter of a new beat
    hasSource_ = true;
    savedFlags_.clear();
    cut();
    for (Slice& s : slices_) s.fav = false;
    for (auto& k : S_.kit) k.clear();
    for (LaneState& L : S_.lanes) L.lock = false;
    repickKit (true);
    if (srcRhythm_ && srcRhythm_->fit > 0.6)
        applyStyle (kSource, true);
    else
    {
        const std::string next = pickStyle (nullptr);
        applyStyle (next, true);
    }
    soundDice (0.5);
    undo_.clear();
    redo_.clear();
    M_.reset();
    dirtyP();
    flush();
}

// index.html:1517-1527 (and the sensitivity row: index.html:1187, :1126, :1134)
void Session::reslice (std::optional<double> sens)
{
    if (sens) { before(); S_.sens = *sens; }
    if (! hasSource_) return;
    cut();
    for (auto& k : S_.kit) k.clear();
    repickKit (false);
}

void Session::applySavedFlags()
{
    if (savedFlags_.size() != slices_.size()) return;
    for (std::size_t i = 0; i < slices_.size(); ++i)
    {
        slices_[i].cls = savedFlags_[i].cls;
        slices_[i].off = savedFlags_[i].off;
        slices_[i].fav = savedFlags_[i].fav;
    }
}

void Session::restoreSource (std::vector<float> x, std::string name)
{
    srcX_ = std::move (x);
    srcName_ = std::move (name);
    hasSource_ = true;
    cut();
    applySavedFlags();
    scoreSlices (slices_);                                              // what pickKit does first (dsp.js:672)
    M_.reset();
    dirtyP();
}

// ---------------------------------------------------------------------------------------------------------------
// JSON
// ---------------------------------------------------------------------------------------------------------------

json::Value Session::toJson() const
{
    using json::Value;
    Value o = Value::object();
    o.set ("version", Value (1));
    o.set ("S", tt::toJson (S_));
    o.set ("R", tt::toJson (R_));
    Value sl = Value::array();
    for (const Slice& s : slices_)
    {
        Value e = Value::array();
        e.push (s.cls >= 0 && s.cls < kLanes ? Value (kLaneNames[static_cast<std::size_t> (s.cls)]) : Value());
        e.push (Value (s.off));
        e.push (Value (s.fav));
        sl.push (std::move (e));
    }
    o.set ("sl", std::move (sl));
    o.set ("kitSeed", Value (static_cast<double> (kitSeed_)));
    o.set ("rng", Value (static_cast<double> (rand_.state())));
    o.set ("srcName", Value (srcName_));
    o.set ("hostTempo", Value (hostTempo_));
    return o;
}

bool Session::fromJson (const json::Value& v, std::string& error)
{
    error.clear();
    if (! v.isObject()) { error = "session: an object expected"; return false; }
    if (const json::Value* ver = v.find ("version"); ver != nullptr && ! (ver->isNumber() && ver->asNum() == 1.0))
    {
        error = "version: only version 1 is known";
        return false;
    }
    const json::Value* jS = v.find ("S");
    const json::Value* jR = v.find ("R");
    if (jS == nullptr || ! jS->isObject()) { error = "S: an object expected"; return false; }
    if (jR == nullptr || ! jR->isArray()) { error = "R: an array expected"; return false; }

    State s = defaultState();
    std::string e;
    if (! tt::fromJson (*jS, s, e)) { error = "S." + e; return false; }
    keepInRange (s);
    auto r = std::make_unique<RSet>();
    if (! tt::fromJson (*jR, *r, e)) { error = "R." + e; return false; }

    std::vector<SliceFlags> flags;
    if (const json::Value* jsl = v.find ("sl"); jsl != nullptr)
    {
        if (! jsl->isArray()) { error = "sl: an array expected"; return false; }
        flags.reserve (jsl->items().size());
        for (const json::Value& it : jsl->items())
        {
            const auto& a = it.items();
            if (! it.isArray() || a.size() != 3 || ! (a[0].isNull() || a[0].isString()) || ! a[1].isBool() || ! a[2].isBool())
            {
                error = "sl[" + std::to_string (flags.size()) + "]: [lane name or null, bool, bool] expected";
                return false;
            }
            SliceFlags f;
            if (a[0].isString())
            {
                f.cls = laneIndex (a[0].asStr());
                if (f.cls < 0) { error = "sl[" + std::to_string (flags.size()) + "]: not a lane name"; return false; }
            }
            f.off = a[1].asBool();
            f.fav = a[2].asBool();
            flags.push_back (f);
        }
    }

    uint32_t kitSeed = 1, rngState = rand_.state();
    if (! readU32 (v, "kitSeed", kitSeed, error) || ! readU32 (v, "rng", rngState, error)) return false;
    std::string name = srcName_;
    if (const json::Value* n = v.find ("srcName"); n != nullptr)
    {
        if (! n->isString()) { error = "srcName: a string expected"; return false; }
        name = n->asStr();
    }
    bool host = hostTempo_;
    if (const json::Value* h = v.find ("hostTempo"); h != nullptr)
    {
        if (! h->isBool()) { error = "hostTempo: true or false expected"; return false; }
        host = h->asBool();
    }

    // everything is read: from here on nothing fails
    S_ = std::move (s);
    R_ = *r;
    kitSeed_ = kitSeed;
    rand_.setState (rngState);
    srcName_ = std::move (name);
    hostTempo_ = host;
    savedFlags_ = std::move (flags);
    undo_.clear();
    redo_.clear();
    if (hasSource_)
    {
        if (S_.sens != cutSens_) cut();
        applySavedFlags();
        scoreSlices (slices_);
    }
    M_.reset();
    dirtyP();
    return true;
}

} // namespace tt
