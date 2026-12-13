#include "plugin/ui/HelpOverlay.h"

#include <algorithm>
#include <cmath>

#include "plugin/ui/Controls.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

namespace
{
struct Entry
{
    const char* dt;
    const char* dd;
};

// #help dl (index.html:230-249), word for word.
constexpr Entry kEntries[] = {
    { "drop a sound",
      "anywhere on the window. it is cut into hits and each hit gets a kind: tups (kick), taps (snare / clap), percs (hat / perc), tones (tonal), texture (noise / fx)" },
    { "the three curves",
      "density: how many hits · offbeat: how far off the grid · repeat: how much each bar echoes the last" },
    { "drag on empty stage",
      "draw the selected curve by hand (pick it in the line at the top, or click near it)" },
    { "drag a dot",
      "move it; double-click the stage = add a dot; double-click a dot = remove it" },
    { "snap",
      "in the line at the top: off, bar, beat, 16th. dots you drag, add or draw land on those lines. hold shift while dragging = free and fine" },
    { "click a step in a lane",
      "the grid is bars (strong lines), beats and 16ths; a hit sits inside the cell of its step. click = that step on or off: [ ] marks a step you turned on, x one you turned off, and both survive the dice. shift-click = free again" },
    { "feel",
      "tight: 100% = dead on the grid, lower = a looser hand. swing on 16ths or on 8ths" },
    { "alt-click a hit",
      "hear that one hit" },
    { "click a lane name",
      "lock the lane: its rhythm, its hits and its sound stay through every dice" },
    { "dice",
      "a whole new beat from the same sound (D). or only one part: kit = other hits (K), groove = another style and rhythm (G), sound = pitch, decay, tone, space per lane (S)" },
    { "nudge",
      "change about one step in eight (N). all dice respect locked lanes and forced steps" },
    { "styles",
      "in the groove panel, by genre: trap, boom bap, hip hop, edm, reggaeton. each keeps its kick and snare skeleton, the curves shape what is around it. \"the source itself\" (under free) uses the rhythm of your recording" },
    { "hats",
      "the figure of the percs lane: a steady line (drill: 3+3+2 with triplets) plus rolls (1/32s, triplets, 1/64s, ramps) into the style's snare or the bar end. rolls = how often they fire" },
    { "kit",
      "up to 8 hits, the clearest ones that differ. in the kit panel: dbl-click = favourite (always in), shift-click = skip" },
    { "family",
      "eight children of the current groove: hold one to hear it in time, double-click to take it" },
    { "icons",
      "tap = open the panel, drag up or right = the main value, double-click = default" },
    { "keys",
      "space play/stop · D dice · K G S kit, groove, sound · N nudge · 1-6 panels · O out · Cmd-Z / Shift-Cmd-Z · Esc" },
    { "out",
      "press the logo in the upper left corner (O): wav (the beat), stems (a .wav per lane), kit (every hit as a .wav, plus the .mid) and midi. drag one into the DAW or onto the desktop (Chrome), or click to save. in the browser stems and kit come as one .zip each; the plugin will drag separate files. all files start at bar 1 with the loop's length. dragging the logo itself drags the beat" },
};

constexpr float kPx = 11.0f, kTitlePx = 13.0f, kHintPx = 10.0f;
constexpr int kTitleBottom = 8, kDlBottom = 10, kHintLine = 14;   // h3 margin, dl margin, .hint line-height (:71)
} // namespace

const char* HelpOverlay::title() noexcept { return "tupstaps: draw the groove"; }
const char* HelpOverlay::hint() noexcept { return "everything is local: nothing is uploaded. click anywhere to close."; }
int HelpOverlay::rowCount() noexcept { return static_cast<int> (std::size (kEntries)); }
const char* HelpOverlay::term (int row) noexcept { return kEntries[row].dt; }
const char* HelpOverlay::text (int row) noexcept { return kEntries[row].dd; }

std::vector<juce::String> HelpOverlay::wrap (const juce::String& text, int chars)
{
    std::vector<juce::String> lines;
    juce::String line;
    for (const auto& word : juce::StringArray::fromTokens (text, " ", ""))
    {
        if (word.isEmpty())
            continue;
        if (line.isNotEmpty() && line.length() + 1 + word.length() > chars)
        {
            lines.push_back (line);
            line = word;
        }
        else
            line = line.isEmpty() ? word : line + " " + word;
    }
    if (line.isNotEmpty() || lines.empty())
        lines.push_back (line);
    return lines;
}

