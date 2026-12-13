#include "plugin/engine/Engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <future>
#include <mutex>
#include <random>
#include <thread>
#include <utility>

#include <juce_events/juce_events.h>

#include "core/demo.h"
#include "core/json.h"
#include "core/pattern.h"
#include "core/project_blob.h"
#include "core/source_prep.h"
#include "plugin/engine/SourceLoader.h"

namespace tt::plugin
{

namespace
{
    using Clock = std::chrono::steady_clock;
    constexpr auto kFullDelay = std::chrono::milliseconds (160);      // index.html:354
    constexpr auto kResliceDelay = std::chrono::milliseconds (120);   // index.html:1519-1527

    template <typename... F> struct Overloaded : F... { using F::operator()...; };
    template <typename... F> Overloaded (F...) -> Overloaded<F...>;

    double clampNum (double v, double lo, double hi) noexcept { return v < lo ? lo : v > hi ? hi : v; }
    bool laneOk (int lane) noexcept { return lane >= 0 && lane < kLanes; }

    // A number the way the page prints it: 92, 120.5
    std::string numText (double v)
    {
        std::string out;
        if (! json::tryWrite (json::Value (v), out)) out = "0";
        return out;
    }

    std::string pctText (double v) { return numText (std::round (v * 100.0)) + "%"; }   // pct (index.html:1148)

    uint64_t key (uint64_t kind, int a, int b) noexcept
    {
        return (kind << 32) | (static_cast<uint64_t> (static_cast<uint32_t> (a) & 0xffffu) << 16)
               | (static_cast<uint64_t> (static_cast<uint32_t> (b)) & 0xffffu);
    }

    // Commands of one control that wait in a row are merged: the last one wins. 0 = never merged.
    uint64_t mergeKey (const Command& c)
    {
        return std::visit (Overloaded {
            [] (const cmd::SetParam& x) { return key (1, static_cast<int> (x.param), 0); },
            [] (const cmd::SetLaneParam& x) { return key (2, x.lane, static_cast<int> (x.param)); },
            [] (const cmd::SetSnd& x) { return key (3, x.lane, static_cast<int> (x.param)); },
            [] (const cmd::SetCurve& x) { return key (4, static_cast<int> (x.id), 0); },
            [] (const cmd::ApplySketch& x) { return key (5, static_cast<int> (x.id), 0); },
            [] (const cmd::MovePoint& x) { return key (6, static_cast<int> (x.id), x.index); },
            [] (const cmd::SetHostTempo&) { return key (7, 0, 0); },
            [] (const cmd::SetSync&) { return key (8, 0, 0); },
            [] (const auto&) { return uint64_t { 0 }; } },
            c);
    }

    struct Notifier final : juce::AsyncUpdater
    {
        std::function<void()> fn;
        void handleAsyncUpdate() override { if (fn) fn(); }
    };

    struct Task
    {
        std::function<void()> fn;
        uint64_t key = 0;
    };
}

// ===================================================================================================================
struct Engine::Impl
{
    Impl (Mode m, uint32_t seed) : mode (m), session (seed, kEngineRate, false) {}

    const Mode mode;

    // ---------- the work side: only the thread that does the commands (the worker, or the caller in Inline) ----------
    Session session;
    std::shared_ptr<const Products> main, audition;
    int held = -1;
    int pend = 0;                 // what to make again: 0, 1 (the mix), 2 (the pattern). Session::flush() resets its own.
    bool famStale = false;        // the thumbnails of the family are not those of the beat
    bool gesture = false;
    bool playWanted = false;
    bool loading = false;
    bool hostKnown = false;       // SetHostTempo came at least once
    std::optional<double> hostBpm;
    bool hostSync = true;         // the sync switch

    std::shared_ptr<const std::vector<Slice>> sliceData = std::make_shared<const std::vector<Slice>>();
    bool cutChanged = false;      // the slices were made again for sure
    const float* sigSrc = nullptr;
    std::size_t sigSrcN = 0;
    std::vector<const float*> sigData;

    std::array<std::shared_ptr<const Pattern>, kFamilySize> famPats;
    std::vector<std::optional<RSet>> famOf;      // the children the thumbnails were made for
    std::shared_ptr<const ExportPlan> plan;

    std::string message;
    uint64_t messageId = 0;
    uint64_t generation = 0, loopGen = 0;
    Buffer lastMix;
    double lastBpm = 0;
    int lastBars = 0;

    bool resliceWanted = false, fullWanted = false;
    Clock::time_point resliceAt, fullAt;

