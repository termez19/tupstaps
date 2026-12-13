// The data that goes between the engine and the rest of the plugin: the commands of the UI, the snapshot it draws
// from, the loop the audio side plays. No JUCE here. See EngineApi.h for who calls what and on which thread.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "core/curve_edit.h"
#include "core/export_bundle.h"
#include "core/products.h"
#include "core/session.h"
#include "core/types.h"

namespace tt::plugin
{

// The engine always works at this rate: the source, the slices, the stems and the mix. The audio side resamples.
inline constexpr double kEngineRate = 48000.0;
inline constexpr int kFamilySize = 8;

// What an edit() asks the engine to make again (dirtyP and dirtyM of the page, index.html:340-341).
enum class Recalc
{
    none,     // nothing: only a new snapshot
    mix,      // the mix alone (levels, mute, dirt, space)
    pattern   // the pattern, the stems and the mix
};

// ---------------------------------------------------------------------------------------------------------------
// Commands: every action of the prototype page. A slider sends its commands between beginGesture() and
// endGesture() (one undo step for the whole drag); a command outside a gesture makes its own undo step where the
// page calls before().
// ---------------------------------------------------------------------------------------------------------------

// The fields of S that are plain numbers. Values are kept inside the ranges of the page.
enum class Param
{
    bpm,        // 20..400; ignored while the host leads the tempo
    bars,       // 1, 2, 4
    swing,      // 0..1
    swingGrid,  // 8, 16
    tight,      // 0..1
    sens,       // 0..1: the source is cut again (120 ms after the last change in the Threaded mode)
    push,       // 0..2
    rolls,      // 0..1
    kitSize,    // 3..8: the kit is picked again with the same seed
    tapeAmt,    // 0..1
    tapeRev,    // 0..1
    tapeRat,    // 0..1
    tapePitch,  // 0..12
    dirtAmt,    // 0..1 (the mix alone)
    tempoLock   // 0 or 1 (no sound changes)
};

enum class LaneParam
{
    db,    // -36..6 (the mix alone)
    mute,  // 0 or 1 (the mix alone); its own undo step, also inside a gesture
    lock,  // 0 or 1; its own undo step, also inside a gesture
    busy,  // 0..2
    tape   // 0 or 1: S.tape.lanes[lane]
};

enum class SndParam { pitch, decay, tone, space };      // S.snd[lane]; space is the mix alone
enum class CurveId { density, offbeat, repeat };
enum class SliceAction
{
    kind,        // the next class, a fresh kit (index.html:1206)
    kindSource,  // the next class, the kit stays (alt click on the source, index.html:1178)
    off,         // never in the kit (index.html:1207)
    fav          // always in the kit (index.html:1210)
};
enum class DiceKind { all, kit, groove, sound, nudge };  // the keys D, K, G, S, N (index.html:1463-1487)
enum class ExportKind { wav, stems, kit, midi };         // the four tiles; stems and kit are separate files here

namespace cmd
{
    struct SetParam { Param param; double value; };
    struct SetLaneParam { int lane; LaneParam param; double value; };
    struct SetSnd { int lane; SndParam param; double value; };
    struct SetDirtChar { std::string ch; };                         // soft, hard, fold
    struct SetGenre { std::string genre; };                         // index.html:1223
    struct SetStyle { std::string style; };                         // index.html:1224
    struct HatStep { int d; };                                      // -1 or 1: the < and > of the hats row
    struct FreeSteps {};                                            // all steps free (index.html:1230)

    // The whole curve as given (at least 2 points). For a drag of a dot or a stroke that the UI computes itself
    // with core/curve_edit.h.
    struct SetCurve { CurveId id; std::vector<CurvePt> pts; };
    // tt::applySketch of the stroke; nothing happens where the page returns early (index.html:680-699).
    struct ApplySketch { CurveId id; Sketch sketch; std::string snap; };
    struct AddPoint { CurveId id; double x; double y; std::string snap; bool shift; };   // tt::addPoint
    struct RemovePoint { CurveId id; int index; };                                      // tt::removePoint
    struct MovePoint { CurveId id; int index; double x; double y; };   // the dot gets exactly this place (after dragMove)
    struct CurveShape { CurveId id; std::string shape; };              // flat, rise, fall, arc, break, steps

