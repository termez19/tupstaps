// The glow sprites of the effects (proto/index.html:813-821): a radial gradient on 48 x 48 px, white-hot in the middle,
// the colour in the ring, transparent at the rim; one per colour, cached. The page draws them with the 'lighter' blend
// instead of shadowBlur (flashes, beams, the glow round the playhead). JUCE has no additive blend: the sprite is
// premultiplied ARGB, which over a black stage is the same as adding, and the effects layer draws it as it is.
// Message thread only.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>

#include <juce_graphics/juce_graphics.h>

#include "plugin/ui/Glow.h"

namespace tt::plugin::ui
{

class Sprites
{
public:
    static constexpr int kSize = 48;                 // px of the sprite (the page's canvas)
    static constexpr std::size_t kMaxEntries = 32;   // colours kept; the cache is cleared when it is full

    Sprites() = default;
    Sprites (const Sprites&) = delete;
    Sprites& operator= (const Sprites&) = delete;

    // The sprite of a colour (the alpha of the colour is ignored). Valid until the next call that can clear the cache.
    const juce::Image& get (juce::Colour hue);

    // Draws the sprite of `hue` scaled into `dest` (logical px) with the given opacity (globalAlpha).
    void draw (juce::Graphics& g, juce::Colour hue, juce::Rectangle<float> dest, float alpha = 1.0f);

    void clear();
    std::size_t size() const noexcept { return entries.size(); }
    std::size_t bytes() const noexcept;
    int bakes() const noexcept { return bakeCount; }   // for tests

    // The sprite without a cache (tests, the gallery).
    static juce::Image bake (juce::Colour hue);

private:
    struct Entry
    {
        juce::Image image;
        CacheBytesToken token;
    };

    std::map<std::uint32_t, Entry> entries;
    int bakeCount = 0;
};

} // namespace tt::plugin::ui