    // ---------- published ----------
    mutable std::mutex snapM;
    std::shared_ptr<const UiSnapshot> snap;
    PlayView play;

    std::mutex sinkM;
    std::function<void (LoopData)> loopSink;
    std::function<void (ShotData)> shotSink;
    std::optional<LoopData> lastLoop;

    std::vector<Listener*> listeners;            // the message thread (Inline: the caller)
    std::unique_ptr<Notifier> notifier;          // Threaded

    // ---------- the queue (Threaded) ----------
    std::mutex qM;
    std::condition_variable qCv, idleCv;
    std::deque<Task> queue;
    bool quit = false, working = false;
    std::thread worker;

    // ---------------------------------------------------------------------------------------------------------------
    void setMessage (std::string text)
    {
        message = std::move (text);
        ++messageId;
    }

    void note() noexcept { pend = std::max (pend, session.dirty()); }
    void step() { if (! gesture) session.before(); }

    void applyHost()
    {
        play.hostSync.store (hostSync, std::memory_order_relaxed);
        if (! hostKnown) return;
        const bool leads = hostSync && hostBpm.has_value();
        session.setHostTempo (leads);
        if (leads && session.state().bpm != *hostBpm)
        {
            session.state().bpm = *hostBpm;
            session.dirtyP();
        }
    }

    std::vector<CurvePt>& curve (CurveId id)
    {
        Curves& c = session.state().curves;
        return id == CurveId::density ? c.density : id == CurveId::offbeat ? c.offbeat : c.repeat;
    }

    void dropAudition()
    {
        audition.reset();
        held = -1;
    }

    // ---------- sources ----------
    void takeSource (std::vector<float> x, std::string name)
    {
        resliceWanted = false;
        dropAudition();
        quantize24 (x);                                         // D19: every source sits on the 24 bit grid
        session.setSource (std::move (x), name);
        cutChanged = true;
        pend = 2;
        std::size_t kit = 0;
        if (const SessionView* v = session.main())
            for (const auto& p : v->pools) kit += p.size();
        const State& S = session.state();                       // index.html:1513
        setMessage (name + ": " + std::to_string (session.slices().size()) + " hits \xC2\xB7 kit of " + std::to_string (kit)
                    + " \xC2\xB7 " + S.style + " \xC2\xB7 " + numText (S.bpm) + " bpm");
    }

    void loadFile (const std::string& path)
    {
        const juce::String jpath = juce::String::fromUTF8 (path.c_str());
        if (! juce::File::isAbsolutePath (jpath))
        {
            setMessage ("could not open " + path);
            return;
        }
        const juce::File file (jpath);
        if (mode == Mode::Threaded)
        {
            loading = true;
            setMessage ("reading " + file.getFileName().toStdString() + "\xE2\x80\xA6");   // index.html:1571
            publish();
        }
        DecodedAudio dec = decodeAudioFile (file);
        loading = false;
        if (! dec.ok)
        {
            setMessage (dec.error.toStdString());
            return;
        }
        PreparedSource prep = prepareSource (dec.channels, dec.sampleRate, kEngineRate);
        if (prep.x.empty())
        {
            setMessage ("could not read " + file.getFileName().toStdString() + ": there is no sound in it");
            return;
        }
        takeSource (std::move (prep.x), tt::sourceName (file.getFileName().toStdString()));
        if (prep.cut) setMessage ("only the first 90 s are used");                         // index.html:1589
    }

    void loadDemo (const std::string& name)
    {
        DemoSource d = demoSource (name, kEngineRate);
        if (d.x.empty())
        {
            setMessage ("there is no demo called " + name);
            return;
        }
        takeSource (std::move (d.x), name + " demo");                                      // index.html:1515
    }

    void doReslice()
    {
        resliceWanted = false;
        if (! session.hasSource()) return;
        session.reslice();
        cutChanged = true;
        pend = 2;
        dropAudition();
        setMessage (std::to_string (session.slices().size()) + " hits at sensitivity " + pctText (session.state().sens));
    }

    void wantReslice()
    {
        if (mode == Mode::Inline) { doReslice(); return; }
        resliceWanted = true;
        resliceAt = Clock::now() + kResliceDelay;
    }

