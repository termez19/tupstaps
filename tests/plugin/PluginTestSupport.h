// Helpers of the plugin tests. The runner has no message loop: the fixture only starts JUCE.
#pragma once

#include <algorithm>
#include <cmath>
#include <memory>

#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/ExportService.h"
#include "plugin/PluginProcessor.h"

namespace tt::test::plugin_support
{

// Also points the export folder of every ExportService made in the test at a temporary folder (never ~/Music) and removes it after.
struct PluginTestFixture
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::File exportParent = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                  .getChildFile ("zz_tt_exports_" + juce::Uuid().toDashedString().substring (0, 8));

    PluginTestFixture() { tt::plugin::ExportService::setDefaultParentForTest (exportParent); }
    ~PluginTestFixture()
    {
        tt::plugin::ExportService::setDefaultParentForTest ({});
        exportParent.deleteRecursively();
    }
};

inline std::unique_ptr<tt::plugin::Processor> makeProcessor (double sr = 48000.0, int block = 512, int outChannels = 2)
{
    auto p = std::make_unique<tt::plugin::Processor>();
    p->setPlayConfigDetails (0, outChannels, sr, block);
    p->prepareToPlay (sr, block);
    return p;
}

// A pointer on one component: builds the MouseEvents JUCE would send.
struct Pointer
{
    explicit Pointer (juce::Component& comp) : c (comp) {}
    juce::Component& c;
    juce::Point<float> downPos;
    juce::Time t = juce::Time::getCurrentTime();

    juce::MouseEvent ev (juce::Point<float> p, bool shift, int clicks, bool dragged) const
    {
        const int flags = juce::ModifierKeys::leftButtonModifier | (shift ? juce::ModifierKeys::shiftModifier : 0);
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (flags), 1.0f, 0.0f, 0.0f, 0.0f,
                                 0.0f, &c, &c, t, downPos, t, clicks, dragged);
    }
    void down (juce::Point<float> p) { downPos = p; c.mouseDown (ev (p, false, 1, false)); }
    void drag (juce::Point<float> p, bool shift = false) { c.mouseDrag (ev (p, shift, 1, true)); }
    void up (juce::Point<float> p, bool dragged = false) { c.mouseUp (ev (p, false, 1, dragged)); }
    void click (juce::Point<float> p) { down (p); up (p); }
    void doubleClick (juce::Point<float> p)
    {
        click (p);
        down (p);
        c.mouseDoubleClick (ev (p, false, 2, false));
        up (p);
    }
    // In steps of at most 10 px.
    void dragBy (float dx, float dy, bool shift = false)
    {
        const juce::Point<float> start = downPos;
        const int n = std::max (1, static_cast<int> (std::ceil (std::max (std::abs (dx), std::abs (dy)) / 10.0f)));
        for (int i = 1; i <= n; ++i)
            drag (start + juce::Point<float> (dx * static_cast<float> (i) / static_cast<float> (n), dy * static_cast<float> (i) / static_cast<float> (n)), shift);
    }
};

} // namespace tt::test::plugin_support
