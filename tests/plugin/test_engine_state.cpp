// The state of the engine as a project blob: what is saved comes back exactly, a broken blob changes nothing, and the
// processor gives the host the same bytes.
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"
#include "core/project_blob.h"
#include "core/state_json.h"
#include "plugin/engine/Engine.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;

namespace
{
    std::string text (const tt::Pattern& p) { return tt::json::write (tt::toJson (p)); }
    std::string text (const tt::State& s) { return tt::json::write (tt::toJson (s)); }

    bool sameBits (const tt::Buffer& a, const tt::Buffer& b)
    {
        return a && b && a->size() == b->size() && std::memcmp (a->data(), b->data(), a->size() * sizeof (float)) == 0;
    }

    // A beat with a history: dice, edits, flags, a locked lane.
    std::unique_ptr<Engine> worked (const char* demo, uint32_t seed)
    {
        auto e = std::make_unique<Engine> (Engine::Mode::Inline, seed);
        e->post (cmd::Demo { demo });
        e->post (cmd::Dice { DiceKind::all });
        e->post (cmd::SetParam { Param::swing, 0.41 });
        e->post (cmd::SetParam { Param::bars, 2.0 });
        e->post (cmd::SetLaneParam { 1, LaneParam::db, -4.5 });
        e->post (cmd::SetLaneParam { 2, LaneParam::lock, 1.0 });
        e->post (cmd::SetSnd { 0, SndParam::space, 0.3 });
        e->post (cmd::SliceFlag { 1, SliceAction::fav });
        e->post (cmd::SliceFlag { 2, SliceAction::kind });
        e->post (cmd::Dice { DiceKind::nudge });
        return e;
    }

    void requireSame (const UiSnapshot& a, const UiSnapshot& b)
    {
        REQUIRE (a.hasSource == b.hasSource);
        REQUIRE (a.sourceName == b.sourceName);
        REQUIRE (text (a.S) == text (b.S));
        REQUIRE (std::memcmp (a.R.get(), b.R.get(), sizeof (tt::RSet)) == 0);
        REQUIRE (a.sliceInfo.size() == b.sliceInfo.size());
        for (std::size_t i = 0; i < a.sliceInfo.size(); ++i)
        {
            REQUIRE (a.sliceInfo[i].cls == b.sliceInfo[i].cls);
            REQUIRE (a.sliceInfo[i].off == b.sliceInfo[i].off);
            REQUIRE (a.sliceInfo[i].fav == b.sliceInfo[i].fav);
            REQUIRE ((*a.slices)[i].data == (*b.slices)[i].data);
        }
        REQUIRE (a.main != nullptr);
        REQUIRE (b.main != nullptr);
        REQUIRE (text (a.main->pat) == text (b.main->pat));           // exactly the same pattern
        REQUIRE (sameBits (a.main->mix, b.main->mix));                // the mix bit for bit
    }
}

TEST_CASE ("engine state: a saved beat comes back exactly in a new engine", "[plugin][engine][state]")
{
    for (const char* demo : { "kitchen", "junk drawer" })
    {
        auto e = worked (demo, 77);
        auto a = e->snapshot();
        const std::vector<uint8_t> blob = e->saveState();
        REQUIRE_FALSE (blob.empty());
        REQUIRE (e->snapshot()->main == a->main);                     // saving changes nothing

        Engine e2 (Engine::Mode::Inline, 12345);                      // another random stream: the blob brings its own
        e2.post (cmd::Demo { "junk drawer" });
        e2.post (cmd::Dice { DiceKind::all });
        REQUIRE (e2.loadState (blob));
        auto b = e2.snapshot();
        requireSame (*a, *b);
        REQUIRE_FALSE (b->canUndo);                                   // the stacks are not saved
        REQUIRE_FALSE (b->canRedo);
        for (const FamilySlot& slot : b->family)                      // a new litter
        {
            REQUIRE (slot.present);
            REQUIRE (slot.pat != nullptr);
        }

        // the same bytes again, and the same dice after it: the random stream goes on from the saved place
        REQUIRE (e2.saveState() == blob);
        e->post (cmd::Dice { DiceKind::groove });
        e2.post (cmd::Dice { DiceKind::groove });
        REQUIRE (text (e2.snapshot()->S) == text (e->snapshot()->S));
        REQUIRE (text (e2.snapshot()->main->pat) == text (e->snapshot()->main->pat));
        REQUIRE (sameBits (e2.snapshot()->main->mix, e->snapshot()->main->mix));
    }
}

TEST_CASE ("engine state: an engine without a source saves and loads", "[plugin][engine][state]")
{
    Engine e (Engine::Mode::Inline, 9);
    e.post (cmd::SetParam { Param::swing, 0.7 });
    const auto blob = e.saveState();
    REQUIRE_FALSE (blob.empty());

    auto full = worked ("kitchen", 4);
    REQUIRE (full->loadState (blob));                                 // the beat goes, the empty project comes
    auto s = full->snapshot();
    REQUIRE_FALSE (s->hasSource);
    REQUIRE (s->main == nullptr);
    REQUIRE (s->slices->empty());
    REQUIRE (s->S.swing == 0.7);
    REQUIRE (s->exportPlan == nullptr);
    REQUIRE (full->saveState() == blob);
}

