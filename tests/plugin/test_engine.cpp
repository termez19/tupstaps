// The engine between the core and the plugin: commands in, snapshots and loops out. The Inline mode does a command
// at once; one test runs the worker thread.
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <juce_core/juce_core.h>

#include "core/json.h"
#include "core/state_json.h"
#include "plugin/engine/Engine.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using tt::test::plugin_support::PluginTestFixture;

namespace
{
    std::unique_ptr<Engine> kitchen (uint32_t seed = 77)
    {
        auto e = std::make_unique<Engine> (Engine::Mode::Inline, seed);
        e->post (cmd::Demo { "kitchen" });
        return e;
    }

    std::string text (const tt::Pattern& p) { return tt::json::write (tt::toJson (p)); }
    std::string text (const tt::State& s) { return tt::json::write (tt::toJson (s)); }

    std::size_t hits (const tt::Pattern& p)
    {
        std::size_t n = 0;
        for (const auto& l : p.lanes) n += l.hits.size();
        return n;
    }

    bool sameBits (const tt::Buffer& a, const tt::Buffer& b)
    {
        return a && b && a->size() == b->size() && std::memcmp (a->data(), b->data(), a->size() * sizeof (float)) == 0;
    }

    bool hasSound (const tt::Buffer& b)
    {
        if (! b) return false;
        for (float v : *b)
            if (v != 0.0f) return true;
        return false;
    }

    struct Counter final : EngineApi::Listener
    {
        int n = 0;
        void engineChanged() override { ++n; }
    };

    struct Loops
    {
        std::mutex m;
        std::vector<LoopData> got;
        void attach (Engine& e)
        {
            e.setLoopSink ([this] (LoopData d)
            {
                const std::lock_guard<std::mutex> lock (m);
                got.push_back (std::move (d));
            });
        }
    };
}

TEST_CASE ("engine: an empty engine has a snapshot and no beat", "[plugin][engine]")
{
    Engine e (Engine::Mode::Inline, 5);
    auto s = e.snapshot();
    REQUIRE (s != nullptr);
    REQUIRE_FALSE (s->hasSource);
    REQUIRE (s->main == nullptr);
    REQUIRE (s->current() == nullptr);
    REQUIRE (s->slices != nullptr);
    REQUIRE (s->slices->empty());
    REQUIRE (s->R != nullptr);
    REQUIRE (s->exportPlan == nullptr);
    REQUIRE_FALSE (s->canUndo);
    REQUIRE (e.exportFiles (ExportKind::wav).empty());

    // commands without a source do not break anything
    e.post (cmd::Dice { DiceKind::all });
    e.post (cmd::SetParam { Param::bars, 2.0 });
    e.post (cmd::StepClick { 0, 0, false });
    e.post (cmd::Audition { 0, true });
    e.post (cmd::ShotSlice { 0 });
    e.post (cmd::Undo {});
    auto s2 = e.snapshot();
    REQUIRE (s2->S.bars == 2);
    REQUIRE (s2->main == nullptr);
    REQUIRE (s2->generation > s->generation);
}

TEST_CASE ("engine: the kitchen demo with a fixed seed gives a beat", "[plugin][engine]")
{
    auto e = kitchen();
    auto s = e->snapshot();
    REQUIRE (s->hasSource);
    REQUIRE (s->sourceName == "kitchen demo");
    REQUIRE (s->main != nullptr);
    REQUIRE_FALSE (s->main->fast);                 // Inline: the room at once
    REQUIRE (hits (s->main->pat) > 0);
    REQUIRE (s->main->stems != nullptr);
    REQUIRE (hasSound (s->main->mix));
    REQUIRE (s->main->peak > 0.0);
    REQUIRE_FALSE (s->slices->empty());
    REQUIRE (s->sliceInfo.size() == s->slices->size());
    REQUIRE (s->exportPlan != nullptr);
    REQUIRE_FALSE (s->takeText.empty());
    REQUIRE_FALSE (s->metaText.empty());
    REQUIRE_FALSE (s->message.empty());
    REQUIRE_FALSE (s->canUndo);                    // a new source clears the stacks
    for (const FamilySlot& slot : s->family)
    {
        REQUIRE (slot.present);
        REQUIRE (slot.pat != nullptr);
        REQUIRE (slot.pat->steps == s->main->pat.steps);
    }

    // the same seed: the same beat, bit for bit
    auto e2 = kitchen();
    auto t = e2->snapshot();
    REQUIRE (text (t->S) == text (s->S));
    REQUIRE (text (t->main->pat) == text (s->main->pat));
    REQUIRE (sameBits (t->main->mix, s->main->mix));

    // another seed: another beat
    auto e3 = kitchen (78);
    REQUIRE (text (e3->snapshot()->main->pat) != text (s->main->pat));
}