    // ---------- commands ----------
    void apply (const cmd::SetParam& c)
    {
        if (! std::isfinite (c.value)) return;
        State& S = session.state();
        const double v = c.value;
        const int iv = static_cast<int> (std::lround (clampNum (v, -1000.0, 1000.0)));
        switch (c.param)
        {
            case Param::bpm:
                if (session.hostTempo()) return;
                step(); S.bpm = clampNum (v, 20.0, 400.0); session.dirtyP(); break;
            case Param::bars:
                if (iv != 1 && iv != 2 && iv != 4) return;
                step(); S.bars = iv; session.dirtyP(); break;
            case Param::swing:     step(); S.swing = clampNum (v, 0.0, 1.0); session.dirtyP(); break;
            case Param::swingGrid:
                if (iv != 8 && iv != 16) return;
                step(); S.swingGrid = iv; session.dirtyP(); break;
            case Param::tight:     step(); S.tight = clampNum (v, 0.0, 1.0); session.dirtyP(); break;
            case Param::sens:      step(); S.sens = clampNum (v, 0.0, 1.0); wantReslice(); break;      // index.html:1062
            case Param::push:      step(); S.push = clampNum (v, 0.0, 2.0); session.dirtyP(); break;
            case Param::rolls:     step(); S.rolls = clampNum (v, 0.0, 1.0); session.dirtyP(); break;
            case Param::kitSize:                                                                     // index.html:1215
                step(); S.kitSize = iv < 3 ? 3 : iv > 8 ? 8 : iv; session.repickKit (false); session.dirtyP(); break;
            case Param::tapeAmt:   step(); S.tape.amt = clampNum (v, 0.0, 1.0); session.dirtyP(); break;
            case Param::tapeRev:   step(); S.tape.rev = clampNum (v, 0.0, 1.0); session.dirtyP(); break;
            case Param::tapeRat:   step(); S.tape.rat = clampNum (v, 0.0, 1.0); session.dirtyP(); break;
            case Param::tapePitch: step(); S.tape.pitch = clampNum (v, 0.0, 12.0); session.dirtyP(); break;
            case Param::dirtAmt:   step(); S.dirt.amt = clampNum (v, 0.0, 1.0); session.dirtyM(); break;
            case Param::tempoLock: step(); S.tempoLock = v != 0.0; break;                            // index.html:1252
        }
    }

    void apply (const cmd::SetLaneParam& c)
    {
        if (! laneOk (c.lane) || ! std::isfinite (c.value)) return;
        const auto l = static_cast<std::size_t> (c.lane);
        State& S = session.state();
        const bool on = c.value != 0.0;
        switch (c.param)
        {
            case LaneParam::db:   step(); session.setLevel (c.lane, clampNum (c.value, -36.0, 6.0)); break;
            case LaneParam::mute: if (S.lanes[l].mute != on) session.toggleMute (c.lane); break;
            case LaneParam::lock: session.setLock (c.lane, on); break;
            case LaneParam::busy: step(); session.setBusy (c.lane, clampNum (c.value, 0.0, 2.0)); break;
            case LaneParam::tape:                                                                    // index.html:1269
                if (S.tape.lanes[l] == on) return;
                step(); S.tape.lanes[l] = on; session.dirtyP(); break;
        }
    }

    void apply (const cmd::SetSnd& c)
    {
        if (! laneOk (c.lane) || ! std::isfinite (c.value)) return;
        Snd& n = session.state().snd[static_cast<std::size_t> (c.lane)];
        step();
        switch (c.param)                                                                             // index.html:1260-1263
        {
            case SndParam::pitch: n.pitch = clampNum (c.value, -12.0, 12.0); session.dirtyP(); break;
            case SndParam::decay: n.decay = clampNum (c.value, 0.1, 1.0); session.dirtyP(); break;
            case SndParam::tone:  n.tone = clampNum (c.value, -1.0, 1.0); session.dirtyP(); break;
            case SndParam::space: n.space = clampNum (c.value, 0.0, 1.0); session.dirtyM(); break;
        }
    }

    void apply (const cmd::SetDirtChar& c)
    {
        if (c.ch != "soft" && c.ch != "hard" && c.ch != "fold") return;
        step();
        session.state().dirt.ch = c.ch;                                                              // index.html:1277
        session.dirtyM();
    }

    void apply (const cmd::SetGenre& c) { session.setGenre (c.genre); }
    void apply (const cmd::SetStyle& c) { session.setStyle (c.style); }
    void apply (const cmd::HatStep& c) { if (c.d == 1 || c.d == -1) session.hatStep (c.d); }
    void apply (const cmd::FreeSteps&) { session.freeSteps(); }

