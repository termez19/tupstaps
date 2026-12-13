#include "plugin/ui/Logo.h"

#include <algorithm>
#include <cmath>

#include "plugin/ui/Glow.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

namespace
{
// shadowBlur 6, lineWidth 1, strokeStyle #ff0000, 'lighter' (:958): the stroke and its blurred copy.
constexpr GlowRecipe kLogoRecipe { { { { 6.0f, 1.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } } }, 1 };
const juce::Colour kRed { 0xffff0000 };   // C = '#ff0000' (:954)

// The flash of :841 as the eye sees it on the page's black: the light of every pixel times k. The wave is pure red, so a
// literal CSS brightness() on its colour channels (255 * 2.2 clamps) would change nothing; the light of a glow pixel is
// its colour times its alpha, so the alpha is what grows (and the channels as well, for any other colour), all clamped.
juce::Image brightened (const juce::Image& src, float k)
{
    juce::Image out = src.createCopy();
    const juce::Image::BitmapData data (out, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < out.getHeight(); ++y)
        for (int x = 0; x < out.getWidth(); ++x)
        {
            const auto c = data.getPixelColour (x, y);
            const auto m = [k] (juce::uint8 v) { return static_cast<juce::uint8> (std::min (255.0f, std::round (static_cast<float> (v) * k))); };
            data.setPixelColour (x, y, juce::Colour (m (c.getRed()), m (c.getGreen()), m (c.getBlue()), m (c.getAlpha())));
        }
    return out;
}
} // namespace

Logo::Logo (UiContext& c) : UiPart (c)
{
    setSize (kW, kH);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);   // #logo cursor: pointer
    ctx.animator.addOnFrame (this);
    subs += ctx.onSnapshot.connect ([this] { repaint(); });
    subs += ctx.onHit.connect ([this] (int lane, float)
    {
        if (lane == 0)   // 'tups' (:840)
            startFlash();
    });
}

Logo::~Logo()
{
    ctx.animator.want (this, false);
    ctx.animator.removeOnFrame (this);
}

bool Logo::handleKey (const juce::KeyPress&)
{
    return false;
}

juce::Rectangle<int> Logo::zone() const noexcept
{
    return getLocalBounds();
}

bool Logo::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

const char* Logo::tip() noexcept
{
    return "out: press for wav, stems, kit, midi (O) \xC2\xB7 drag: the beat as .wav";   // :183
}

juce::String Logo::getTooltip()
{
    return juce::String::fromUTF8 (tip());
}

ExportService& Logo::service()
{
    if (service_ == nullptr)
        service_ = std::make_unique<ExportService> (ctx.engine);
    return *service_;
}

bool Logo::startDrag()
{
    if (ctx.snap().exportPlan == nullptr)
        return false;   // `if (!M) return;` (:962)
    const auto r = service().prepare (ExportKind::wav);
    if (! r.ok())
    {
        ctx.say (r.error.isNotEmpty() ? r.error : juce::String ("nothing to drag"));
        return false;
    }
    if (! ExportService::dragOut (juce::StringArray (r.files.getFirst().getFullPathName()), this))
    {
        ctx.say ("could not start the drag");
        return false;
    }
    ctx.say ("dragging " + r.files.getFirst().getFileName());
    return true;
}

void Logo::mouseDown (const juce::MouseEvent&)
{
    dragged_ = false;
}

void Logo::mouseDrag (const juce::MouseEvent& e)
{
    if (dragged_ || e.mods.isPopupMenu() || e.getDistanceFromDragStart() <= kDragPx)
        return;
    dragged_ = true;   // one drag per press
    startDrag();
}

void Logo::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked() || e.mods.isPopupMenu())
        return;
    ctx.setExportOpen (! ctx.ui().exportOpen);   // openX() toggles (:1051, :1045)
}

// ---- the wave --------------------------------------------------------------------------------------------------------------------

std::vector<float> Logo::columnsFor (const std::vector<float>& x)
{
    std::vector<float> out (static_cast<std::size_t> (kW), 0.0f);
    const auto n = static_cast<long long> (x.size());
    if (n <= 0)
        return out;
    for (int c = 0; c < kW; ++c)
    {
        float m = 0.0f;
        const long long i0 = static_cast<long long> (std::floor (static_cast<double> (c) * static_cast<double> (n) / kW));
        const long long i1 = static_cast<long long> (std::floor (static_cast<double> (c + 1) * static_cast<double> (n) / kW));
        for (long long i = i0; i < i1; i += 4)   // every 4th sample, like the page
            m = std::max (m, std::abs (x[static_cast<std::size_t> (i)]));
        const double a = std::pow (static_cast<double> (m) / 0.89, 0.8) * (kH / 2.0 - 2.0);
        out[static_cast<std::size_t> (c)] = static_cast<float> (a);
    }
    return out;
}

float Logo::brightnessAt (double ms) noexcept
{
    const double t = std::clamp (ms / kFlashMs, 0.0, 1.0);
    return static_cast<float> (kFlashBrightness + (1.0 - kFlashBrightness) * t);
}

void Logo::rebuild()
{
    const auto* cur = ctx.snap().current();
    const Buffer mixNow = cur != nullptr ? cur->mix : Buffer {};
    if (mixNow != mix_ || mix_ == nullptr)
    {
        mix_ = mixNow;
        cols_ = mix_ != nullptr ? columnsFor (*mix_) : std::vector<float> {};
        image_ = {};
    }
}

void Logo::paint (juce::Graphics& g)
{
    rebuild();
    if (cols_.empty())
        return;   // no beat: the page draws nothing (:950)

    const float scale = std::max (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int scaleMilli = juce::roundToInt (scale * 1000.0f);
    if (! image_.isValid() || scaleMilli != imageScaleMilli_)
    {
        imageScaleMilli_ = scaleMilli;
        juce::Path p;
        for (int c = 0; c < kW; ++c)
        {
            const float a = cols_[static_cast<std::size_t> (c)];
            if (! (a > 0.0f))
                continue;
            p.startNewSubPath (static_cast<float> (c) + 0.5f, kH / 2.0f - a);
            p.lineTo (static_cast<float> (c) + 0.5f, kH / 2.0f + a);
        }
        image_ = juce::Image (juce::Image::ARGB, juce::roundToInt (kW * scale), juce::roundToInt (kH * scale), true, juce::NativeImageType());
        if (! p.isEmpty())
        {
            const auto glow = GlowCache::bake (p, kRed, kLogoRecipe, scale);
            if (glow.image.isValid())
            {
                juce::Graphics gi (image_);
                gi.drawImageAt (glow.image, glow.origin.x, glow.origin.y);
            }
        }
    }

    const juce::Graphics::ScopedSaveState state (g);
    g.addTransform (juce::AffineTransform::scale (1.0f / scale));
    g.drawImageAt (brightness_ > 1.0001f ? brightened (image_, brightness_) : image_, 0, 0);
}

// ---- the flash ---------------------------------------------------------------------------------------------------------------------------

void Logo::startFlash()
{
    flashing_ = true;
    flashStart_ = ctx.animator.nowMs();
    brightness_ = kFlashBrightness;
    ctx.animator.want (this, true);
    repaint();
}

void Logo::onFrame (double now)
{
    if (! flashing_)
    {
        ctx.animator.want (this, false);
        return;
    }
    const double e = now - flashStart_;
    if (e >= kFlashMs)
    {
        flashing_ = false;
        brightness_ = 1.0f;
        ctx.animator.want (this, false);
    }
    else
        brightness_ = brightnessAt (e);
    repaint();
}

} // namespace tt::plugin::ui