TEST_CASE ("engine: dice changes the beat and undo brings it back", "[plugin][engine]")
{
    auto e = kitchen();
    auto a = e->snapshot();
    e->post (cmd::Dice { DiceKind::all });
    auto b = e->snapshot();
    REQUIRE (b->canUndo);
    REQUIRE ((text (b->main->pat) != text (a->main->pat) || text (b->S) != text (a->S)));
    REQUIRE_FALSE (sameBits (b->main->mix, a->main->mix));

    e->post (cmd::Undo {});
    auto c = e->snapshot();
    REQUIRE (text (c->S) == text (a->S));
    REQUIRE (text (c->main->pat) == text (a->main->pat));
    REQUIRE (sameBits (c->main->mix, a->main->mix));
    REQUIRE_FALSE (c->canUndo);
    REQUIRE (c->canRedo);

    e->post (cmd::Redo {});
    auto d = e->snapshot();
    REQUIRE (text (d->main->pat) == text (b->main->pat));
    REQUIRE (sameBits (d->main->mix, b->main->mix));

    // every dice button makes one undo step
    for (DiceKind k : { DiceKind::kit, DiceKind::groove, DiceKind::sound, DiceKind::nudge })
        e->post (cmd::Dice { k });
    for (int i = 0; i < 5; ++i)
    {
        REQUIRE (e->snapshot()->canUndo);
        e->post (cmd::Undo {});
    }
    REQUIRE_FALSE (e->snapshot()->canUndo);
    REQUIRE (text (e->snapshot()->main->pat) == text (a->main->pat));
}

TEST_CASE ("engine: a gesture of 20 slider moves is one undo step", "[plugin][engine]")
{
    auto e = kitchen();
    const double was = e->snapshot()->S.swing;
    e->beginGesture();
    REQUIRE (e->snapshot()->inGesture);
    for (int i = 1; i <= 20; ++i)
        e->post (cmd::SetParam { Param::swing, 0.02 * i });
    e->post (cmd::Undo {});                        // undo is off while a gesture runs (index.html:326)
    e->endGesture();
    auto s = e->snapshot();
    REQUIRE_FALSE (s->inGesture);
    REQUIRE (s->S.swing == 0.02 * 20);
    REQUIRE (s->canUndo);

    e->post (cmd::Undo {});
    s = e->snapshot();
    REQUIRE (s->S.swing == was);
    REQUIRE_FALSE (s->canUndo);

    // outside a gesture every command is its own step
    e->post (cmd::SetParam { Param::swing, 0.5 });
    e->post (cmd::SetParam { Param::swing, 0.6 });
    e->post (cmd::Undo {});
    REQUIRE (e->snapshot()->S.swing == 0.5);
    e->post (cmd::Undo {});
    REQUIRE (e->snapshot()->S.swing == was);

    // a cancelled gesture leaves no change and no undo step
    const double db = e->snapshot()->S.lanes[1].db;
    e->beginGesture();
    e->post (cmd::SetLaneParam { 1, LaneParam::db, -12.0 });
    REQUIRE (e->snapshot()->S.lanes[1].db == -12.0);
    e->cancelGesture();
    s = e->snapshot();
    REQUIRE (s->S.lanes[1].db == db);
    REQUIRE_FALSE (s->canUndo);
}

TEST_CASE ("engine: edit with a function changes S and makes an undo step", "[plugin][engine]")
{
    auto e = kitchen();
    auto a = e->snapshot();
    e->edit (Recalc::pattern, true, [] (tt::Session& s) { s.state().push = 1.7; });
    auto b = e->snapshot();
    REQUIRE (b->S.push == 1.7);
    REQUIRE (b->canUndo);
    REQUIRE (b->main != a->main);                  // made again

    e->edit (Recalc::none, false, [] (tt::Session& s) { s.state().tempoLock = true; });
    auto c = e->snapshot();
    REQUIRE (c->S.tempoLock);
    REQUIRE (c->main == b->main);                  // nothing made again

    e->edit (Recalc::mix, false, [] (tt::Session& s)
    {
        s.state().lanes[0].db = -12.0;             // the balance of the lanes changes, whatever lanes play
        s.state().lanes[1].db = 3.0;
        s.state().lanes[2].db = -20.0;
        s.state().lanes[3].db = -3.0;
    });
    auto d = e->snapshot();
    REQUIRE (d->main != c->main);
    REQUIRE (d->main->stems == c->main->stems);    // only the mix
    REQUIRE_FALSE (sameBits (d->main->mix, c->main->mix));

    e->post (cmd::Undo {});                        // one step: the one of the first edit
    auto u = e->snapshot();
    REQUIRE (u->S.push == a->S.push);
    REQUIRE_FALSE (u->canUndo);

    e->edit (Recalc::none, false, [] (tt::Session&) { throw 1; });   // a failing edit is a message, not a crash
    REQUIRE (e->snapshot()->messageId > u->messageId);
}