    static bool curveOk (const std::vector<CurvePt>& pts)
    {
        if (pts.size() < 2 || pts.size() > kMaxCurvePoints) return false;
        for (const CurvePt& p : pts)
            if (! std::isfinite (p.x) || ! std::isfinite (p.y)) return false;
        return true;
    }

    void setCurve (CurveId id, std::vector<CurvePt> pts)
    {
        step();
        curve (id) = std::move (pts);
        session.dirtyP();
    }

    void apply (const cmd::SetCurve& c) { if (curveOk (c.pts)) setCurve (c.id, c.pts); }

    void apply (const cmd::ApplySketch& c)
    {
        auto pts = applySketch (c.sketch, session.state().bars, c.snap);
        if (pts && curveOk (*pts)) setCurve (c.id, std::move (*pts));
    }

    void apply (const cmd::AddPoint& c)                                                              // index.html:793-798
    {
        if (! std::isfinite (c.x) || ! std::isfinite (c.y)) return;
        std::vector<CurvePt> pts = curve (c.id);
        if (addPoint (pts, c.x, c.y, session.state().bars, c.snap, c.shift)) setCurve (c.id, std::move (pts));
    }

    void apply (const cmd::RemovePoint& c)                                                           // index.html:788-790
    {
        std::vector<CurvePt> pts = curve (c.id);
        if (c.index <= 0 || c.index >= static_cast<int> (pts.size()) - 1) return;
        if (removePoint (pts, c.index)) setCurve (c.id, std::move (pts));
    }

    void apply (const cmd::MovePoint& c)
    {
        std::vector<CurvePt>& pts = curve (c.id);
        if (c.index < 0 || c.index >= static_cast<int> (pts.size()) || ! std::isfinite (c.x) || ! std::isfinite (c.y)) return;
        step();
        pts[static_cast<std::size_t> (c.index)] = { c.x, c.y };
        session.dirtyP();
    }

    void apply (const cmd::CurveShape& c)                                                            // index.html:1237
    {
        auto pts = curveShape (c.shape);
        if (curveOk (pts)) setCurve (c.id, std::move (pts));
    }

    void apply (const cmd::StepClick& c)
    {
        note();                                                 // stepClick flushes the session
        if (session.stepClick (c.lane, c.step, c.shift)) pend = 2;
    }

    void apply (const cmd::SliceFlag& c)
    {
        switch (c.action)
        {
            case SliceAction::kind:       session.sliceKind (c.slice); break;
            case SliceAction::kindSource: session.sliceKindSource (c.slice); break;
            case SliceAction::off:        session.sliceOff (c.slice); break;
            case SliceAction::fav:        session.sliceFav (c.slice); break;
        }
    }

    void apply (const cmd::Dice& c)
    {
        if (! session.hasSource()) return;
        switch (c.kind)
        {
            case DiceKind::all:    session.dice(); break;
            case DiceKind::kit:    session.kitDice(); break;
            case DiceKind::groove: session.grooveDice(); break;
            case DiceKind::sound:  session.soundDiceBtn(); break;
            case DiceKind::nudge:  session.nudge(); break;
        }
    }

    void afterRestore()
    {
        cutChanged = true;      // undo of a sensitivity change cuts the source again
        pend = 2;
        dropAudition();
        applyHost();
    }

    void apply (const cmd::Undo&) { if (! gesture && session.undo()) afterRestore(); }              // index.html:326
    void apply (const cmd::Redo&) { if (! gesture && session.redo()) afterRestore(); }

    void apply (const cmd::NewLitter&)
    {
        if (! session.hasSource()) return;
        dropAudition();
        session.makeLitter();
        famStale = true;
    }

    void apply (const cmd::Audition& c)                                                              // index.html:1398-1410
    {
        if (! c.on)
        {
            if (c.child == held || c.child < 0) dropAudition();
            return;
        }
        const auto& fam = session.family();
        if (! session.hasSource() || c.child < 0 || c.child >= static_cast<int> (fam.size())) return;
        const auto& child = fam[static_cast<std::size_t> (c.child)];
        if (! child) return;
        audition = std::make_shared<const Products> (computeProducts (session.state(), *child, session.slices(),
                                                                      session.rhythm(), kEngineRate, false));
        held = c.child;
    }

    void apply (const cmd::TakeChild& c)
    {
        dropAudition();
        if (session.takeChild (c.child)) pend = 2;
    }

    void apply (const cmd::LoadFile& c) { loadFile (c.path); }
    void apply (const cmd::Demo& c) { loadDemo (c.name); }
    void apply (const cmd::Reslice&) { doReslice(); }
    void apply (const cmd::Play& c) { playWanted = c.on; }