    struct StepClick { int lane; int step; bool shift; };              // on / off / free again (index.html:757-765)
    struct SliceFlag { int slice; SliceAction action; };
    struct Dice { DiceKind kind; };
    struct Undo {};
    struct Redo {};
    struct NewLitter {};
    // on: the child plays instead of the main beat while its slot is held; off: back to the main beat.
    struct Audition { int child; bool on; };
    struct TakeChild { int child; };
    struct LoadFile { std::string path; };                             // UTF-8, read on the engine's thread
    struct Demo { std::string name; };                                 // kitchen, junk drawer
    struct Reslice {};                                                 // cut again now with the current S.sens
    struct Play { bool on; };                                          // the play button and the space key
    struct ShotSlice { int slice; };                                   // one slice as it is (index.html:1179)
    struct ShotHit { int lane; int step; };                            // the hit that plays at this step (index.html:754)
    // The tempo of the host, or nullopt = there is no host tempo. Sets S.bpm, makes the beat again, no undo step.
    struct SetHostTempo { std::optional<double> bpm; };
    // The sync switch: on = the tempo and the transport of the host lead (when there is a host), off = the plugin's own
    // tempo and its play button, the host is not heard. Saved with the project, no undo step.
    struct SetSync { bool on; };
}

using Command = std::variant<cmd::SetParam, cmd::SetLaneParam, cmd::SetSnd, cmd::SetDirtChar, cmd::SetGenre, cmd::SetStyle,
                             cmd::HatStep, cmd::FreeSteps, cmd::SetCurve, cmd::ApplySketch, cmd::AddPoint,
                             cmd::RemovePoint, cmd::MovePoint, cmd::CurveShape, cmd::StepClick, cmd::SliceFlag, cmd::Dice,
                             cmd::Undo, cmd::Redo, cmd::NewLitter, cmd::Audition, cmd::TakeChild, cmd::LoadFile, cmd::Demo,
                             cmd::Reslice, cmd::Play, cmd::ShotSlice, cmd::ShotHit, cmd::SetHostTempo, cmd::SetSync>;

// ---------------------------------------------------------------------------------------------------------------
// The snapshot: everything the UI draws from. Never changes after it is published; the big data is shared.
// ---------------------------------------------------------------------------------------------------------------

// What changes on a slice without a new cut.
struct SliceInfo
{
    int cls = -1;                    // the manual class, -1 = none
    bool off = false, fav = false;
    double score = 0;
};

struct FamilySlot
{
    bool present = false;                    // false: no litter yet, or the child was taken
    std::shared_ptr<const Pattern> pat;      // for the thumbnail; null until the full pass has made it
};

struct UiSnapshot
{
    uint64_t generation = 0;                 // grows with every published snapshot

    bool hasSource = false;
    std::string sourceName;
    State S;
    std::shared_ptr<const RSet> R;           // never null

    // The slices of the last cut: data, rev, start, end, feat, autoLane, strength. Never null. Their cls, off, fav
    // and score are those of the moment of the cut: read the current ones from sliceInfo (the same indexes).
    std::shared_ptr<const std::vector<Slice>> slices;
    std::vector<SliceInfo> sliceInfo;
    std::optional<Rhythm> rhythm;            // the rhythm of the source

    // The main beat: pattern, five stems, mix, peak, pools, fast. Null until something made it (no source and no
    // edit yet: the page has no M either).
    std::shared_ptr<const Products> main;
    // The child that is held (full quality), else null. heldChild: its number or -1.
    std::shared_ptr<const Products> audition;
    int heldChild = -1;
    std::array<FamilySlot, kFamilySize> family;

    bool canUndo = false, canRedo = false;
    bool inGesture = false;
    bool hostTempo = false;                  // the host leads the tempo: S.bpm is the host's
    bool hostSync = true;                    // the sync switch (cmd::SetSync)
    bool playWanted = false;                 // the play button is on (what plays: PlayView)
    bool loading = false;                    // a file is being read

    // The last message for the user (errors of loading, what a new source gave). messageId grows with every new
    // message, so the same text can be shown twice.
    std::string message;
    uint64_t messageId = 0;

    // The export: the names and the numbers of the four tiles. Null before the first source (the tiles are off).
    std::shared_ptr<const ExportPlan> exportPlan;
    std::string takeText, metaText;          // the text over the logo (index.html:1055-1056)

    uint64_t loopGeneration = 0;             // the generation of the last loop given to the audio side

    // What plays now: the held child or the main beat (cur() of the page).
    const Products* current() const noexcept { return audition ? audition.get() : main.get(); }
};

// ---------------------------------------------------------------------------------------------------------------
// The audio side
// ---------------------------------------------------------------------------------------------------------------

// A finished loop for the player: mono at kEngineRate, exactly bars * 4 quarters at bpm.
struct LoopData
{
    Buffer mix;                  // never null
    double bpm = 0;
    int bars = 0;
    uint64_t generation = 0;     // grows with every loop
    bool fast = false;           // no room yet: the full one follows
};

// A one-off sound (a slice, a hit) to hear over the loop.
struct ShotData
{
    Buffer data;                 // mono at kEngineRate, never null
    float gain = 1.0f;
};

// What the UI reads on every frame without a snapshot. The audio side writes playing, phase, loopGeneration and
// lagSeconds (in the Inline mode a test or a UI state writes them by hand); the engine writes wantPlay and busy.
struct PlayView
{
    std::atomic<bool> playing { false };
    std::atomic<float> phase { 0.0f };              // 0..1 of the loop
    std::atomic<uint64_t> loopGeneration { 0 };     // the generation of the loop that is heard
    std::atomic<float> lagSeconds { 0.0f };         // how much later than the phase the sound is heard
    std::atomic<bool> wantPlay { false };           // the play button is on or a child is held
    std::atomic<bool> busy { false };               // commands wait or a pass runs: the snapshot is behind
    std::atomic<bool> hostSync { true };            // the sync switch: off = the audio thread does not hear the host
};

} // namespace tt::plugin