TEST_CASE ("engine: the controls of the page reach S", "[plugin][engine]")
{
    auto e = kitchen();
    e->post (cmd::SetParam { Param::bars, 2.0 });
    e->post (cmd::SetParam { Param::bars, 3.0 });                   // not a length of the page: ignored
    e->post (cmd::SetParam { Param::swingGrid, 8.0 });
    e->post (cmd::SetParam { Param::kitSize, 5.0 });
    e->post (cmd::SetParam { Param::dirtAmt, 0.4 });
    e->post (cmd::SetParam { Param::tapePitch, 99.0 });             // kept in the range
    e->post (cmd::SetDirtChar { "fold" });
    e->post (cmd::SetDirtChar { "nope" });
    e->post (cmd::SetSnd { 2, SndParam::pitch, 3.0 });
    e->post (cmd::SetLaneParam { 0, LaneParam::mute, 1.0 });
    e->post (cmd::SetLaneParam { 3, LaneParam::lock, 1.0 });
    e->post (cmd::SetLaneParam { 4, LaneParam::tape, 1.0 });
    e->post (cmd::SetLaneParam { 9, LaneParam::db, 1.0 });          // no such lane
    e->post (cmd::CurveShape { CurveId::density, "rise" });
    auto s = e->snapshot();
    REQUIRE (s->S.bars == 2);
    REQUIRE (s->S.swingGrid == 8);
    REQUIRE (s->S.kitSize == 5);
    REQUIRE (s->S.dirt.amt == 0.4);
    REQUIRE (s->S.tape.pitch == 12.0);
    REQUIRE (s->S.dirt.ch == "fold");
    REQUIRE (s->S.snd[2].pitch == 3.0);
    REQUIRE (s->S.lanes[0].mute);
    REQUIRE (s->S.lanes[3].lock);
    REQUIRE (s->S.tape.lanes[4]);
    REQUIRE (s->main->pat.steps == 32);

    // curves
    const std::size_t n = s->S.curves.density.size();
    e->post (cmd::AddPoint { CurveId::density, 0.37, 0.5, "off", true });
    REQUIRE (e->snapshot()->S.curves.density.size() == n + 1);
    e->post (cmd::MovePoint { CurveId::density, 0, 0.0, 0.25 });
    REQUIRE (e->snapshot()->S.curves.density[0].y == 0.25);
    e->post (cmd::RemovePoint { CurveId::density, 0 });             // the first dot stays
    REQUIRE (e->snapshot()->S.curves.density.size() == n + 1);
    e->post (cmd::RemovePoint { CurveId::density, 1 });
    REQUIRE (e->snapshot()->S.curves.density.size() == n);
    e->post (cmd::SetCurve { CurveId::repeat, std::vector<tt::CurvePt> { tt::CurvePt { 0.0, 0.1 }, tt::CurvePt { 1.0, 0.9 } } });
    REQUIRE (e->snapshot()->S.curves.repeat.size() == 2);
    e->post (cmd::SetCurve { CurveId::repeat, std::vector<tt::CurvePt> { tt::CurvePt { 0.0, 0.1 } } });   // not a curve: ignored
    REQUIRE (e->snapshot()->S.curves.repeat.size() == 2);

    // a step: on, then free again
    auto before = e->snapshot();
    int lane = -1, step = -1;
    for (int l = 0; l < tt::kLanes && lane < 0; ++l)
        if (! before->main->pat.lanes[static_cast<std::size_t> (l)].hits.empty())
        {
            lane = l;
            step = before->main->pat.lanes[static_cast<std::size_t> (l)].hits.front().s;
        }
    REQUIRE (lane >= 0);
    e->post (cmd::StepClick { lane, step, false });
    auto after = e->snapshot();
    REQUIRE (after->S.forced[static_cast<std::size_t> (lane)][static_cast<std::size_t> (step)] == 0);
    e->post (cmd::FreeSteps {});
    REQUIRE (e->snapshot()->S.forced == tt::kNoForced);

    // the flags of a slice
    e->post (cmd::SliceFlag { 0, SliceAction::off });
    REQUIRE (e->snapshot()->sliceInfo[0].off);
    e->post (cmd::SliceFlag { 0, SliceAction::fav });
    REQUIRE (e->snapshot()->sliceInfo[0].fav);
    REQUIRE_FALSE (e->snapshot()->sliceInfo[0].off);

    // the sensitivity cuts the source again: new slices, the old snapshot keeps its own
    auto cut1 = e->snapshot();
    e->post (cmd::SetParam { Param::sens, 0.9 });
    auto cut2 = e->snapshot();
    REQUIRE (cut2->slices != cut1->slices);
    REQUIRE (cut2->sliceInfo.size() == cut2->slices->size());
    REQUIRE (cut1->sliceInfo.size() == cut1->slices->size());
}