const std::vector<HelpOverlay::Row>& HelpOverlay::rows()
{
    static const std::vector<Row> cache = []
    {
        std::vector<Row> out;
        const float inner = static_cast<float> (kBoxW - 2 * kPadX);
        const float dtW = kDtCh * kMonoAdvance * kPx;                      // 22ch
        const int ddChars = static_cast<int> (std::floor ((inner - dtW) / (kMonoAdvance * kPx) + 1.0e-4f));
        const int dtChars = static_cast<int> (kDtCh);
        for (const auto& e : kEntries)
            out.push_back ({ wrap (juce::String::fromUTF8 (e.dt), dtChars), wrap (juce::String::fromUTF8 (e.dd), ddChars) });
        return out;
    }();
    return cache;
}

int HelpOverlay::boxHeight()
{
    int h = kPadY + static_cast<int> (kLinePx) + kTitleBottom;
    for (const auto& r : rows())
        h += static_cast<int> (kLinePx) * static_cast<int> (std::max (r.dt.size(), r.dd.size()));
    return h + kDlBottom + kHintLine + kPadY;
}

HelpOverlay::HelpOverlay (UiContext& c) : UiPart (c)
{
    subs += ctx.onUiChange.connect ([this] (UiChange what)
    {
        if (what == UiChange::help)
            repaint();
    });
}

juce::Rectangle<int> HelpOverlay::zone() const noexcept
{
    return { kBoxX, kBoxY, kBoxW, boxHeight() };
}

bool HelpOverlay::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

void HelpOverlay::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked() || e.mods.isPopupMenu())
        return;
    ctx.setHelpOpen (false);   // $('help').onclick (:1494)
}

bool HelpOverlay::handleKey (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        const bool was = ctx.ui().helpOpen;
        ctx.setHelpOpen (false);   // :1620; the others close what is theirs on the same press
        return was;
    }
    const auto mods = key.getModifiers();
    if (! mods.isCommandDown() && ! mods.isCtrlDown() && key.getTextCharacter() == '?')
    {
        ctx.setHelpOpen (! ctx.ui().helpOpen);   // :1621
        return true;
    }
    return false;
}

void HelpOverlay::paint (juce::Graphics& g)
{
    const auto box = zone();
    g.setColour (grey::line);   // outline: 1px solid var(--line), outside the box
    g.drawRect (box.expanded (1), 1);
    g.setColour (grey::bg.withAlpha (0.97f));   // background: rgba(0,0,0,.97)
    g.fillRect (box);

    const float x0 = static_cast<float> (box.getX() + kPadX);
    float y = static_cast<float> (box.getY() + kPadY);
    const float dtW = kDtCh * kMonoAdvance * kPx;

    g.setFont (mono (kTitlePx));
    g.setColour (grey::t1);
    g.drawText (juce::String (title()), juce::Rectangle<float> (x0, y, 748.0f, kLinePx), juce::Justification::centredLeft, false);
    y += kLinePx + static_cast<float> (kTitleBottom);

    g.setFont (mono (kPx));
    for (const auto& r : rows())
    {
        const std::size_t n = std::max (r.dt.size(), r.dd.size());
        g.setColour (grey::t1);
        for (std::size_t i = 0; i < r.dt.size(); ++i)
            g.drawText (r.dt[i], juce::Rectangle<float> (x0, y + static_cast<float> (i) * kLinePx, dtW, kLinePx), juce::Justification::centredLeft, false);
        g.setColour (grey::t2);
        for (std::size_t i = 0; i < r.dd.size(); ++i)
            g.drawText (r.dd[i], juce::Rectangle<float> (x0 + dtW, y + static_cast<float> (i) * kLinePx, static_cast<float> (kBoxW - 2 * kPadX) - dtW, kLinePx),
                        juce::Justification::centredLeft, false);
        y += static_cast<float> (n) * kLinePx;
    }
    y += static_cast<float> (kDlBottom);

    g.setFont (mono (kHintPx));
    g.setColour (grey::t3);
    g.drawText (juce::String (hint()), juce::Rectangle<float> (x0, y, 748.0f, static_cast<float> (kHintLine)), juce::Justification::centredLeft, false);
}

} // namespace tt::plugin::ui
