// The export: ExportService makes the files of the four tiles in <parent>/Exports (the names of the core, 24 bit wav of the
// exact loop length, a .zip that juce::ZipFile reads, a new folder per export, nothing ever removed), the popover gives them to
// the system (loose files) or saves one file on a click, the logo drags the beat as a wav. The engine is an Inline one with the demo.
// The real drag out of the window cannot start in a test: ExportService::setDragOutForTest stands in for it.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/ExportService.h"
#include "plugin/engine/Engine.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/ExportPopover.h"
#include "plugin/ui/Logo.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/Theme.h"
#include "plugin/ui/TopBar.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using namespace tt::plugin::ui;
using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;

namespace
{
// A private temp root for one test, removed at its end.
struct TempRoot
{
    TempRoot() : dir (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("zz_tt_export_test_" + juce::Uuid().toDashedString().substring (0, 8)))
    {
        dir.createDirectory();
    }
    ~TempRoot() { dir.deleteRecursively(); }
    juce::File dir;
};

// The drag out of the window as a recorder.
struct DragRecorder
{
    DragRecorder()
    {
        ExportService::setDragOutForTest ([this] (const juce::StringArray& p, bool canMove, juce::Component*)
        {
            ++calls;
            paths = p;
            moved = canMove;
            return answer;
        });
    }
    ~DragRecorder() { ExportService::setDragOutForTest ({}); }

    int calls = 0;
    bool moved = true;
    bool answer = true;
    juce::StringArray paths;
};

struct Rig
{
    explicit Rig (bool demo = true) : engine (Engine::Mode::Inline, 7)
    {
        setMotionReducedForTest (false);
        if (demo)
            engine.post (cmd::Demo { "kitchen" });
        proc = makeProcessor();
        editor = std::make_unique<Editor> (*proc, engine);
        editor->animator().setManualClock (true);
        editor->setSize (frame::w, frame::h);
        sub = ctx().onMessage.connect ([this] (const juce::String& t) { messages.add (t); });
    }
    ~Rig()
    {
        sub.disconnect();
        editor.reset();
        setMotionReducedForTest (std::nullopt);
    }

    UiContext& ctx() { return editor->context(); }
    ExportPopover& pop() { return editor->exportPopover(); }
    void tick (double ms, int times = 1)
    {
        for (int i = 0; i < times; ++i)
            editor->animator().tickForTest (ms);
    }
    bool key (int code) { return editor->keyPressed (juce::KeyPress (code)); }
    const tt::ExportPlan& plan()
    {
        hold = engine.snapshot();   // the plan lives as long as its snapshot
        return *hold->exportPlan;
    }
    juce::String last() const { return messages.isEmpty() ? juce::String() : messages[messages.size() - 1]; }

    Engine engine;
    std::unique_ptr<Processor> proc;
    std::unique_ptr<Editor> editor;
    Connection sub;
    juce::StringArray messages;
    std::shared_ptr<const UiSnapshot> hold;
};

std::vector<std::string> namesOf (const juce::Array<juce::File>& files)
{
    std::vector<std::string> out;
    for (const auto& f : files)
        out.push_back (f.getFileName().toStdString());
    return out;
}

std::vector<uint8_t> bytesOf (const juce::File& f)
{
    juce::MemoryBlock mb;
    f.loadFileAsData (mb);
    const auto* p = static_cast<const uint8_t*> (mb.getData());
    return { p, p + mb.getSize() };
}

uint32_t le32 (const std::vector<uint8_t>& b, std::size_t at)
{
    return static_cast<uint32_t> (b[at]) | static_cast<uint32_t> (b[at + 1]) << 8 | static_cast<uint32_t> (b[at + 2]) << 16
           | static_cast<uint32_t> (b[at + 3]) << 24;
}
uint32_t le16 (const std::vector<uint8_t>& b, std::size_t at)
{
    return static_cast<uint32_t> (b[at]) | static_cast<uint32_t> (b[at + 1]) << 8;
}

int childDirs (const juce::File& root)
{
    return root.getNumberOfChildFiles (juce::File::findDirectories);
}
} // namespace

