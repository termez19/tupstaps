#include "plugin/ui/Playhead.h"

#include <algorithm>
#include <cmath>

#include "plugin/ui/StageGeom.h"

namespace tt::plugin::ui
{

namespace
{
// The normal distribution up to x (sigma 1).
double phi (double x) noexcept { return 0.5 * (1.0 + std::erf (x / std::sqrt (2.0))); }

// box-shadow: 0 0 6px #fff, 0 0 14px rgba(0,255,162,.7) around a bar of 1 x 322 px (index.html:59): the bar blurred
// with sigma = blur / 2, the white shadow over the green one. One logical px per pixel; the glow is smooth, so the
// window scale only stretches it.
juce::Image bakeGlow()
{
    const int pad = Playhead::kGlowPad, w = 2 * pad + 1, h = static_cast<int> (Playhead::kHeight) + 2 * pad;
    juce::Image img (juce::Image::ARGB, w, h, true);
    {
        const juce::Image::BitmapData data (img, juce::Image::BitmapData::writeOnly);
        const auto cover = [] (double lo, double hi, double sigma) { return phi (hi / sigma) - phi (lo / sigma); };
        for (int y = 0; y < h; ++y)
        {
            // The middle of the pixel is y + 0.5; the bar covers pad..pad+322.
            const double y0 = y - pad, y1 = y0 - Playhead::kHeight;
            for (int x = 0; x < w; ++x)
            {
                const double x0 = x - pad;   // the bar covers 0..1
                const auto shadow = [&] (double sigma)
                {
                    return cover (x0 - 0.5, x0 + 0.5, sigma) * cover (y1 + 0.5, y0 + 0.5, sigma);
                };
                // The white shadow lies over the green one (0, 255, 162).
                const double white = shadow (3.0), green = 0.7 * shadow (7.0) * (1.0 - white);
                const double a = white + green;
                if (a <= 0.0)
                    continue;
                data.setPixelColour (x, y, juce::Colour::fromFloatRGBA (static_cast<float> (white / a), 1.0f,
                                                                        static_cast<float> ((white + green * (162.0 / 255.0)) / a),
                                                                        static_cast<float> (a)));
            }
        }
    }
    return img;
}
} // namespace

Playhead::Playhead (UiContext& c) : UiPart (c)
{
    setInterceptsMouseClicks (false, false);
    ctx.animator.addOnFrame (this);
    subs += ctx.onPlaying.connect ([this] (bool on) { setPlaying (on); });
    setPlaying (ctx.playing());
}

Playhead::~Playhead()
{
    ctx.animator.want (this, false);
    ctx.animator.removeOnFrame (this);
}

float Playhead::xFor (float phase, float lagSeconds, double loopSeconds) noexcept
{
    double ph = phase;
    if (loopSeconds > 0.0)
        ph -= static_cast<double> (lagSeconds) / loopSeconds;   // index.html:897
    ph -= std::floor (ph);
    return static_cast<float> (stage::loopToX (ph));
}

void Playhead::setPlaying (bool on)
{
    ctx.animator.want (this, on);
    update();
}

void Playhead::onFrame (double)
{
    update();
}

void Playhead::update()
{
    float x = -1.0f;
    if (ctx.playing())
    {
        const auto& view = ctx.engine.playView();
        const Products* cur = ctx.snap().current();
        x = xFor (view.phase.load (std::memory_order_relaxed), view.lagSeconds.load (std::memory_order_relaxed),
                  cur != nullptr ? cur->pat.dur : 0.0);
    }
    if (x == x_)
        return;
    const auto strip = [this] (float at)
    {
        if (at >= 0.0f)
            repaint (static_cast<int> (std::floor (at)) - kGlowPad - 1, 0, 2 * kGlowPad + 4, getHeight());
    };
    strip (x_);
    x_ = x;
    strip (x_);
}

void Playhead::paint (juce::Graphics& g)
{
    if (x_ < 0.0f)
        return;
    if (glow_.isNull())
        glow_ = bakeGlow();
    const float pad = static_cast<float> (kGlowPad);
    g.setOpacity (1.0f);
    g.drawImage (glow_, juce::Rectangle<float> (x_ - pad, kTop - pad, static_cast<float> (glow_.getWidth()),
                                                static_cast<float> (glow_.getHeight())));
    g.setColour (juce::Colours::white);
    g.fillRect (juce::Rectangle<float> (x_, kTop, 1.0f, kHeight));
}

} // namespace tt::plugin::ui