    void shot (const std::vector<float>* data)
    {
        if (data == nullptr || data->empty()) return;
        ShotData s { Buffer (sliceData, data), 1.0f };
        const std::lock_guard<std::mutex> lock (sinkM);
        if (shotSink) shotSink (std::move (s));
    }

    void apply (const cmd::ShotSlice& c)
    {
        syncSlices();
        if (c.slice < 0 || c.slice >= static_cast<int> (sliceData->size())) return;
        shot (&(*sliceData)[static_cast<std::size_t> (c.slice)].data);
    }

    void apply (const cmd::ShotHit& c)                                                               // index.html:753-754
    {
        syncSlices();
        if (! main || ! laneOk (c.lane)) return;
        for (const Hit& h : main->pat.lanes[static_cast<std::size_t> (c.lane)].hits)
        {
            if (h.s != c.step) continue;
            if (h.slice < 0 || h.slice >= static_cast<int> (sliceData->size())) return;
            const Slice& sl = (*sliceData)[static_cast<std::size_t> (h.slice)];
            shot (h.rev ? &sl.rev : &sl.data);
            return;
        }
    }

    void apply (const cmd::SetHostTempo& c)
    {
        if (c.bpm && ! std::isfinite (*c.bpm)) return;
        hostKnown = true;
        hostBpm = c.bpm ? std::optional<double> (clampNum (*c.bpm, 20.0, 400.0)) : std::nullopt;
        applyHost();
    }

    // Off: the tempo the host gave stays and is the plugin's own from now on.
    void apply (const cmd::SetSync& c)
    {
        if (c.on == hostSync) return;
        hostSync = c.on;
        applyHost();
        setMessage (hostSync ? "sync on: the host leads the tempo and play" : "sync off: own tempo, own play button");
    }

    void run (const Command& c)
    {
        std::visit ([this] (const auto& x) { apply (x); }, c);
        note();
    }

    void runEdit (Recalc recalc, bool undoStep, const std::function<void (Session&)>& fn)
    {
        if (! fn) return;
        if (undoStep) step();
        note();
        try { fn (session); }
        catch (...) { setMessage ("an edit failed"); }
        pend = std::max ({ pend, static_cast<int> (recalc), session.dirty() });
    }

    void gestureBegin()
    {
        if (gesture) return;
        session.before();
        gesture = true;
    }

    void gestureCancel()
    {
        if (! gesture) return;
        gesture = false;
        if (session.undo()) afterRestore();
    }

    // ---------- from the session to the products ----------
    void syncSlices()
    {
        const auto sl = session.slices();
        bool same = ! cutChanged && sl.size() == sliceData->size() && sigSrc == session.source().data()
                    && sigSrcN == session.source().size();
        for (std::size_t i = 0; same && i < sl.size(); ++i)
            same = sigData[i] == sl[i].data.data() && (*sliceData)[i].start == sl[i].start && (*sliceData)[i].end == sl[i].end;
        cutChanged = false;
        if (same) return;
        sliceData = std::make_shared<const std::vector<Slice>> (sl.begin(), sl.end());
        sigSrc = session.source().data();
        sigSrcN = session.source().size();
        sigData.resize (sl.size());
        for (std::size_t i = 0; i < sl.size(); ++i) sigData[i] = sl[i].data.data();
    }

    void makeThumbs()                                                                                // index.html:1419-1431
    {
        famStale = false;
        famPats = {};
        famOf.clear();
        if (! main) return;
        const auto& fam = session.family();
        const Tables tb = session.tables();
        for (std::size_t i = 0; i < fam.size() && i < famPats.size(); ++i)
            if (fam[i])
                famPats[i] = std::make_shared<const Pattern> (buildPattern (session.state(), *fam[i], main->pools, tb));
        famOf = fam;
    }

    // fullQuality (index.html:356-362)
    void fullPass()
    {
        fullWanted = false;
        if (main && main->fast)
        {
            auto p = std::make_shared<Products> (*main);
            fullQuality (*p, session.state(), kEngineRate);
            main = std::move (p);
        }
        if (famStale) makeThumbs();
    }