// ---- ExportService ---------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "export: the beat is one 24 bit wav of exactly the loop, named as the core names it", "[plugin][export]")
{
    Rig rig;
    TempRoot tmp;
    ExportService svc (rig.engine, tmp.dir);
    const auto r = svc.prepare (ExportKind::wav);
    REQUIRE (r.ok());
    REQUIRE (r.files.size() == 1);
    CHECK (r.files[0].getFileName().toStdString() == rig.plan().beatName);
    CHECK (r.files[0].getParentDirectory() == svc.lastFolder());
    CHECK (svc.lastFolder().getParentDirectory() == svc.folder());
    CHECK (svc.folder().getParentDirectory() == tmp.dir);

    const auto b = bytesOf (r.files[0]);
    REQUIRE (b.size() > 44);
    CHECK (std::string (b.begin(), b.begin() + 4) == "RIFF");
    CHECK (le16 (b, 20) == 1);      // PCM
    CHECK (le16 (b, 22) == 1);      // mono
    CHECK (le16 (b, 34) == 24);     // 24 bit
    const auto frames = static_cast<std::size_t> (le32 (b, 40)) / 3;
    const auto* cur = rig.engine.snapshot()->current();
    REQUIRE (cur != nullptr);
    CHECK (frames == cur->mix->size());                       // the loop, not a sample more or less
    const double expect = rig.engine.snapshot()->S.bars * 4.0 * 60.0 / rig.engine.snapshot()->S.bpm * kEngineRate;
    CHECK (std::abs (static_cast<double> (frames) - expect) <= 1.0);
    CHECK (b.size() == 44 + frames * 3);
}

TEST_CASE_METHOD (PluginTestFixture, "export: stems, kit and midi make the files of the plan", "[plugin][export]")
{
    Rig rig;
    TempRoot tmp;
    ExportService svc (rig.engine, tmp.dir);
    const auto& plan = rig.plan();

    const auto stems = svc.prepare (ExportKind::stems);
    REQUIRE (stems.ok());
    std::vector<std::string> want;
    for (const auto& f : plan.stems)
        want.push_back (f.name);
    CHECK (namesOf (stems.files) == want);
    const auto loopFrames = rig.engine.snapshot()->current()->mix->size();
    for (const auto& f : stems.files)
    {
        CHECK (f.getFileName().endsWith (".wav"));
        const auto b = bytesOf (f);   // a stem is 24 bit and as long as the loop, so the stems line up in a DAW
        REQUIRE (b.size() > 44);
        CHECK (le16 (b, 34) == 24);
        CHECK (static_cast<std::size_t> (le32 (b, 40)) / 3 == loopFrames);
    }

    const auto kit = svc.prepare (ExportKind::kit);
    REQUIRE (kit.ok());
    want.clear();
    for (const auto& f : plan.kit)
        want.push_back (f.name);
    CHECK (namesOf (kit.files) == want);
    CHECK (kit.files.getLast().getFileName().toStdString() == plan.midiName);   // the .mid comes last
    CHECK (kit.files.size() >= 2);
    for (const auto& f : kit.files)
        if (f.hasFileExtension (".wav"))
        {
            const auto b = bytesOf (f);
            REQUIRE (b.size() > 44);
            CHECK (le16 (b, 34) == 24);
        }

    const auto midi = svc.prepare (ExportKind::midi);
    REQUIRE (midi.ok());
    REQUIRE (midi.files.size() == 1);
    CHECK (midi.files[0].getFileName().toStdString() == plan.midiName);
    const auto mb = bytesOf (midi.files[0]);
    CHECK (std::string (mb.begin(), mb.begin() + 4) == "MThd");

}

