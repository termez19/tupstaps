// The glyphs of the five lanes (LANE_GLYPH, proto/index.html:263-269) and the lane colours (HUE, dsp.js:8).
// A glyph is a thin curve in a 28 x 16 box (the page's svg viewBox, :1335); the caller strokes it 1.2 px, round caps
// and joins, in the lane colour (the mix row, the export chips). Message thread only.
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace tt::plugin::ui
{

inline constexpr float kLaneGlyphW = 28.0f, kLaneGlyphH = 16.0f;

// The SVG path data of a lane (0..4: tups, taps, percs, tones, texture); an empty view for another index.
const char* laneGlyphData (int lane) noexcept;

// The glyph as a Path in its 28 x 16 box (cached; an empty Path for another index).
const juce::Path& laneGlyph (int lane);

// The colour of a lane (HUE: #ff0000, #ff9000, #ffe600, #00e1ff, #9a4dff). White for another index.
juce::Colour laneColour (int lane);

// Parses SVG path data with the absolute commands M L C S Q T (all the page's glyphs use only these; a number list
// may be separated by blanks or commas, a sign starts a new number). An unknown command ends the parse. Exposed for tests.
juce::Path parseSvgPath (const juce::String& data);

} // namespace tt::plugin::ui