TEST_CASE ("engine: listeners, the loop sink and shots", "[plugin][engine]")
{
    auto e = kitchen();
    Counter counter;
    e->addListener (&counter);
    Loops loops;
    loops.attach (*e);
    REQUIRE (loops.got.size() == 1);               // the current loop at once
    auto s = e->snapshot();
    REQUIRE (loops.got[0].mix == s->main->mix);
    REQUIRE (loops.got[0].bpm == s->S.bpm);
    REQUIRE (loops.got[0].bars == s->S.bars);
    REQUIRE (loops.got[0].generation == s->loopGeneration);

    e->post (cmd::Dice { DiceKind::groove });
    REQUIRE (counter.n == 1);
    REQUIRE (loops.got.size() == 2);
    s = e->snapshot();
    REQUIRE (loops.got[1].mix == s->main->mix);
    REQUIRE (loops.got[1].generation > loops.got[0].generation);
    REQUIRE (loops.got[1].generation == s->loopGeneration);

    e->post (cmd::Play { true });                  // no new sound: no new loop
    REQUIRE (loops.got.size() == 2);
    REQUIRE (e->snapshot()->playWanted);
    REQUIRE (e->playView().wantPlay.load());
    e->post (cmd::Play { false });
    REQUIRE_FALSE (e->playView().wantPlay.load());

    // by hand, as a UI state does it
    e->playView().playing.store (true);
    e->playView().phase.store (0.25f);
    REQUIRE (e->playView().phase.load() == 0.25f);

    std::vector<ShotData> shots;
    e->setShotSink ([&shots] (ShotData d) { shots.push_back (std::move (d)); });
    e->post (cmd::ShotSlice { 0 });
    REQUIRE (shots.size() == 1);
    REQUIRE (*shots[0].data == (*s->slices)[0].data);
    e->post (cmd::ShotSlice { 100000 });
    REQUIRE (shots.size() == 1);
    int lane = 0;
    while (lane < tt::kLanes && s->main->pat.lanes[static_cast<std::size_t> (lane)].hits.empty()) ++lane;
    REQUIRE (lane < tt::kLanes);
    e->post (cmd::ShotHit { lane, s->main->pat.lanes[static_cast<std::size_t> (lane)].hits.front().s });
    REQUIRE (shots.size() == 2);
    REQUIRE_FALSE (shots[1].data->empty());

    e->removeListener (&counter);
    const int n = counter.n;
    e->post (cmd::Dice { DiceKind::sound });
    REQUIRE (counter.n == n);
    e->setLoopSink (nullptr);
    e->setShotSink (nullptr);
}