TEST_CASE_METHOD (PluginTestFixture, "export: the zip of the stems and of the kit reads with ZipFile and holds the same files", "[plugin][export]")
{
    Rig rig;
    TempRoot tmp;
    ExportService svc (rig.engine, tmp.dir);
    const auto& plan = rig.plan();

    for (const auto kind : { ExportKind::stems, ExportKind::kit })
    {
        const bool isStems = kind == ExportKind::stems;
        const auto zipped = svc.prepare (kind, ExportService::Packing::zip);
        REQUIRE (zipped.ok());
        REQUIRE (zipped.files.size() == 1);
        CHECK (zipped.files[0].getFileName().toStdString() == (isStems ? plan.stemsZipName : plan.kitZipName));

        // The zip is read here; the next prepare() makes its own folder.
        juce::ZipFile zip (zipped.files[0]);
        const auto& expected = isStems ? plan.stems : plan.kit;
        REQUIRE (zip.getNumEntries() == static_cast<int> (expected.size()));
        std::vector<std::vector<uint8_t>> inside;
        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            CHECK (zip.getEntry (i)->filename.toStdString() == expected[static_cast<std::size_t> (i)].name);
            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
            REQUIRE (in != nullptr);
            juce::MemoryBlock mb;
            in->readIntoMemoryBlock (mb);
            const auto* p = static_cast<const uint8_t*> (mb.getData());
            inside.emplace_back (p, p + mb.getSize());
            CHECK (! inside.back().empty());
        }

        const auto loose = svc.prepare (kind);   // the same files, loose
        REQUIRE (loose.files.size() == static_cast<int> (expected.size()));
        for (int i = 0; i < loose.files.size(); ++i)
            CHECK (inside[static_cast<std::size_t> (i)] == bytesOf (loose.files[i]));
    }
}

TEST_CASE_METHOD (PluginTestFixture, "export: every export keeps its own folder, nothing is removed", "[plugin][export]")
{
    Rig rig;
    TempRoot tmp;
    juce::File folder, first, second;
    {
        ExportService svc (rig.engine, tmp.dir);
        CHECK_FALSE (svc.folder().exists());   // nothing is made before the first export
        const auto a = svc.prepare (ExportKind::midi);
        REQUIRE (a.ok());
        first = svc.lastFolder();
        folder = svc.folder();
        CHECK (first.exists());

        const auto b = svc.prepare (ExportKind::wav);
        REQUIRE (b.ok());
        second = svc.lastFolder();
        CHECK (second != first);
        CHECK (first.exists());
        CHECK (a.files[0].exists());   // a DAW that did not copy the file still finds it
        CHECK (b.files[0].exists());
        CHECK (childDirs (folder) == 2);
    }
    CHECK (folder.exists());   // the destructor removes nothing
    CHECK (first.exists());
    CHECK (second.exists());
    CHECK (childDirs (folder) == 2);
}

TEST_CASE_METHOD (PluginTestFixture, "export: two services of one process do not share a folder", "[plugin][export]")
{
    Rig rig;
    TempRoot tmp;
    ExportService a (rig.engine, tmp.dir), b (rig.engine, tmp.dir);
    REQUIRE (a.prepare (ExportKind::midi).ok());
    REQUIRE (b.prepare (ExportKind::midi).ok());
    CHECK (a.lastFolder() != b.lastFolder());   // same Exports folder, own subfolder each (same second: "(2)")
    CHECK (a.folder() == b.folder());
    CHECK (childDirs (a.folder()) == 2);
    REQUIRE (a.prepare (ExportKind::wav).ok());
    CHECK (b.lastFolder().exists());
    CHECK (childDirs (a.folder()) == 3);
}

TEST_CASE_METHOD (PluginTestFixture, "export: without a source there is nothing to give and no folder", "[plugin][export]")
{
    Rig rig (false);
    TempRoot tmp;
    ExportService svc (rig.engine, tmp.dir);
    for (const auto kind : { ExportKind::wav, ExportKind::stems, ExportKind::kit, ExportKind::midi })
    {
        CHECK_FALSE (svc.prepare (kind).ok());
        CHECK_FALSE (svc.singleFile (kind).has_value());
    }
    CHECK_FALSE (svc.folder().exists());
    juce::String err;
    CHECK_FALSE (svc.saveTo (ExportKind::wav, tmp.dir.getChildFile ("x.wav"), err));
}

