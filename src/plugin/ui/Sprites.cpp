#include "plugin/ui/Sprites.h"

#include <algorithm>
#include <cmath>

#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

namespace
{
    struct Rgba
    {
        float r, g, b, a;
    };

    Rgba lerp (const Rgba& x, const Rgba& y, float t) noexcept
    {
        return { x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t, x.a + (y.a - x.a) * t };
    }

    Rgba rgba (juce::Colour c, float a) noexcept { return { c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue(), a }; }
}

juce::Image Sprites::bake (juce::Colour hue)
{
    juce::Image img (juce::Image::ARGB, kSize, kSize, true);
    juce::Image::BitmapData bits (img, juce::Image::BitmapData::writeOnly);

    // The stops of the page's gradient (:816): mixWhite(hue, .75) at 0, hue at .9 at .22, hue at .25 at .55, hue at 0 at 1.
    const Rgba s0 = rgba (mixWhite (hue.withAlpha (1.0f), 0.75f), 1.0f);
    const Rgba s1 = rgba (hue, 0.9f), s2 = rgba (hue, 0.25f), s3 = rgba (hue, 0.0f);

    constexpr float centre = kSize / 2.0f;
    for (int y = 0; y < kSize; ++y)
        for (int x = 0; x < kSize; ++x)
        {
            // The canvas fills pixel centres; outside the radius the gradient keeps its last stop.
            const float r = std::min (1.0f, std::hypot (x + 0.5f - centre, y + 0.5f - centre) / centre);
            Rgba c;
            if (r < 0.22f)      c = lerp (s0, s1, r / 0.22f);
            else if (r < 0.55f) c = lerp (s1, s2, (r - 0.22f) / (0.55f - 0.22f));
            else                c = lerp (s2, s3, (r - 0.55f) / (1.0f - 0.55f));
            bits.setPixelColour (x, y, juce::Colour::fromFloatRGBA (c.r, c.g, c.b, c.a));
        }
    return img;
}

const juce::Image& Sprites::get (juce::Colour hue)
{
    const std::uint32_t key = hue.withAlpha (1.0f).getARGB();
    if (auto it = entries.find (key); it != entries.end())
        return it->second.image;

    if (entries.size() >= kMaxEntries)
        entries.clear();
    ++bakeCount;
    auto& e = entries[key];
    e.image = bake (hue);
    e.token.set (static_cast<std::size_t> (kSize) * kSize * 4);
    return e.image;
}

void Sprites::draw (juce::Graphics& g, juce::Colour hue, juce::Rectangle<float> dest, float alpha)
{
    if (dest.isEmpty() || alpha <= 0.0f)
        return;
    const juce::Graphics::ScopedSaveState save (g);
    g.setOpacity (alpha);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (get (hue), dest, juce::RectanglePlacement::stretchToFit);
}

void Sprites::clear()
{
    entries.clear();
}

std::size_t Sprites::bytes() const noexcept
{
    std::size_t n = 0;
    for (const auto& e : entries)
        n += e.second.token.bytes();
    return n;
}

} // namespace tt::plugin::ui
