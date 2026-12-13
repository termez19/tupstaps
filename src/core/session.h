// The session: one object that holds the state of the beat and does every action of the user. A literal port of the
// logic of the prototype page (proto/index.html) as it is written out in ref/session.mjs: the same names, the same
// order of the random calls. Line numbers in the comments are those of proto/index.html.
//
// What is NOT here: the sound (stems, mix: core/products), the bytes of an export (core/export_bundle), the editing
// of the curves (core/curve_edit: the caller writes the new curve into state() between before() and dirtyP()), the
// drag state of the page (so undo() does not know about a running drag: index.html:326 is the caller's).
//
// Not thread safe and not for the audio thread: one thread owns a Session.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/json.h"
#include "core/rng.h"
#include "core/types.h"

namespace tt
{

// The main view without the sound: M = { pat, pools } of ref/session.mjs (index.html:336).
struct SessionView
{
    Pattern pat;
    Pools pools;
};

// The flags of a slice that the user sets: what an undo step keeps of a slice (index.html:318).
struct SliceFlags
{
    int cls = -1;   // the manual class, -1 = null
    bool off = false, fav = false;

    bool operator== (const SliceFlags&) const = default;
};

class Session
{
public:
    static constexpr std::size_t kFamilySize = 8;   // index.html:1385
    static constexpr std::size_t kUndoMax = 200;    // index.html:319

    // seed: the seed of rand, the Math.random of the page (one generator for the whole session).
    // Before the first source: S = defaultState(), R = randAll(2), no slices, kitSeed = 1, no family
    // (index.html:311-316, :331).
    explicit Session (uint32_t seed, double sr = 48000.0, bool hostTempo = false);

    // ---------- reading ----------
    const State& state() const noexcept { return S_; }
    // For the controls that have no method (index.html:1116-1136, :1144): before() once per gesture, write the
    // field, then dirtyP() (the pattern and the sound) or dirtyM() (the mix alone).
    State& state() noexcept { return S_; }
    const RSet& rset() const noexcept { return R_; }
    std::span<const Slice> slices() const noexcept { return slices_; }
    const std::vector<float>& source() const noexcept { return srcX_; }
    bool hasSource() const noexcept { return hasSource_; }
    const std::string& sourceName() const noexcept { return srcName_; }
    const Rhythm* rhythm() const noexcept { return srcRhythm_ ? &*srcRhythm_ : nullptr; }
    uint32_t kitSeed() const noexcept { return kitSeed_; }
    // 8 children after the first litter (empty before it); a taken child is nullopt (index.html:1414).
    const std::vector<std::optional<RSet>>& family() const noexcept { return family_; }
    std::size_t undoDepth() const noexcept { return undo_.size(); }
    std::size_t redoDepth() const noexcept { return redo_.size(); }
    double sampleRate() const noexcept { return sr_; }
    SliceFlags sliceFlags (std::size_t i) const;
    Tables tables() const;                                                   // index.html:332

    // The one addition to the prototype: the tempo is the host's, applyStyle does not touch S.bpm and does not make
    // the random call for it (the same as S.tempoLock). Not a part of undo.
    bool hostTempo() const noexcept { return hostTempo_; }
    void setHostTempo (bool on) noexcept { hostTempo_ = on; }

    // The random stream: its state can be saved and put back; it is not a part of undo.
    uint32_t rngState() const noexcept { return rand_.state(); }
    void setRngState (uint32_t s) noexcept { rand_.setState (s); }
    uint64_t randCalls() const noexcept { return randCalls_; }               // calls of rand since the start

    // ---------- undo (index.html:318-327) ----------
    void before();          // one undo step: a snapshot of S, R and the flags of the slices; clears redo
    bool undo();            // doUndo: false when there is nothing to undo
    bool redo();            // doRedo

    // ---------- the main view (index.html:339-355) ----------
    void dirtyP() noexcept { dirty_ = 2; }                                   // index.html:340
    void dirtyM() noexcept { if (dirty_ < 1) dirty_ = 1; }                   // index.html:341
    int dirty() const noexcept { return dirty_; }                            // 0, 1 (the mix alone), 2 (the pattern)
    bool famDirty() const noexcept { return famDirty_; }                     // the thumbnails of the family are stale
    void setFamDirty (bool v) noexcept { famDirty_ = v; }
    void flush();                                                            // index.html:343-355, without the sound
    const SessionView* main();                                               // flush(), then M; nullptr = no view yet
    bool stepOn (int lane, int step);                                        // index.html:734 (after flush())