TEST_CASE_METHOD (PluginTestFixture, "export: a click saves one file, a zip for the stems and the kit", "[plugin][export]")
{
    Rig rig;
    TempRoot tmp;
    ExportService svc (rig.engine, tmp.dir);
    const auto& plan = rig.plan();
    const ExportKind kinds[] = { ExportKind::wav, ExportKind::stems, ExportKind::kit, ExportKind::midi };
    const std::string names[] = { plan.beatName, plan.stemsZipName, plan.kitZipName, plan.midiName };
    const char* heads[] = { "RIFF", "PK\x03\x04", "PK\x03\x04", "MThd" };
    for (int i = 0; i < 4; ++i)
    {
        const auto f = svc.singleFile (kinds[i]);
        REQUIRE (f.has_value());
        CHECK (f->name == names[i]);
        const auto target = tmp.dir.getChildFile (juce::String (i) + "-" + juce::String (names[i]));
        juce::String err;
        REQUIRE (svc.saveTo (kinds[i], target, err));
        const auto b = bytesOf (target);
        REQUIRE (b.size() > 4);
        CHECK (std::string (b.begin(), b.begin() + 4) == heads[i]);
    }
    CHECK (childDirs (svc.folder()) == 0);   // a click leaves nothing in the temp folder
}

// ---- the popover -----------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "export popover: four tiles 112x46 with the colours and the counts of the page", "[plugin][export][ui]")
{
    Rig rig;
    auto& pop = rig.pop();
    const auto z = pop.zone();
    CHECK (z == juce::Rectangle<int> (20, 40, 478, 92));
    for (int i = 0; i < 4; ++i)
    {
        const auto r = pop.tileRect (i);
        CHECK (r.getWidth() == 112);
        CHECK (r.getHeight() == 46);
        CHECK (r.getY() == z.getY() + 6);
        CHECK (r.getX() == z.getX() + 6 + i * 118);
        CHECK (pop.tileAt (r.getCentreX(), r.getCentreY()) == i);
    }
    CHECK (pop.tileAt (pop.tileRect (0).getRight() + 2, pop.tileRect (0).getCentreY()) == -1);   // the gap
    CHECK (pop.tileColour (0) == juce::Colour (0xffff0000));
    CHECK (pop.tileColour (1) == juce::Colour (0xffffe600));
    CHECK (pop.tileColour (2) == juce::Colour (0xffff9000));
    CHECK (pop.tileColour (3) == juce::Colour (0xff00e1ff));
    CHECK (juce::String (pop.tileId (0)) == "wav");
    CHECK (juce::String (pop.tileId (3)) == "midi");

    REQUIRE (pop.tileEnabled());
    const auto& plan = rig.plan();
    CHECK (pop.tileSub (0) == juce::String::fromUTF8 (plan.tiles[0].sub.c_str()));
    CHECK (pop.tileSub (0).contains (" bar"));
    CHECK (pop.tileSub (0).endsWith (" s"));
    CHECK (pop.tileSub (1) == juce::String (static_cast<int> (plan.stems.size())) + (plan.stems.size() == 1 ? " lane" : " lanes"));   // no "zip"
    CHECK (pop.tileSub (2).endsWith (" + mid"));
    CHECK (pop.tileSub (2).contains ("hit"));
    CHECK (pop.tileSub (3) == juce::String::fromUTF8 (plan.tiles[3].sub.c_str()));
    CHECK (pop.tileSub (3).contains ("note"));
}

