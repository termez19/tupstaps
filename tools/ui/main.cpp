// tupstaps_ui_tool: the review tool of the native editor. Not a test runner.
//
//   tupstaps_ui_tool snap --out DIR   two PNG per registered UI state: DIR/<state>.png (1280x800, the logical frame
//                                     1:1) and DIR/<state>@1120x700.png (the size the window opens with)
//   tupstaps_ui_tool list             the number of registered states (and their names)
//   tupstaps_ui_tool icon --out FILE  the app icon, 1024 px PNG (assets/icon/tupstaps-icon-1024.png, ICON_BIG)
//
// The editor is the real one (the on-screen renderer through createComponentSnapshot). Every shot starts from the
// same place, so the pictures can be compared from run to run:
//   - a new engine in the Inline mode with a fixed seed (commands are done at once, in this thread) and the demo
//     'kitchen' loaded. It is the engine of the editor: env.editor.context().engine. The engine inside env.proc is
//     not used by the editor here;
//   - the Animator on its manual clock (a state moves the time with tickForTest);
//   - motion allowed (setMotionReducedForTest (false)), a state may turn it off for itself.
// States are in tools/ui/states/*.cpp (tools/ui/UiStates.h). Message thread only.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <optional>
#include <string>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/PluginProcessor.h"
#include "plugin/engine/Engine.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/Glow.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/Theme.h"
#include "tools/ui/UiStates.h"

namespace tt::ui_tool
{
std::vector<StateEntry>& registry()
{
    static std::vector<StateEntry> r;
    return r;
}
}

namespace
{
namespace frame = tt::plugin::ui::frame;

constexpr uint32_t kSeed = 20261212;   // the random stream of every shot
constexpr const char* kDemo = "kitchen";

struct Size
{
    int w, h;
    const char* suffix;
};
constexpr Size kSizes[] = { { frame::w, frame::h, "" }, { 1120, 700, "@1120x700" } };

std::vector<tt::ui_tool::StateEntry> sortedStates()
{
    auto v = tt::ui_tool::registry();
    std::sort (v.begin(), v.end(), [] (const auto& a, const auto& b) { return a.name < b.name; });
    return v;
}

bool writePng (const juce::Image& img, const juce::File& file)
{
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat png;
    if (! out.openedOk() || ! png.writeImageToStream (img, out))
    {
        file.deleteFile();
        return false;
    }
    return true;
}

// One state at one size, from a fresh engine.
bool shoot (const tt::ui_tool::StateEntry& st, const Size& size, const juce::File& outDir, float scale)
{
    tt::plugin::ui::setMotionReducedForTest (false);

    tt::plugin::Engine engine (tt::plugin::Engine::Mode::Inline, kSeed);
    engine.post (tt::plugin::cmd::Demo { kDemo });

    tt::plugin::Processor proc;
    proc.setPlayConfigDetails (0, 2, 48000.0, 512);
    proc.prepareToPlay (48000.0, 512);

    tt::plugin::ui::Editor ed (proc, engine);
    ed.animator().setManualClock (true);
    ed.setSize (size.w, size.h);
    tt::ui_tool::StateEnv env { proc, ed };
    st.setup (env);

    const auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, scale);
    const juce::String name = juce::String (st.name) + size.suffix + (scale != 1.0f ? "@" + juce::String (scale, 1) + "x" : juce::String()) + ".png";
    if (writePng (img, outDir.getChildFile (name)))
        return true;
    std::fprintf (stderr, "cannot write %s\n", name.toRawUTF8());
    return false;
}

int runSnap (const juce::File& outDir, float scale, const juce::String& only)
{
    if (! outDir.createDirectory().wasOk())
    {
        std::fprintf (stderr, "cannot create %s\n", outDir.getFullPathName().toRawUTF8());
        return 1;
    }

    int written = 0, failed = 0;
    for (const auto& st : sortedStates())
    {
        if (only.isNotEmpty() && ! juce::String (st.name).startsWith (only))
            continue;
        for (const auto& size : kSizes)
            ++(shoot (st, size, outDir, scale) ? written : failed);
    }
    tt::plugin::ui::setMotionReducedForTest (std::nullopt);

    std::printf ("snap: %d PNG written, %d failed, in %s\n", written, failed, outDir.getFullPathName().toRawUTF8());
    return failed == 0 && written > 0 ? 0 : 1;
}

