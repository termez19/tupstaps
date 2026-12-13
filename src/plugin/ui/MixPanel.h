// MixPanel: the mix (the title, the peak and a row per lane: glyph, stem, dB, lock). Listens to ctx.onHit.
// Prototype: proto/index.html:1326-1379, CSS :150-165. Filled by W8-B.
// Bounds (set once by Editor): page x888 y452 372x336 (the whole right panel #pR with its title).
//
// A row is 56 px high (#mix starts at y40, a hairline on top): the glyph button (x12, 50 wide: the glyph 28x16, the name,
// the hint), the stem 200x40 at x82, the dB value (x282, 64 wide, right aligned) and the lock (x346, 26 wide).
//   - a click on the glyph = mute (its own undo step, the mix alone is made again);
//   - a drag on the dB value = the level: (dx - dy) * 0.1 dB per px, with Shift 0.02, -36..+6, step 0.1; one undo step
//     for the whole drag (begins with the first change); a double click = 0 dB;
//   - the wave itself is the level control too (as in Badoom): under the mouse a handle (a dot with an up and a down
//     chevron at its right end, a dashed line across on the top of the wave) shows; a drag up or down = 0.3 dB per px (Shift
//     0.06), from a move of 3 px on; one undo step; Escape during the drag puts the level back; a double click = 0 dB;
//   - the lock toggles S.lanes[l].lock and says so in the message line.
// A hit of the lane (ctx.onHit) makes the glyph grow to 1 + 0.4 * gain and fall back in 200 ms (none when motion is reduced).
#pragma once

#include <array>
#include <memory>

#include "plugin/ui/Controls.h"
#include "plugin/ui/Glow.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class MixPanel final : public UiPart, public juce::TooltipClient, private Animator::Subscriber
{
public:
    // The geometry in the panel's own coordinates (CSS of the page, see above).
    static constexpr int kRows = 5;
    static constexpr int kTop = 40, kRowH = 56;
    static constexpr int kGlyphX = 12, kGlyphW = 50, kGlyphY = 8, kGlyphH = 41;
    static constexpr int kStemX = 82, kStemW = 200, kStemH = 40, kStemY = 9;
    static constexpr int kDbX = 282, kDbW = 64;
    static constexpr int kLockX = 346, kLockW = 26, kLockY = 14, kLockH = 30;
    static constexpr double kHitMs = 200.0;         // the glyph grows and falls back (:834)
    static constexpr double kDbMin = -36.0, kDbMax = 6.0;

    enum class Part { none, glyph, stem, db, lock };
    static constexpr float kWaveDbPerPx = 0.3f, kWaveFineDbPerPx = 0.06f, kWaveSlopPx = 3.0f;
    struct Spot
    {
        int lane = -1;
        Part part = Part::none;
        bool operator== (const Spot&) const = default;
    };

    explicit MixPanel (UiContext&);
    ~MixPanel() override;

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // The title of the page's buttons (TooltipClient; the tip window is TopBar's).
    juce::String getTooltip() override;

    // ---- geometry and values (static: tests and the tool use them) ----
    static juce::Rectangle<float> rowRect (int lane) noexcept;
    static juce::Rectangle<float> glyphRect (int lane) noexcept;     // the button
    static juce::Rectangle<float> stemRect (int lane) noexcept;
    static juce::Rectangle<float> dbRect (int lane) noexcept;        // where the drag starts: the whole cell
    static juce::Rectangle<float> lockRect (int lane) noexcept;
    static Spot spotAt (juce::Point<float> p) noexcept;
    // The level after a drag of (dx, dy) px from v0 (:1343-1345): rounded to 0.1 like Math.round, clamped to -36..6.
    static double dragDb (double v0, double dx, double dy, bool shift) noexcept;
    // The level after a vertical drag of dy px on the wave from v0: up is louder; rounded to 0.1, clamped.
    static double waveDragDb (double v0, double dy, bool shift) noexcept;
    // Where the handle stands in the stem (y from the stem's top): the top of the loudest column of the wave (its peak
    // 0..1) at that level, so it rides on the wave while it is dragged.
    static float handleY (double db, float peak = 1.0f) noexcept;
    // '+1.5 dB', '0.0 dB', '-6.0 dB' (:1336).
    static juce::String dbText (double db);
    // The text over the stem: the sound parameters that are off neutral (:1357-1362); empty when all are neutral.
    static juce::String paramsText (const tt::Snd&);
    // 'peak -3.2 dB' without the word: the number part (:1376); empty without a main beat.
    static juce::String peakText (const UiSnapshot&);

    // ---- state for tests ----
    double glyphScale (int lane) const noexcept;       // 1 at rest
    bool dragging() const noexcept { return dragging_; }
    double shownDb (int lane) const noexcept;          // what the dB column says now (the drag value while dragging)
    bool showsHandle (int lane) const noexcept;        // the wave of this lane is under the mouse or dragged

private:
    void onFrame (double nowMs) override;
    void paintRow (juce::Graphics&, const UiSnapshot&, int lane);
    void paintStem (juce::Graphics&, const UiSnapshot&, int lane);
    void setHover (Spot);
    void postLane (int lane, LaneParam param, double value);

    struct Pulse
    {
        bool active = false;
        double start = 0.0;
        float gain = 0.0f;
    };

    // The 200 column peaks of one stem (the max of |sample| over its slice, every 3rd sample, :1364-1366), kept while the
    // same stem lives. The gain is applied at paint time, so a drag of the level costs no pass over the samples.
    struct Peaks
    {
        std::shared_ptr<const tt::Stems> src;
        std::array<float, kStemW> mx {};
    };
    const Peaks& peaksFor (int lane, const std::shared_ptr<const tt::Stems>& stems);

    std::array<Pulse, kRows> pulse_ {};
    std::array<Peaks, kRows> peaks_ {};
    Spot hover_;
    Spot press_;
    juce::Point<float> pressPos_;
    bool pressLeft_ = false, dragging_ = false;
    double pressDb_ = 0.0, dragValue_ = 0.0;
    GlowCache glyphGlow_ { 16 };
    GlowCache stemGlow_ { 24 };
    GlowCache handleGlow_ { 8 };
    void paintHandle (juce::Graphics&, const UiSnapshot&, int lane);
    void endDrag (bool cancel);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixPanel)
};

} // namespace tt::plugin::ui