TEST_CASE_METHOD (PluginTestFixture, "export popover: the hint is the file name on a tile and the default text off it", "[plugin][export][ui]")
{
    Rig rig;
    auto& pop = rig.pop();
    const auto& plan = rig.plan();
    CHECK (pop.hintText() == "drag into the daw or click to save");
    pop.hover (0);
    CHECK (pop.hintText().toStdString() == plan.beatName);
    pop.hover (1);
    CHECK (pop.hintText().toStdString() == plan.stemsZipName);
    pop.hover (2);
    CHECK (pop.hintText().toStdString() == plan.kitZipName);
    pop.hover (3);
    CHECK (pop.hintText().toStdString() == plan.midiName);
    pop.hover (-1);
    CHECK (pop.hintText() == "drag into the daw or click to save");
}

TEST_CASE_METHOD (PluginTestFixture, "export popover: no source, the tiles are off and the hint says to drop a sound", "[plugin][export][ui]")
{
    Rig rig (false);
    auto& pop = rig.pop();
    CHECK_FALSE (pop.tileEnabled());
    CHECK (pop.hintText() == "drop a sound first");
    pop.hover (1);
    CHECK (pop.hintText() == "drop a sound first");
    for (int i = 0; i < 4; ++i)
        CHECK (pop.tileSub (i).isEmpty());
    DragRecorder drag;
    CHECK_FALSE (pop.startDrag (0));
    CHECK (drag.calls == 0);
    CHECK_FALSE (pop.saveTile (0, juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("zz_tt_never.wav")));
}

TEST_CASE_METHOD (PluginTestFixture, "export popover: opens with the logo and O, closes with Escape, a press outside and the logo again", "[plugin][export][ui]")
{
    Rig rig;
    auto& ctx = rig.ctx();
    CHECK_FALSE (ctx.ui().exportOpen);
    CHECK_FALSE (rig.pop().isVisible());

    CHECK (rig.editor->keyPressed (juce::KeyPress ('o', juce::ModifierKeys(), 'o')));   // O
    CHECK (ctx.ui().exportOpen);
    CHECK (rig.pop().isVisible());
    CHECK (rig.pop().opacity() < 1.0f);   // the fade starts
    rig.tick (16.0, 12);
    CHECK (rig.pop().opacity() == 1.0f);

    CHECK (rig.key (juce::KeyPress::escapeKey));
    CHECK_FALSE (ctx.ui().exportOpen);
    CHECK_FALSE (rig.pop().isVisible());
    CHECK_FALSE (rig.key (juce::KeyPress::escapeKey));   // nothing open: not taken

    ctx.openExport();                                    // the logo's press
    CHECK (rig.pop().isVisible());
    rig.pop().pressOutside (&rig.editor->logo());        // the logo is no outside: it toggles itself
    CHECK (ctx.ui().exportOpen);
    rig.pop().pressOutside (&rig.pop());                 // a press inside
    CHECK (ctx.ui().exportOpen);
    rig.pop().pressOutside (&rig.editor->topBar());      // somewhere else
    CHECK_FALSE (ctx.ui().exportOpen);
    CHECK_FALSE (rig.pop().isVisible());

    ctx.openExport();
    ctx.setExportOpen (! ctx.ui().exportOpen);           // the toggle (the logo, O)
    CHECK_FALSE (ctx.ui().exportOpen);
}