// The app icon: the neon line of the Badoom icon on a black rounded square, but a beat instead of one kick: a big tup
// (a kick wave, the pitch falls) and two short taps (a click each), in the plugin's accent colour. Logical 256 x 256 drawn at scale 4 (1024 px PNG); the lines are thicker
// than on the stage so the small sizes still read.
int runIcon (const juce::File& file)
{
    using namespace tt::plugin::ui;
    constexpr double kPi = juce::MathConstants<double>::pi;
    constexpr float kScale = 4.0f, kSide = 256.0f;
    const juce::Rectangle<float> box (25.0f, 25.0f, 206.0f, 206.0f);   // the macOS icon grid: 824 of 1024, centred
    constexpr float kCorner = 46.0f;

    struct Hit
    {
        double t0, a, len, f0, f1, tp, tau;   // start, height, length (0..1 of the width); cycles per width, pitch fall, decay
    };
    constexpr Hit kHits[] = {
        { 0.0, 1.0, 0.56, 24.0, 9.0, 0.07, 0.45 },     // tup
        { 0.64, 0.55, 0.06, 30.0, 30.0, 1.0, 1.0 },    // tap
        { 0.82, 0.55, 0.06, 30.0, 30.0, 1.0, 1.0 },    // tap
    };

    juce::Path wave;
    const float x0 = box.getX() + 17.0f, x1 = box.getRight() - 17.0f, cy = box.getCentreY(), amp = 72.0f;
    constexpr int kSteps = 3000;
    double phase[std::size (kHits)] {};
    for (int i = 0; i <= kSteps; ++i)
    {
        const double u = static_cast<double> (i) / kSteps;   // 0..1 across the icon
        double y = 0.0;
        for (std::size_t k = 0; k < std::size (kHits); ++k)
        {
            const auto& h = kHits[k];
            const double d = u - h.t0;
            if (d < 0.0 || d > h.len)
                continue;
            phase[k] += (h.f1 + (h.f0 - h.f1) * std::exp (-d / h.tp)) / kSteps;
            const double tail = 0.5 + 0.5 * std::cos (kPi * d / h.len);
            y += h.a * std::exp (-d / h.tau) * tail * std::sin (2.0 * kPi * phase[k]);
        }
        const auto pt = juce::Point<float> (x0 + static_cast<float> (u) * (x1 - x0), cy - static_cast<float> (y) * amp);
        if (i == 0)
            wave.startNewSubPath (pt);
        else
            wave.lineTo (pt);
    }

    constexpr GlowRecipe kIconWave { { { { 30.0f, 7.0f, 0.3f, 0.0f }, { 12.0f, 3.4f, 0.65f, 0.0f }, { 3.0f, 1.9f, 1.0f, 0.18f } } }, 3 };
    const auto glow = GlowCache::bake (wave, accent::main, kIconWave, kScale);

    const int side = static_cast<int> (kSide * kScale);
    juce::Image img (juce::Image::ARGB, side, side, true);
    {
        juce::Graphics g (img);
        juce::Path shape;
        shape.addRoundedRectangle (box.getX() * kScale, box.getY() * kScale, box.getWidth() * kScale, box.getHeight() * kScale,
                                   kCorner * kScale);
        g.setColour (juce::Colours::black);
        g.fillPath (shape);
        g.reduceClipRegion (shape);
        g.drawImageAt (glow.image, glow.origin.x, glow.origin.y);
        g.setColour (juce::Colour (0xff262626));   // a hairline, so the black square shows on a black dock
        g.strokePath (shape, juce::PathStrokeType (2.0f * kScale));
    }
    if (! glow.image.isValid() || ! writePng (img, file))
    {
        std::fprintf (stderr, "icon: cannot write %s\n", file.getFullPathName().toRawUTF8());
        return 1;
    }
    std::printf ("icon: %s\n", file.getFullPathName().toRawUTF8());
    return 0;
}

} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::String cmd = argc > 1 ? juce::String (argv[1]) : juce::String();
    juce::String out, only;
    float scale = 1.0f;   // 2 = a Retina screen (the glows are baked per scale)
    for (int i = 2; i + 1 < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--out")
            out = argv[i + 1];
        else if (a == "--scale")
            scale = std::clamp (juce::String (argv[i + 1]).getFloatValue(), 0.5f, 4.0f);
        else if (a == "--only")
            only = argv[i + 1];   // states whose name starts with this
    }

    if (cmd == "list")
    {
        const auto states = sortedStates();
        std::printf ("%d\n", static_cast<int> (states.size()));
        for (const auto& st : states)
            std::printf ("%s\n", st.name.c_str());
        return 0;
    }
    if ((cmd != "snap" && cmd != "icon") || out.isEmpty())
    {
        std::fprintf (stderr, "usage: tupstaps_ui_tool snap --out DIR [--scale 2] [--only NAME-PREFIX] | icon --out FILE.png | list\n");
        return 64;
    }
    if (cmd == "icon")
        return runIcon (juce::File::getCurrentWorkingDirectory().getChildFile (out));
    return runSnap (juce::File::getCurrentWorkingDirectory().getChildFile (out), scale, only);
}