    // flush (index.html:343-355). full: the room at once, not 160 ms later.
    void refresh (bool full)
    {
        note();
        session.flush();
        session.setFamDirty (false);
        const int d = pend;
        pend = 0;
        if (d != 0 && session.hasSource())
        {
            const State& S = session.state();
            if (d == 2 || ! main)
            {
                main = std::make_shared<const Products> (computeProducts (S, session.rset(), session.slices(), session.rhythm(),
                                                                          kEngineRate, ! full));
                famStale = true;
            }
            else
            {
                auto p = std::make_shared<Products> (*main);
                remix (*p, S, kEngineRate, ! full);
                main = std::move (p);
            }
            plan = std::make_shared<const ExportPlan> (exportPlan (session.sourceName(), S, *main));
        }
        if (full)
            fullPass();
        else if ((main && main->fast) || (famStale && main))
        {
            if (d != 0 || ! fullWanted) fullAt = Clock::now() + kFullDelay;
            fullWanted = true;
        }
    }

    // Everything that waits is done now: the cut, the beat, the room.
    void settle()
    {
        if (resliceWanted) doReslice();
        syncSlices();
        refresh (true);
    }

    void sendLoop()
    {
        const Products* cur = audition ? audition.get() : main.get();
        const State& S = session.state();
        if (cur == nullptr || ! cur->mix)
        {
            // A project without a source was loaded over a playing loop: the player gets an empty loop (silence)
            // and no loop is kept for a sink that comes later. With a source the new beat follows at once, the old
            // loop plays till then.
            if (lastMix == nullptr || session.hasSource()) return;
            lastMix.reset();
            lastBpm = 0;
            lastBars = 0;
            LoopData d { std::make_shared<const std::vector<float>>(), S.bpm, S.bars, ++loopGen, false };
            const std::lock_guard<std::mutex> lock (sinkM);
            lastLoop.reset();
            if (loopSink) loopSink (std::move (d));
            return;
        }
        if (cur->mix == lastMix && S.bpm == lastBpm && S.bars == lastBars) return;
        lastMix = cur->mix;
        lastBpm = S.bpm;
        lastBars = S.bars;
        LoopData d { cur->mix, S.bpm, S.bars, ++loopGen, cur->fast };
        const std::lock_guard<std::mutex> lock (sinkM);
        lastLoop = d;
        if (loopSink) loopSink (std::move (d));
    }

    void publish()
    {
        syncSlices();
        sendLoop();

        auto s = std::make_shared<UiSnapshot>();
        const State& S = session.state();
        s->generation = ++generation;
        s->hasSource = session.hasSource();
        s->sourceName = session.sourceName();
        s->S = S;
        s->R = std::make_shared<const RSet> (session.rset());
        s->slices = sliceData;
        const auto sl = session.slices();
        s->sliceInfo.reserve (sl.size());
        for (const Slice& x : sl) s->sliceInfo.push_back ({ x.cls, x.off, x.fav, x.score });
        if (const Rhythm* r = session.rhythm()) s->rhythm = *r;
        s->main = main;
        s->audition = audition;
        s->heldChild = held;
        const auto& fam = session.family();
        for (std::size_t i = 0; i < s->family.size(); ++i)
        {
            FamilySlot& slot = s->family[i];
            slot.present = i < fam.size() && fam[i].has_value();
            if (slot.present && i < famOf.size() && famOf[i] && std::memcmp (&*famOf[i], &*fam[i], sizeof (RSet)) == 0)
                slot.pat = famPats[i];
        }
        s->canUndo = session.undoDepth() > 0;
        s->canRedo = session.redoDepth() > 0;
        s->inGesture = gesture;
        s->hostTempo = session.hostTempo();
        s->hostSync = hostSync;
        s->playWanted = playWanted;
        s->loading = loading;
        s->message = message;
        s->messageId = messageId;
        if (s->hasSource)
        {
            s->exportPlan = plan;
            s->takeText = tt::takeText (s->sourceName);
            s->metaText = tt::metaText (S, sl.size());
        }
        s->loopGeneration = loopGen;

        play.wantPlay.store (playWanted || held >= 0, std::memory_order_relaxed);
        {
            const std::lock_guard<std::mutex> lock (snapM);
            snap = std::move (s);
        }
        if (mode == Mode::Inline)
            callListeners();
        else if (notifier && juce::MessageManager::getInstanceWithoutCreating() != nullptr)
            notifier->triggerAsyncUpdate();
    }

    void callListeners()
    {
        const std::vector<Listener*> copy = listeners;
        for (Listener* l : copy)
            if (std::find (listeners.begin(), listeners.end(), l) != listeners.end()) l->engineChanged();
    }