TEST_CASE_METHOD (PluginTestFixture, "export popover: a drag of a tile gives the separate files to the system", "[plugin][export][ui]")
{
    static_assert (! kDragAsZip, "the plugin drags loose files");
    Rig rig;
    TempRoot tmp;
    auto& pop = rig.pop();
    const auto& plan = rig.plan();
    DragRecorder drag;

    REQUIRE (pop.startDrag (0));
    REQUIRE (drag.paths.size() == 1);
    CHECK (juce::File (drag.paths[0]).getFileName().toStdString() == plan.beatName);
    CHECK (juce::File (drag.paths[0]).existsAsFile());
    CHECK_FALSE (drag.moved);   // the receiver copies
    CHECK (pop.dragging() == 0);

    REQUIRE (pop.startDrag (1));
    CHECK (drag.paths.size() == static_cast<int> (plan.stems.size()));
    for (const auto& p : drag.paths)
    {
        CHECK (juce::File (p).hasFileExtension (".wav"));
        CHECK (juce::File (p).existsAsFile());
    }

    REQUIRE (pop.startDrag (2));
    CHECK (drag.paths.size() == static_cast<int> (plan.kit.size()));
    CHECK (juce::File (drag.paths[drag.paths.size() - 1]).getFileName().toStdString() == plan.midiName);
    for (const auto& p : drag.paths)
        CHECK_FALSE (juce::File (p).hasFileExtension (".zip"));

    REQUIRE (pop.startDrag (3));
    REQUIRE (drag.paths.size() == 1);
    CHECK (juce::File (drag.paths[0]).getFileName().toStdString() == plan.midiName);
    CHECK (drag.calls == 4);

    drag.answer = false;   // the system did not start it
    CHECK_FALSE (pop.startDrag (0));
    CHECK (pop.dragging() == -1);
}

TEST_CASE_METHOD (PluginTestFixture, "export popover: a click writes one file and says so", "[plugin][export][ui]")
{
    Rig rig;
    TempRoot tmp;
    auto& pop = rig.pop();
    const auto& plan = rig.plan();

    const auto wav = tmp.dir.getChildFile ("a.wav");
    REQUIRE (pop.saveTile (0, wav));
    CHECK (wav.existsAsFile());
    CHECK (rig.last() == "saved a.wav");

    const auto zip = tmp.dir.getChildFile (juce::String (plan.stemsZipName));
    REQUIRE (pop.saveTile (1, zip));
    juce::ZipFile z (zip);
    CHECK (z.getNumEntries() == static_cast<int> (plan.stems.size()));
    CHECK (rig.last().contains ("files)"));

    const auto kit = tmp.dir.getChildFile (juce::String (plan.kitZipName));
    REQUIRE (pop.saveTile (2, kit));
    juce::ZipFile zk (kit);
    CHECK (zk.getNumEntries() == static_cast<int> (plan.kit.size()));
    CHECK (zk.getEntry (zk.getNumEntries() - 1)->filename.toStdString() == plan.midiName);

    const auto mid = tmp.dir.getChildFile ("a.mid");
    REQUIRE (pop.saveTile (3, mid));
    CHECK (bytesOf (mid).size() > 14);

    CHECK_FALSE (pop.saveTile (0, tmp.dir.getChildFile ("no-such-dir/b.wav")));   // a write that fails says so, no crash
}

TEST_CASE_METHOD (PluginTestFixture, "export popover: dragged files stay after the editor closes", "[plugin][export][ui]")
{
    Rig rig;
    DragRecorder drag;
    REQUIRE (rig.pop().startDrag (1));
    const auto folder = rig.pop().service().folder();
    CHECK (folder.exists());
    CHECK (folder.getParentDirectory() == exportParent);   // the test folder, not ~/Music
    rig.editor.reset();
    CHECK (folder.exists());   // a DAW that did not copy the files still finds them
}

// ---- the logo --------------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "export logo: a drag of the logo gives the beat as a wav", "[plugin][export][ui]")
{
    Rig rig;
    DragRecorder drag;
    auto& logo = rig.editor->logo();
    REQUIRE (logo.startDrag());
    REQUIRE (drag.paths.size() == 1);
    CHECK (juce::File (drag.paths[0]).getFileName().toStdString() == rig.plan().beatName);
    CHECK (juce::File (drag.paths[0]).existsAsFile());
    CHECK (bytesOf (juce::File (drag.paths[0])).size() > 44);
    CHECK_FALSE (drag.moved);
    CHECK (rig.last().startsWith ("dragging "));
}

TEST_CASE_METHOD (PluginTestFixture, "export logo: no source, no drag", "[plugin][export][ui]")
{
    Rig rig (false);
    DragRecorder drag;
    CHECK_FALSE (rig.editor->logo().startDrag());
    CHECK (drag.calls == 0);
}