TEST_CASE ("engine state: an empty project over a playing loop silences the player", "[plugin][engine][state]")
{
    Engine empty (Engine::Mode::Inline, 9);
    const auto blob = empty.saveState();

    auto e = worked ("kitchen", 4);
    std::vector<LoopData> got;
    e->setLoopSink ([&got] (LoopData d) { got.push_back (std::move (d)); });
    REQUIRE (! got.empty());                                          // the loop that plays now
    REQUIRE (got.back().mix != nullptr);
    REQUIRE (! got.back().mix->empty());
    const std::size_t before = got.size();

    REQUIRE (e->loadState (blob));
    REQUIRE (got.size() == before + 1);                               // an empty loop: the player goes quiet
    REQUIRE (got.back().mix != nullptr);
    CHECK (got.back().mix->empty());
    CHECK (got.back().generation > got[before - 1].generation);

    // a sink that comes later is not given the old loop back
    std::vector<LoopData> later;
    e->setLoopSink ([&later] (LoopData d) { later.push_back (std::move (d)); });
    CHECK (later.empty());
}

TEST_CASE ("engine state: a broken blob leaves the state as it was", "[plugin][engine][state]")
{
    auto e = worked ("kitchen", 77);
    const std::vector<uint8_t> good = e->saveState();
    auto a = e->snapshot();

    std::vector<std::vector<uint8_t>> bad;
    bad.push_back ({});
    bad.push_back ({ 'j', 'u', 'n', 'k' });
    bad.emplace_back (good.begin(), good.begin() + static_cast<std::ptrdiff_t> (good.size() / 2));   // cut short
    bad.push_back (good);
    bad.back().push_back (0);                                                                         // too long
    bad.push_back (good);
    bad.back()[0] = 'X';                                                                              // not ours
    bad.push_back (tt::packProject ({ "{ not json", "x", { 0.0f, 0.5f }, 48000.0 }));                 // JSON is damaged
    bad.push_back (tt::packProject ({ "{\"version\":1,\"S\":5,\"R\":[]}", "x", { 0.0f, 0.5f }, 48000.0 }));
    bad.push_back (tt::packProject ({ "[1,2,3]", "x", {}, 48000.0 }));

    for (const auto& blob : bad)
    {
        auto before = e->snapshot();
        REQUIRE_FALSE (e->loadState (blob));
        auto after = e->snapshot();
        REQUIRE (after->messageId > before->messageId);
        REQUIRE_FALSE (after->message.empty());
        REQUIRE (after->main == a->main);                             // the very same beat
        REQUIRE (text (after->S) == text (a->S));
        REQUIRE (after->slices == a->slices);
        REQUIRE (after->canUndo == a->canUndo);
    }
    REQUIRE (e->saveState() == good);
}

TEST_CASE_METHOD (PluginTestFixture, "engine state: the processor saves and loads through the engine", "[plugin][engine][state]")
{
    auto p1 = makeProcessor();
    p1->engine().post (cmd::Demo { "kitchen" });
    p1->engine().post (cmd::Dice { DiceKind::all });
    p1->engine().post (cmd::SetParam { Param::swing, 0.33 });
    juce::MemoryBlock blob;
    p1->getStateInformation (blob);                                   // waits for the commands above
    REQUIRE (blob.getSize() > 1000);
    REQUIRE (p1->engine().waitUntilIdle (60000));
    auto a = p1->engine().snapshot();
    REQUIRE (a->hasSource);
    REQUIRE (a->S.swing == 0.33);

    auto p2 = makeProcessor();
    p2->setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
    juce::MemoryBlock again;
    p2->getStateInformation (again);
    REQUIRE (again == blob);                                          // what a host checks after a reload
    REQUIRE (p2->engine().waitUntilIdle (60000));
    auto b = p2->engine().snapshot();
    requireSame (*a, *b);

    // junk from the host: nothing changes
    p2->setStateInformation ("junk", 4);
    p2->setStateInformation (nullptr, 0);
    p2->setStateInformation (blob.getData(), 10);
    juce::MemoryBlock third;
    p2->getStateInformation (third);
    REQUIRE (third == blob);
    REQUIRE (p2->engine().waitUntilIdle (60000));
    REQUIRE (p2->engine().snapshot()->main == b->main);

    // audio stays silent for now
    juce::AudioBuffer<float> buffer (2, 256);
    juce::MidiBuffer midi;
    p2->processBlock (buffer, midi);
    REQUIRE (buffer.getMagnitude (0, 256) == 0.0f);
}