    // ---------- the stage: steps, locks, the mix row ----------
    // index.html:757-765. click: the step becomes the opposite of what plays there now and stays so through every
    // dice; shift: free again. false = nothing changed (no view, a step outside the pattern, shift on a free step).
    bool stepClick (int lane, int step, bool shift = false);
    void toggleLock (int lane);                                              // index.html:749, :1339
    bool setLock (int lane, bool on);                                        // false (and no undo step): already so
    void toggleMute (int lane);                                              // index.html:1338
    // The level of a lane in the mix (index.html:1341-1348) and its busy (index.html:1240): the value as given;
    // the range, the rounding and before() (once per gesture) are the caller's.
    void setLevel (int lane, double db);
    void setBusy (int lane, double v);

    // ---------- panels ----------
    bool sliceKindSource (int i);   // index.html:1178: the next class, the kit is NOT picked again
    bool sliceKind (int i);         // index.html:1206: the next class, a fresh kit
    bool sliceOff (int i);          // index.html:1207: never in the kit (drops fav), a fresh kit
    bool sliceFav (int i);          // index.html:1210: always in the kit (drops off), a fresh kit
    void setKitSize (int v);        // index.html:1215: before(), the same kit seed
    void setGenre (std::string_view genre);                                  // index.html:1223
    bool setStyle (std::string_view name);                                   // index.html:1224; false: no rhythm
    void hatStep (int d);           // index.html:1231: the < and > of the hats row, d = -1 or 1
    void freeSteps();               // index.html:1230

    // ---------- family (index.html:1383-1416) ----------
    void makeLitter();
    bool takeChild (int i);

    // ---------- dice (index.html:1436-1487) ----------
    void repickKit (bool fresh = false);
    void applyStyle (std::string_view name, bool reseed);
    std::string genreOf (std::string_view style) const;                      // index.html:1454
    std::string pickStyle (const std::string* avoid);                        // nullptr = pickStyle(null)
    void kitDice();
    void grooveDice();
    void soundDice (double amt);
    void soundDiceBtn();
    void dice();
    void nudge();

    // ---------- sources (index.html:1496-1527) ----------
    // One drop = a finished beat: cut, pick a kit, pick a style, shape the sound. Drops the locks and both stacks.
    void setSource (std::vector<float> x, std::string name);
    // With sens: the whole gesture of the sensitivity row (before(), S.sens = sens, then the body). Without: the
    // body alone. The flags of the slices are gone, the locks and the stacks stay.
    void reslice (std::optional<double> sens = std::nullopt);
    // Not in the prototype: puts the source of a saved project back without any dice. Cuts it with S.sens, finds its
    // rhythm, then applies the slice flags that the last fromJson() read (when their number fits). No random call,
    // S, R, the stacks and the family are not touched.
    void restoreSource (std::vector<float> x, std::string name);

    // ---------- the session as JSON ----------
    // { version, S, R, sl: [[cls, off, fav], ...], kitSeed, rng, srcName, hostTempo }. The family, the stacks and the
    // sound of the source are not in it.
    json::Value toJson() const;
    // Does not trust its input. On failure returns false with `error` set and the session is not changed. On
    // success: S (values kept inside their ranges), R, kitSeed, the random stream, the name and hostTempo are
    // replaced, both stacks are cleared. When a source is loaded and S.sens is not the one it was cut with, it is
    // cut again (no random call); the flags of the slices are applied when their number fits.
    bool fromJson (const json::Value& v, std::string& error);

private:
    struct Snapshot
    {
        State S;
        RSet R;
        std::vector<SliceFlags> sl;
    };

    double rand() noexcept { ++randCalls_; return rand_(); }
    uint32_t rnd32() noexcept;                                               // index.html:275
    Snapshot snapshot() const;
    void restore (Snapshot&& s);
    void cut();                                                              // analyze + sourceRhythm with S.sens
    void applySavedFlags();
    bool nextKind (int i);

    double sr_;
    bool hostTempo_;
    Rng rand_;
    uint64_t randCalls_ = 0;

    State S_;
    RSet R_;
    std::vector<Slice> slices_;
    std::vector<float> srcX_;
    bool hasSource_ = false;
    double cutSens_ = 0;                  // S.sens of the last cut
    std::string srcName_;
    std::optional<Rhythm> srcRhythm_;
    uint32_t kitSeed_ = 1;
    std::vector<std::optional<RSet>> family_;
    std::deque<Snapshot> undo_, redo_;
    std::vector<SliceFlags> savedFlags_;  // of the last fromJson()

    std::optional<SessionView> M_;
    int dirty_ = 0;
    bool famDirty_ = false;
};

} // namespace tt