TEST_CASE ("engine: a held child plays instead of the beat, a taken one becomes it", "[plugin][engine]")
{
    auto e = kitchen();
    Loops loops;
    loops.attach (*e);
    auto a = e->snapshot();

    e->post (cmd::Audition { 2, true });
    auto b = e->snapshot();
    REQUIRE (b->heldChild == 2);
    REQUIRE (b->audition != nullptr);
    REQUIRE_FALSE (b->audition->fast);
    REQUIRE (b->current() == b->audition.get());
    REQUIRE (b->main == a->main);
    REQUIRE (text (b->audition->pat) == text (*a->family[2].pat));
    REQUIRE (e->playView().wantPlay.load());       // a held slot plays (index.html:1402)
    REQUIRE (loops.got.back().mix == b->audition->mix);

    e->post (cmd::Audition { 2, false });
    auto c = e->snapshot();
    REQUIRE (c->heldChild == -1);
    REQUIRE (c->audition == nullptr);
    REQUIRE_FALSE (e->playView().wantPlay.load());
    REQUIRE (loops.got.back().mix == c->main->mix);
    REQUIRE (loops.got.size() == 3);

    e->post (cmd::TakeChild { 2 });
    auto d = e->snapshot();
    REQUIRE_FALSE (d->family[2].present);
    REQUIRE (d->family[1].present);
    REQUIRE (d->canUndo);
    REQUIRE (text (d->main->pat) == text (b->audition->pat));
    REQUIRE (sameBits (d->main->mix, b->audition->mix));
    e->post (cmd::Audition { 2, true });           // nothing to hold
    REQUIRE (e->snapshot()->heldChild == -1);

    e->post (cmd::NewLitter {});
    auto f = e->snapshot();
    for (const FamilySlot& slot : f->family)
    {
        REQUIRE (slot.present);
        REQUIRE (slot.pat != nullptr);
    }
    REQUIRE (text (*f->family[0].pat) != text (*a->family[0].pat));
}

TEST_CASE ("engine: the tempo of the host sets the beat and is not an undo step", "[plugin][engine]")
{
    auto e = kitchen();
    auto a = e->snapshot();
    REQUIRE_FALSE (a->hostTempo);

    e->post (cmd::SetHostTempo { 133.5 });
    auto b = e->snapshot();
    REQUIRE (b->hostTempo);
    REQUIRE (b->S.bpm == 133.5);
    REQUIRE_FALSE (b->canUndo);
    REQUIRE (b->main != a->main);

    e->post (cmd::SetParam { Param::bpm, 90.0 });  // the slider does not move
    REQUIRE (e->snapshot()->S.bpm == 133.5);
    e->post (cmd::Dice { DiceKind::all });         // a style does not touch the tempo
    REQUIRE (e->snapshot()->S.bpm == 133.5);
    e->post (cmd::SetHostTempo { 140.0 });
    e->post (cmd::Undo {});                        // the step of the dice: the tempo stays the host's
    REQUIRE (e->snapshot()->S.bpm == 140.0);
    REQUIRE_FALSE (e->snapshot()->canUndo);

    e->post (cmd::SetHostTempo { 5000.0 });
    REQUIRE (e->snapshot()->S.bpm == 400.0);
    e->post (cmd::SetHostTempo { std::nullopt });
    REQUIRE_FALSE (e->snapshot()->hostTempo);
    e->post (cmd::SetParam { Param::bpm, 90.0 });
    REQUIRE (e->snapshot()->S.bpm == 90.0);
}

TEST_CASE ("engine: export gives the files of the tiles", "[plugin][engine]")
{
    auto e = kitchen();
    auto s = e->snapshot();
    const auto wav = e->exportFiles (ExportKind::wav);
    REQUIRE (wav.size() == 1);
    REQUIRE (wav[0].name == s->exportPlan->beatName);
    REQUIRE (wav[0].bytes.size() > 44);
    const auto midi = e->exportFiles (ExportKind::midi);
    REQUIRE (midi.size() == 1);
    REQUIRE (midi[0].name == s->exportPlan->midiName);
    REQUIRE (e->exportFiles (ExportKind::stems).size() == s->exportPlan->stems.size());
    REQUIRE (e->exportFiles (ExportKind::kit).size() == s->exportPlan->kit.size());
}