    // ---------- the state ----------
    std::vector<uint8_t> packState()
    {
        if (resliceWanted) doReslice();            // the saved kit must be of the saved cut
        ProjectData p;
        json::Value v = session.toJson();
        if (! hostSync) v.set ("hostSync", false);   // only when off: a project with sync on is the bytes it always was
        if (! json::tryWrite (v, p.json)) return {};
        p.name = session.sourceName();
        p.source = session.source();
        p.sr = kEngineRate;
        return packProject (p);
    }

    bool applyProject (ProjectData&& p)
    {
        std::string err;
        const json::Value v = json::parse (p.json, err);
        if (! err.empty())
        {
            setMessage ("project data is damaged: " + err);
            return false;
        }
        Session fresh (session.rngState(), kEngineRate, false);
        if (! fresh.fromJson (v, err))
        {
            setMessage ("project data is damaged: " + err);
            return false;
        }
        if (! p.source.empty() && p.sr != kEngineRate)      // not written by this version: bring it to the engine's rate
        {
            p.source = prepareSource (std::vector<std::vector<float>> { std::move (p.source) }, p.sr, kEngineRate).x;
            quantize24 (p.source);
        }
        if (! p.source.empty())
        {
            std::string name = fresh.sourceName().empty() ? p.name : fresh.sourceName();
            fresh.restoreSource (std::move (p.source), std::move (name));
            // The family is not saved: a new litter, and the random stream goes on from where it was saved, so the
            // same project gives the same bytes again.
            const uint32_t rs = fresh.rngState();
            fresh.makeLitter();
            fresh.setRngState (rs);
        }
        session = std::move (fresh);
        hostSync = v.boolean ("hostSync", true);
        main.reset();
        dropAudition();
        plan.reset();
        famPats = {};
        famOf.clear();
        gesture = false;
        resliceWanted = false;
        fullWanted = false;
        cutChanged = true;
        famStale = true;
        pend = 2;
        applyHost();
        return true;
    }

    std::vector<ExportFile> makeExport (ExportKind kind)                                             // index.html:980-995
    {
        settle();
        std::vector<ExportFile> out;
        if (! session.hasSource() || ! main) return out;
        const State& S = session.state();
        const std::string& name = session.sourceName();
        switch (kind)
        {
            case ExportKind::wav:   out.push_back (beatWav (name, S, *main, kEngineRate)); break;
            case ExportKind::stems: out = stemFiles (name, S, *main, kEngineRate); break;
            case ExportKind::kit:   out = kitFiles (name, S, *main, session.slices(), kEngineRate); break;
            case ExportKind::midi:  out.push_back (midiBytes (name, S, *main)); break;
        }
        return out;
    }

    // ---------- running the work ----------
    // Inline: after every call. The room and the thumbnails at once.
    void afterInline()
    {
        settle();
        publish();
    }

    void enqueue (std::function<void()> fn, uint64_t k = 0)
    {
        {
            const std::lock_guard<std::mutex> lock (qM);
            if (k != 0 && ! queue.empty() && queue.back().key == k)
                queue.back().fn = std::move (fn);
            else
                queue.push_back ({ std::move (fn), k });
            play.busy.store (true, std::memory_order_relaxed);
        }
        qCv.notify_one();
    }

    // Does fn where the commands are done and gives its result back.
    template <typename R>
    R sync (std::function<R()> fn)
    {
        if (mode == Mode::Inline)
        {
            R r = fn();
            afterInline();
            return r;
        }
        auto p = std::make_shared<std::promise<R>>();
        std::future<R> f = p->get_future();
        enqueue ([p, work = std::move (fn)]
        {
            try { p->set_value (work()); }
            catch (...) { p->set_value (R {}); }
        });
        return f.get();
    }

    void post (std::function<void()> fn, uint64_t k = 0)
    {
        if (mode == Mode::Inline)
        {
            fn();
            afterInline();
            return;
        }
        enqueue (std::move (fn), k);
    }

    void workerLoop()
    {
        std::unique_lock<std::mutex> lock (qM);
        for (;;)
        {
            if (quit) break;
            if (! queue.empty())
            {
                working = true;
                std::deque<Task> batch;
                batch.swap (queue);
                lock.unlock();
                for (Task& t : batch) t.fn();
                batch.clear();                     // the functions die here, not under the lock
                refresh (false);
                publish();
                lock.lock();
                continue;
            }
            const bool due = resliceWanted || fullWanted;
            if (! due)
            {
                working = false;
                play.busy.store (false, std::memory_order_relaxed);
                idleCv.notify_all();
                qCv.wait (lock);
                continue;
            }
            const Clock::time_point at = resliceWanted ? resliceAt : fullAt;
            if (Clock::now() < at)
            {
                qCv.wait_until (lock, at);
                continue;
            }
            working = true;
            lock.unlock();
            if (resliceWanted)
            {
                doReslice();
                refresh (false);
            }
            else
                fullPass();
            publish();
            lock.lock();
        }
    }
};

// ===================================================================================================================
Engine::Engine (Mode mode, uint32_t seed)
{
    if (seed == 0)
    {
        std::random_device rd;
        seed = static_cast<uint32_t> (rd()) | 1u;
    }
    d_ = std::make_unique<Impl> (mode, seed);
    d_->publish();                                  // the empty snapshot: snapshot() is never null
    if (mode == Mode::Threaded)
    {
        d_->notifier = std::make_unique<Notifier>();
        d_->notifier->fn = [impl = d_.get()] { impl->callListeners(); };
        d_->worker = std::thread ([impl = d_.get()] { impl->workerLoop(); });
    }
}

Engine::~Engine()
{
    if (d_->worker.joinable())
    {
        {
            const std::lock_guard<std::mutex> lock (d_->qM);
            d_->quit = true;
        }
        d_->qCv.notify_all();
        d_->worker.join();
    }
    if (d_->notifier) d_->notifier->cancelPendingUpdate();
}

Engine::Mode Engine::mode() const noexcept { return d_->mode; }

std::shared_ptr<const UiSnapshot> Engine::snapshot() const
{
    const std::lock_guard<std::mutex> lock (d_->snapM);
    return d_->snap;
}

void Engine::post (Command command)
{
    const uint64_t k = mergeKey (command);
    d_->post ([impl = d_.get(), c = std::move (command)] { impl->run (c); }, k);
}

void Engine::edit (Recalc recalc, bool undoStep, std::function<void (tt::Session&)> fn)
{
    d_->post ([impl = d_.get(), recalc, undoStep, work = std::move (fn)] { impl->runEdit (recalc, undoStep, work); });
}

void Engine::beginGesture() { d_->post ([impl = d_.get()] { impl->gestureBegin(); }); }
void Engine::endGesture() { d_->post ([impl = d_.get()] { impl->gesture = false; }); }
void Engine::cancelGesture() { d_->post ([impl = d_.get()] { impl->gestureCancel(); }); }

PlayView& Engine::playView() noexcept { return d_->play; }

void Engine::addListener (Listener* listener)
{
    if (listener != nullptr && std::find (d_->listeners.begin(), d_->listeners.end(), listener) == d_->listeners.end())
        d_->listeners.push_back (listener);
}

void Engine::removeListener (Listener* listener)
{
    auto& v = d_->listeners;
    v.erase (std::remove (v.begin(), v.end(), listener), v.end());
}

std::vector<tt::ExportFile> Engine::exportFiles (ExportKind kind)
{
    return d_->sync<std::vector<tt::ExportFile>> ([impl = d_.get(), kind] { return impl->makeExport (kind); });
}

std::vector<uint8_t> Engine::saveState()
{
    return d_->sync<std::vector<uint8_t>> ([impl = d_.get()] { return impl->packState(); });
}

bool Engine::loadState (std::span<const uint8_t> blob)
{
    auto r = std::make_shared<UnpackResult> (unpackProject (blob));
    if (! r->ok)
    {
        d_->post ([impl = d_.get(), r] { impl->setMessage (r->error); });
        return false;
    }
    if (d_->mode == Mode::Inline)
        return d_->sync<bool> ([impl = d_.get(), r] { return impl->applyProject (std::move (r->project)); });
    d_->post ([impl = d_.get(), r] { impl->applyProject (std::move (r->project)); });
    return true;
}

void Engine::setLoopSink (std::function<void (LoopData)> sink)
{
    const std::lock_guard<std::mutex> lock (d_->sinkM);
    d_->loopSink = std::move (sink);
    if (d_->loopSink && d_->lastLoop) d_->loopSink (*d_->lastLoop);
}

void Engine::setShotSink (std::function<void (ShotData)> sink)
{
    const std::lock_guard<std::mutex> lock (d_->sinkM);
    d_->shotSink = std::move (sink);
}

bool Engine::waitUntilIdle (int timeoutMs)
{
    if (d_->mode == Mode::Inline) return true;
    std::unique_lock<std::mutex> lock (d_->qM);
    return d_->idleCv.wait_for (lock, std::chrono::milliseconds (timeoutMs),
                                [this] { return d_->queue.empty() && ! d_->working; });
}

} // namespace tt::plugin