TEST_CASE ("engine: a file becomes the source, a bad file is a message", "[plugin][engine]")
{
    auto e = kitchen();
    const auto wav = e->exportFiles (ExportKind::wav);
    REQUIRE (wav.size() == 1);
    const juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                               .getChildFile ("zz_tt_engine_" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
    REQUIRE (dir.createDirectory().wasOk());
    const juce::File file = dir.getChildFile ("my loop.wav");
    REQUIRE (file.replaceWithData (wav[0].bytes.data(), wav[0].bytes.size()));

    Engine e2 (Engine::Mode::Inline, 3);
    e2.post (cmd::LoadFile { file.getFullPathName().toStdString() });
    auto s = e2.snapshot();
    REQUIRE (s->hasSource);
    REQUIRE (s->sourceName == "my loop");
    REQUIRE_FALSE (s->loading);
    REQUIRE (s->main != nullptr);
    REQUIRE (hits (s->main->pat) > 0);

    // a file that is not there, a file that is not audio, a path that is not one: a message, the beat stays
    const juce::File junk = dir.getChildFile ("junk.wav");
    REQUIRE (junk.replaceWithText ("this is not audio"));
    for (const std::string& path : { dir.getChildFile ("nothing.wav").getFullPathName().toStdString(),
                                     junk.getFullPathName().toStdString(), std::string ("not a path") })
    {
        auto before = e2.snapshot();
        e2.post (cmd::LoadFile { path });
        auto after = e2.snapshot();
        REQUIRE (after->messageId > before->messageId);
        REQUIRE_FALSE (after->message.empty());
        REQUIRE (after->main == before->main);
        REQUIRE (after->sourceName == "my loop");
    }
    auto before = e2.snapshot();
    e2.post (cmd::Demo { "no such demo" });
    REQUIRE (e2.snapshot()->messageId > before->messageId);
    REQUIRE (e2.snapshot()->main == before->main);

    REQUIRE (dir.deleteRecursively());
}

TEST_CASE_METHOD (PluginTestFixture, "engine: the worker thread does 200 commands and ends in a full beat", "[plugin][engine][threads]")
{
    Loops loops;
    {
        Engine e (Engine::Mode::Threaded, 77);
        REQUIRE (e.snapshot() != nullptr);
        loops.attach (e);
        e.post (cmd::Demo { "kitchen" });

        double lastSwing = 0;
        for (int i = 0; i < 200; ++i)
        {
            switch (i % 10)
            {
                case 0: e.post (cmd::Dice { DiceKind::groove }); break;
                case 1: e.beginGesture(); break;
                case 2: case 3: case 4:
                    lastSwing = 0.001 * i;
                    e.post (cmd::SetParam { Param::swing, lastSwing });
                    break;
                case 5: e.endGesture(); break;
                case 6: e.post (cmd::SetLaneParam { i % 5, LaneParam::db, -0.1 * i }); break;
                case 7: e.edit (Recalc::pattern, true, [i] (tt::Session& s) { s.state().push = 0.5 + 0.005 * i; }); break;
                case 8: e.post (cmd::Undo {}); break;
                default: e.post (cmd::SetParam { Param::sens, 0.4 + 0.001 * i }); break;
            }
            if (i % 37 == 0) (void) e.snapshot();          // reading while the worker writes
            if (i == 120) (void) e.saveState();            // waits for the worker in the middle
        }
        e.post (cmd::SetParam { Param::swing, 0.21 });

        REQUIRE (e.waitUntilIdle (120000));
        REQUIRE_FALSE (e.playView().busy.load());
        auto s = e.snapshot();
        REQUIRE (s->hasSource);
        REQUIRE (s->S.swing == 0.21);
        REQUIRE (s->S.sens == 0.4 + 0.001 * 199);
        REQUIRE (s->main != nullptr);
        REQUIRE_FALSE (s->main->fast);                     // the full pass has run
        REQUIRE (hasSound (s->main->mix));
        REQUIRE (s->sliceInfo.size() == s->slices->size());
        REQUIRE (s->main->pat.steps == s->S.bars * 16);
        for (const FamilySlot& slot : s->family)
        {
            REQUIRE (slot.present);
            REQUIRE (slot.pat != nullptr);
        }
        {
            const std::lock_guard<std::mutex> lock (loops.m);
            REQUIRE_FALSE (loops.got.empty());
            for (std::size_t i = 1; i < loops.got.size(); ++i)
                REQUIRE (loops.got[i].generation > loops.got[i - 1].generation);
            REQUIRE (loops.got.back().mix == s->main->mix);
            REQUIRE (loops.got.back().generation == s->loopGeneration);
            REQUIRE_FALSE (loops.got.back().fast);
        }

        // the same beat as the same state makes in one go
        const auto blob = e.saveState();
        REQUIRE_FALSE (blob.empty());
        Engine check (Engine::Mode::Inline, 1);
        REQUIRE (check.loadState (blob));
        REQUIRE (text (check.snapshot()->main->pat) == text (s->main->pat));
        REQUIRE (sameBits (check.snapshot()->main->mix, s->main->mix));

        e.post (cmd::Demo { "junk drawer" });              // destroyed while it works
        e.post (cmd::Dice { DiceKind::all });
    }
    SUCCEED();
}
