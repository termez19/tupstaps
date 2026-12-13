#include "plugin/ui/StageView.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "core/tables.h"
#include "plugin/ui/LaneGlyphs.h"
#include "plugin/ui/StageGeom.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

namespace
{
namespace sg = stage;

constexpr int kLanes = tt::kLanes;

// ---- colours and text ------------------------------------------------------------------------------------------

juce::Colour grey8 (int v) noexcept
{
    const auto u = static_cast<juce::uint8> (v);
    return juce::Colour (u, u, u);
}

// A colour drawn with the 'lighter' blend and globalAlpha a over black: the colour times a, opaque.
juce::Colour onBlack (juce::Colour c, float a) noexcept
{
    const auto m = [a] (juce::uint8 v) { return static_cast<juce::uint8> (std::clamp (std::lround (v * a), 0L, 255L)); };
    return juce::Colour (m (c.getRed()), m (c.getGreen()), m (c.getBlue()));
}

// 'lighter' of two opaque colours: the channels added, cut at 255.
juce::Colour addColours (juce::Colour a, juce::Colour b) noexcept
{
    const auto s = [] (juce::uint8 x, juce::uint8 y) { return static_cast<juce::uint8> (std::min (255, x + y)); };
    return juce::Colour (s (a.getRed(), b.getRed()), s (a.getGreen(), b.getGreen()), s (a.getBlue(), b.getBlue()));
}

// Canvas text with a baseline: x is the left edge (or the right edge when right is true).
void text (juce::Graphics& g, const juce::Font& font, const juce::String& s, float x, float baseline, bool right = false)
{
    if (right)
        x -= juce::GlyphArrangement::getStringWidth (font, s);
    juce::GlyphArrangement ga;
    ga.addLineOfText (font, s, x, baseline);
    ga.draw (g);
}

// textBaseline 'middle' at y: the middle of the em box sits a little above the baseline.
float middleBaseline (float y, float px) noexcept { return y + 0.35f * px; }

float jsRoundF (double v) noexcept { return static_cast<float> (std::floor (v + 0.5)); }

// ---- the blur on planes ---------------------------------------------------------------------------------------

struct Planes
{
    int w = 0, h = 0;
    std::vector<std::uint8_t> r, g, b;
    Planes() = default;
    Planes (int w_, int h_) : w (w_), h (h_)
    {
        const auto n = static_cast<std::size_t> (w) * static_cast<std::size_t> (h);
        r.assign (n, 0);
        g.assign (n, 0);
        b.assign (n, 0);
    }
    void blur (float sigma)
    {
        glowBlur (r.data(), w, h, w, sigma);
        glowBlur (g.data(), w, h, w, sigma);
        glowBlur (b.data(), w, h, w, sigma);
    }
};

// The premultiplied channels of an ARGB image.
Planes planesOf (const juce::Image& img)
{
    Planes p (img.getWidth(), img.getHeight());
    const juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < p.h; ++y)
    {
        const auto* px = reinterpret_cast<const juce::PixelARGB*> (bd.getLinePointer (y));
        const auto row = static_cast<std::size_t> (y) * static_cast<std::size_t> (p.w);
        for (int x = 0; x < p.w; ++x)
        {
            p.r[row + static_cast<std::size_t> (x)] = px[x].getRed();
            p.g[row + static_cast<std::size_t> (x)] = px[x].getGreen();
            p.b[row + static_cast<std::size_t> (x)] = px[x].getBlue();
        }
    }
    return p;
}

std::uint8_t sat8 (int v) noexcept { return static_cast<std::uint8_t> (std::clamp (v, 0, 255)); }

// What is drawn 'lighter' over black needs no alpha; the pixel is premultiplied with alpha = its brightest channel, so
// a normal source-over of it over the dim grid lines is the sum that the page makes (up to those lines).
void setAdditive (juce::PixelARGB& px, int r, int g, int b) noexcept
{
    const auto rr = sat8 (r), gg = sat8 (g), bb = sat8 (b);
    px.setARGB (std::max ({ rr, gg, bb }), rr, gg, bb);
}

// Bytes of an image for the cache accounting of Glow.h.
std::size_t imageBytes (const juce::Image& img) noexcept
{
    return img.isValid() ? static_cast<std::size_t> (img.getWidth()) * static_cast<std::size_t> (img.getHeight()) * 4u : 0u;
}

// ---- the glow of the hits -------------------------------------------------------------------------------------

float hitHeight (const tt::Hit& h) noexcept { return static_cast<float> (5.0 + 10.0 * std::clamp (h.gain, 0.0, 1.0)); }
float hitAlpha (const tt::Hit& h) noexcept { return h.rep ? 0.55f : 1.0f; }

// A lane is drawn in its colour when it has a pool and is not muted (index.html:462, 480).
bool laneLive (const tt::Products& V, const tt::State& S, int l) noexcept
{
    return ! V.pools[static_cast<std::size_t> (l)].empty() && ! S.lanes[static_cast<std::size_t> (l)].mute;
}

// Where the shapes of a hit are (the same geometry paints them and makes their shadow): the callback gets the shape
// kind: 0 a plain rectangle, 1 a roll note, 2 the reversed triangle.
template <typename Rect, typename Tri>
void hitShapes (const tt::Hit& h, const tt::Pattern& pat, double ym, Rect&& rect, Tri&& tri)
{
    const double x = sg::hitX (h, pat), hh = hitHeight (h);
    if (h.roll != 0)
        rect (x, ym - hh / 2 - h.semis * 0.6, 1.6, hh, 1, 0);
    else if (h.sub == 2)
        rect (x, ym - hh / 2, 2.6, hh, 0, 0);
    else if (h.rev)
        tri (x, ym, hh);
    else if (h.rat > 1)
    {
        const double dx = (sg::TL + (h.s + 1) * sg::stepWidth (pat.steps) - 1 - x) / h.rat;
        for (int j = 0; j < h.rat; ++j)
            rect (x + j * dx, ym - hh / 2 + j * 1.5, 1.6, hh - j * 3, 0, j);
    }
    else
        rect (x, ym - hh / 2, 4, hh, 0, 0);
}

// The glow of every live hit: the page's shadowBlur 8 (sigma 4) for the shapes and 4 (sigma 2) for a roll note, in
// the colour of the lane, added. One image over the lanes with a margin of 16 px.
stagewave::Baked bakeHitGlow (const tt::Products& V, const tt::State& S, float scale)
{
    constexpr double M = 16;
    const juce::Rectangle<float> dest (static_cast<float> (sg::TL - M), static_cast<float> (sg::LY0 - M),
                                       static_cast<float> (sg::TW + 2 * M), static_cast<float> (sg::LAST - sg::LY0 + 2 * M));
    const int W = static_cast<int> (std::ceil (dest.getWidth() * scale)), H = static_cast<int> (std::ceil (dest.getHeight() * scale));
    juce::Image out (juce::Image::ARGB, W, H, true);
    const int bandH = static_cast<int> (std::ceil ((sg::LH + 2 * M) * scale));

    for (int l = 0; l < kLanes; ++l)
    {
        if (! laneLive (V, S, l))
            continue;
        const auto& hits = V.pat.lanes[static_cast<std::size_t> (l)].hits;
        if (hits.empty())
            continue;

        const double y0 = sg::laneY (l), ym = sg::laneMidY (l);
        const int by = static_cast<int> (std::floor ((y0 - M - dest.getY()) * scale));   // the band's row in the image
        std::array<juce::Image, 2> masks { juce::Image (juce::Image::SingleChannel, W, bandH, true),
                                           juce::Image (juce::Image::SingleChannel, W, bandH, true) };
        std::array<bool, 2> used { false, false };
        const auto xf = juce::AffineTransform::translation (-dest.getX(), static_cast<float> (-(dest.getY() + by / static_cast<double> (scale)))).scaled (scale);
        std::array<std::unique_ptr<juce::Graphics>, 2> gs { std::make_unique<juce::Graphics> (masks[0]), std::make_unique<juce::Graphics> (masks[1]) };
        for (auto& gp : gs)
            gp->addTransform (xf);

        for (const auto& h : hits)
        {
            const float a = hitAlpha (h);
            const auto rect = [&] (double x, double y, double w, double hh, int kind, int)
            {
                gs[static_cast<std::size_t> (kind)]->setColour (juce::Colours::white.withAlpha (a));
                gs[static_cast<std::size_t> (kind)]->fillRect (juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (y),
                                                                                      static_cast<float> (w), static_cast<float> (hh)));
                used[static_cast<std::size_t> (kind)] = true;
            };
            const auto tri = [&] (double x, double ymid, double hh)
            {
                juce::Path p;
                p.addTriangle (static_cast<float> (x), static_cast<float> (ymid), static_cast<float> (x + 6), static_cast<float> (ymid - hh / 2),
                               static_cast<float> (x + 6), static_cast<float> (ymid + hh / 2));
                gs[0]->setColour (juce::Colours::white.withAlpha (a));
                gs[0]->fillPath (p);
                used[0] = true;
            };
            hitShapes (h, V.pat, ym, rect, tri);
        }
        gs[0].reset();
        gs[1].reset();

        const auto hue = laneColour (l);
        const std::array<float, 2> sigma { 4.0f * scale, 2.0f * scale };
        const juce::Image::BitmapData od (out, juce::Image::BitmapData::readWrite);
        std::vector<int> acc (static_cast<std::size_t> (W) * static_cast<std::size_t> (bandH), 0);
        for (std::size_t k = 0; k < 2; ++k)
        {
            if (! used[k])
                continue;
            juce::Image::BitmapData md (masks[k], juce::Image::BitmapData::readWrite);
            glowBlur (md.data, W, bandH, md.lineStride, sigma[k]);
            for (int y = 0; y < bandH; ++y)
            {
                const auto* row = md.getLinePointer (y);
                for (int x = 0; x < W; ++x)
                    acc[static_cast<std::size_t> (y) * static_cast<std::size_t> (W) + static_cast<std::size_t> (x)] += row[x];
            }
        }
        for (int y = 0; y < bandH && by + y < H; ++y)
        {
            if (by + y < 0)
                continue;
            auto* px = reinterpret_cast<juce::PixelARGB*> (od.getLinePointer (by + y));
            for (int x = 0; x < W; ++x)
            {
                const int m = std::min (255, acc[static_cast<std::size_t> (y) * static_cast<std::size_t> (W) + static_cast<std::size_t> (x)]);
                if (m == 0)
                    continue;
                setAdditive (px[x], px[x].getRed() + (hue.getRed() * m + 127) / 255, px[x].getGreen() + (hue.getGreen() * m + 127) / 255,
                             px[x].getBlue() + (hue.getBlue() * m + 127) / 255);
            }
        }
    }
    return { out, dest };
}

// The forced mark of a step (index.html:460-475): [ ] hugs the cell of a step forced on, x = forced off.
void forcedMark (juce::Graphics& g, int s, int steps, double y0, double ym, int forced)
{
    const double sw = sg::stepWidth (steps);
    const float x0 = jsRoundF (sg::TL + s * sw) + 0.5f, x1 = jsRoundF (sg::TL + (s + 1) * sw) - 1.5f;
    const float top = static_cast<float> (y0), bot = static_cast<float> (y0 + sg::LH);
    juce::Path p;
    if (forced == 1)
    {
        g.setColour (grey8 (0xa0));
        p.startNewSubPath (x0 + 2, top + 2.5f);
        p.lineTo (x0, top + 2.5f);
        p.lineTo (x0, bot - 2.5f);
        p.lineTo (x0 + 2, bot - 2.5f);
        p.startNewSubPath (x1 - 2, top + 2.5f);
        p.lineTo (x1, top + 2.5f);
        p.lineTo (x1, bot - 2.5f);
        p.lineTo (x1 - 2, bot - 2.5f);
    }
    else
    {
        g.setColour (grey8 (0x5a));
        const float cx = x0 + (x1 - x0) / 2, my = static_cast<float> (ym);
        p.startNewSubPath (cx - 2.5f, my - 2.5f);
        p.lineTo (cx + 2.5f, my + 2.5f);
        p.startNewSubPath (cx + 2.5f, my - 2.5f);
        p.lineTo (cx - 2.5f, my + 2.5f);
    }
    g.strokePath (p, juce::PathStrokeType (1.0f));
}

// drawLock (index.html:533-538): a 7 x 5.5 body and a shackle.
void drawLock (juce::Graphics& g, float x, float y, juce::Colour c)
{
    g.setColour (c);
    g.drawRect (juce::Rectangle<float> (x, y + 4.0f, 8.0f, 6.5f), 1.0f);   // strokeRect(x + .5, y + 4.5, 7, 5.5)
    juce::Path p;
    p.startNewSubPath (x + 2, y + 4.5f);
    p.lineTo (x + 2, y + 3);
    p.addCentredArc (x + 4, y + 3, 2, 2, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, false);
    p.lineTo (x + 6, y + 4.5f);
    g.strokePath (p, juce::PathStrokeType (1.0f));
}

juce::String numberText (double v)
{
    if (std::floor (v) == v && std::abs (v) < 1e9)
        return juce::String (static_cast<int> (v));
    auto s = juce::String (v, 6);
    while (s.endsWithChar ('0'))
        s = s.dropLastCharacters (1);
    return s.endsWithChar ('.') ? s.dropLastCharacters (1) : s;
}

// The tail of the axis (index.html:505): style, bpm, swing, tight.
juce::String axisTail (const tt::State& S)
{
    const juce::String dot = juce::String::fromUTF8 (" \xc2\xb7 ");
    juce::String t = juce::String (S.style) + dot + numberText (S.bpm) + " bpm" + dot + "swing " + juce::String (static_cast<int> (jsRoundF (S.swing * 100))) + "%";
    if (S.swing > 0 && S.swingGrid == 8)
        t += " on 8ths";
    if (S.tight < 0.995)
        t += dot + "tight " + juce::String (static_cast<int> (jsRoundF (S.tight * 100))) + "%";
    return t;
}

} // namespace

// ---- the wave ---------------------------------------------------------------------------------------------------

namespace stagewave
{

std::array<double, tt::kLanes> laneGains (const tt::State& S)
{
    std::array<double, tt::kLanes> g {};
    for (std::size_t l = 0; l < g.size(); ++l)
        g[l] = S.lanes[l].mute ? 0.0 : std::pow (10.0, S.lanes[l].db / 20.0);
    return g;
}

int dominantLane (const tt::Stems& stems, const std::array<double, tt::kLanes>& gains, std::size_t i0, std::size_t i1) noexcept
{
    int best = -1;
    double bv = 0;
    for (std::size_t l = 0; l < stems.size(); ++l)
    {
        const auto& st = stems[l];
        double sm = 0;
        for (std::size_t i = i0; i < i1 && i < st.size(); i += 2)
            sm = std::max (sm, static_cast<double> (std::abs (st[i])));
        sm *= gains[l];
        if (sm > bv)
        {
            bv = sm;
            best = static_cast<int> (l);
        }
    }
    return best;
}

std::vector<Column> columns (std::span<const float> mix, const tt::Stems& stems, const std::array<double, tt::kLanes>& gains, int cols)
{
    std::vector<Column> out (static_cast<std::size_t> (std::max (cols, 0)));
    const std::size_t N = mix.size();
    for (int c = 0; c < cols; ++c)
    {
        const std::size_t i0 = static_cast<std::size_t> (std::floor (static_cast<double> (c) * static_cast<double> (N) / cols));
        const std::size_t i1 = std::max (i0 + 1, static_cast<std::size_t> (std::floor (static_cast<double> (c + 1) * static_cast<double> (N) / cols)));
        float m = 0.0f;
        for (std::size_t i = i0; i < i1 && i < N; ++i)
            m = std::max (m, std::abs (mix[i]));
        auto& col = out[static_cast<std::size_t> (c)];
        col.amp = static_cast<float> (std::pow (static_cast<double> (m) / 0.89, 0.9));
        col.dom = dominantLane (stems, gains, i0, i1);
    }
    return out;
}

Baked bake (const std::vector<Column>& cols, bool fast, float scale)
{
    constexpr double H = sg::WY1 - sg::WY0, mid = H / 2;
    // The glow spreads 3 sigma: 30 px for the blur 10, 9 for the blur 3.
    const double M = fast ? 9.0 : 30.0;
    const juce::Rectangle<float> dest (static_cast<float> (sg::TL - M), static_cast<float> (sg::WY0 - M), static_cast<float> (sg::TW + 2 * M),
                                       static_cast<float> (H + 2 * M));
    const int W = static_cast<int> (std::ceil (dest.getWidth() * scale)), Hp = static_cast<int> (std::ceil (dest.getHeight() * scale));

    juce::Image src (juce::Image::ARGB, W, Hp, true);
    {
        juce::Graphics g (src);
        g.addTransform (juce::AffineTransform::translation (static_cast<float> (M), static_cast<float> (M)).scaled (scale));
        // Two passes over all the columns: the lane colour at 0.5, then the light core (:561-568).
        for (int pass = 0; pass < 2; ++pass)
            for (std::size_t c = 0; c < cols.size(); ++c)
            {
                const auto& col = cols[c];
                if (col.dom < 0)
                    continue;
                const auto hue = laneColour (col.dom);
                const double a = std::min (static_cast<double> (col.amp) * (mid - 3), mid);
                if (pass == 0)
                {
                    g.setColour (hue.withAlpha (0.5f));
                    g.fillRect (juce::Rectangle<float> (static_cast<float> (c), static_cast<float> (mid - a), 1.0f, static_cast<float> (2 * a)));
                }
                else
                {
                    const double b = a * 0.22;
                    g.setColour (mixWhite (hue, 0.45f));
                    g.fillRect (juce::Rectangle<float> (static_cast<float> (c), static_cast<float> (mid - b), 1.0f, static_cast<float> (2 * b)));
                }
            }
    }

    // The glow, added: the blur 3 at 0.55 and (not when fast) the blur 10 at 0.7 over the sharp picture.
    const Planes sharp = planesOf (src);
    Planes b3 = sharp, b10;
    b3.blur (3.0f * scale);
    if (! fast)
    {
        b10 = sharp;
        b10.blur (10.0f * scale);
    }
    juce::Image out (juce::Image::ARGB, W, Hp, true);
    {
        const juce::Image::BitmapData bd (out, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < Hp; ++y)
        {
            auto* px = reinterpret_cast<juce::PixelARGB*> (bd.getLinePointer (y));
            const auto row = static_cast<std::size_t> (y) * static_cast<std::size_t> (W);
            for (int x = 0; x < W; ++x)
            {
                const auto i = row + static_cast<std::size_t> (x);
                const auto mixc = [&] (const std::vector<std::uint8_t>& s, const std::vector<std::uint8_t>& p3, const std::vector<std::uint8_t>& p10)
                {
                    return static_cast<int> (s[i] + std::lround (0.55 * p3[i] + (fast ? 0.0 : 0.7 * p10[i])));
                };
                const int r = mixc (sharp.r, b3.r, fast ? sharp.r : b10.r), gg = mixc (sharp.g, b3.g, fast ? sharp.g : b10.g),
                          b = mixc (sharp.b, b3.b, fast ? sharp.b : b10.b);
                if (r + gg + b != 0)
                    setAdditive (px[x], r, gg, b);
            }
        }
    }
    return { out, dest };
}

} // namespace stagewave

// ---- the component ----------------------------------------------------------------------------------------------

StageView::StageView (UiContext& c) : UiPart (c)
{
    subs += ctx.onSnapshot.connect ([this] { repaint(); });
}

bool StageView::handleKey (const juce::KeyPress&)
{
    return false;
}

juce::Rectangle<int> StageView::zone() const noexcept
{
    return getLocalBounds();
}

bool StageView::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

void StageView::ensureBaked (float scale)
{
    const auto& snap = ctx.snap();
    const int milli = static_cast<int> (std::lround (scale * 1000.0f));
    if (hasBaked_ && bakedGeneration_ == snap.generation && bakedScaleMilli_ == milli)
        return;
    hasBaked_ = true;
    bakedGeneration_ = snap.generation;
    bakedScaleMilli_ = milli;
    ++bakes_;

    wave_ = {};
    hitGlow_ = {};
    const tt::Products* V = snap.current();
    if (V != nullptr)
    {
        if (V->mix != nullptr && V->stems != nullptr)
            wave_ = stagewave::bake (stagewave::columns (*V->mix, *V->stems, stagewave::laneGains (snap.S), static_cast<int> (sg::TW)), V->fast, scale);
        hitGlow_ = bakeHitGlow (*V, snap.S, scale);
    }
    waveBytes_.set (imageBytes (wave_.image));
    glowBytes_.set (imageBytes (hitGlow_.image));
}

void StageView::paint (juce::Graphics& g)
{
    const auto& snap = ctx.snap();
    const tt::Products* V = snap.current();
    if (V == nullptr)
        return;
    const tt::State& S = snap.S;
    const tt::Pattern& pat = V->pat;
    const int steps = pat.steps;
    if (steps <= 0)
        return;

    ensureBaked (std::max (0.01f, g.getInternalContext().getPhysicalPixelScaleFactor()));

    const double sw = sg::stepWidth (steps);
    const auto line = [&g] (double x, double y, double w, double h) { g.fillRect (juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (y), static_cast<float> (w), static_cast<float> (h))); };
    const double LAST = sg::LAST;

    // ---- the grid (index.html:438-448): every second beat shaded, bar lines the strongest, 16th lines only in the lanes.
    g.setColour (grey8 (0x0b));
    for (int b = 1; b < steps / 4; b += 2)
        line (sg::TL + b * 4 * sw, sg::LY0, 4 * sw, LAST - sg::LY0);
    for (int s = 0; s <= steps; ++s)
    {
        const double x = jsRoundF (sg::TL + s * sw);
        const bool bar = s % 16 == 0, beat = s % 4 == 0;
        if (beat)
        {
            g.setColour (grey8 (bar ? 0x2e : 0x16));
            line (x, sg::WY0 - 6, 1, sg::LY0 - (sg::WY0 - 6));
        }
        g.setColour (grey8 (bar ? 0x5a : beat ? 0x30 : 0x19));
        line (x, sg::LY0, 1, (bar ? LAST + 18 : beat ? LAST + 4 : LAST) - sg::LY0);
    }
    g.setColour (grey8 (0x1c));
    line (12, LAST, sg::TR - 12, 1);
    g.setColour (grey8 (0x14));
    line (sg::TL, (sg::WY0 + sg::WY1) / 2, sg::TR - sg::TL, 1);

    // ---- the wave
    if (wave_.image.isValid())
        g.drawImage (wave_.image, wave_.dest);

    // ---- the lanes: names, hints, the lock, the forced marks
    for (int l = 0; l < kLanes; ++l)
    {
        const auto ul = static_cast<std::size_t> (l);
        const double y0 = sg::laneY (l), ym = sg::laneMidY (l);
        const bool live = ! V->pools[ul].empty() && ! S.lanes[ul].mute;
        g.setColour (grey8 (0x1c));
        line (12, y0, sg::TR - 12, 1);
        g.setColour (live ? laneColour (l).withAlpha (0.9f) : grey8 (0x33));
        text (g, mono (10.0f), juce::String (tt::kLaneNameViews[ul].data(), tt::kLaneNameViews[ul].size()), 14, middleBaseline (static_cast<float> (ym - 4), 10.0f));
        g.setColour (live ? grey8 (0x55) : grey8 (0x2a));
        text (g, mono (8.0f), juce::String (tt::kHint[ul].data(), tt::kHint[ul].size()), 14, middleBaseline (static_cast<float> (ym + 6), 8.0f));
        if (S.lanes[ul].lock)
            drawLock (g, 62, static_cast<float> (ym - 10), grey::t1);
        for (int s = 0; s < steps; ++s)
        {
            const int f = S.forced[ul][static_cast<std::size_t> (s)];
            if (f == 0 || f == 1)
                forcedMark (g, s, steps, y0, ym, f);
        }
    }

    // ---- the hits: the glow under the shapes
    if (hitGlow_.image.isValid())
        g.drawImage (hitGlow_.image, hitGlow_.dest);
    for (int l = 0; l < kLanes; ++l)
    {
        const double ym = sg::laneMidY (l);
        const bool live = laneLive (*V, S, l);
        const auto hue = laneColour (l);
        for (const auto& h : pat.lanes[static_cast<std::size_t> (l)].hits)
        {
            const double x = sg::hitX (h, pat), hh = hitHeight (h);
            const float a = hitAlpha (h);
            if (! live)
            {
                if (! (h.roll > 1))
                {
                    g.setColour (onBlack (grey8 (0x33), a));
                    g.drawRect (juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (ym - hh / 2 - 0.5), 4.0f, static_cast<float> (hh + 1)), 1.0f);
                }
                continue;
            }
            const auto fill = [&g] (double fx, double fy, double fw, double fh, juce::Colour c)
            {
                g.setColour (c);
                g.fillRect (juce::Rectangle<float> (static_cast<float> (fx), static_cast<float> (fy), static_cast<float> (fw), static_cast<float> (fh)));
            };
            const auto c = onBlack (hue, a);
            if (h.roll != 0)   // a note of a hat roll: thin, its height is its loudness, it rides up or down with its pitch
                fill (x, ym - hh / 2 - h.semis * 0.6, 1.6, hh, onBlack (h.roll == 1 ? mixWhite (hue, 0.35f) : hue, a));
            else if (h.sub == 2)   // a note between the 16th lines (a triplet): a full hit, only narrower
            {
                fill (x, ym - hh / 2, 2.6, hh, c);
                fill (x + 0.8, ym - hh / 2 + 1, 1, hh - 2, addColours (c, onBlack (mixWhite (hue, 0.55f), a)));
            }
            else if (h.rev)
            {
                juce::Path p;
                p.addTriangle (static_cast<float> (x), static_cast<float> (ym), static_cast<float> (x + 6), static_cast<float> (ym - hh / 2),
                               static_cast<float> (x + 6), static_cast<float> (ym + hh / 2));
                g.setColour (c);
                g.fillPath (p);
            }
            else if (h.rat > 1)   // a stutter: its notes spread over the rest of the cell, where they sound
            {
                const double dx = (sg::TL + (h.s + 1) * sw - 1 - x) / h.rat;
                for (int j = 0; j < h.rat; ++j)
                    fill (x + j * dx, ym - hh / 2 + j * 1.5, 1.6, hh - j * 3, j != 0 ? c : onBlack (mixWhite (hue, 0.4f), a));
            }
            else
            {
                fill (x, ym - hh / 2, 4, hh, c);
                fill (x + 1.25, ym - hh / 2 + 1, 1.5, hh - 2, addColours (c, onBlack (mixWhite (hue, 0.55f), a)));
            }
            if (h.semis != 0 && h.roll == 0)
                fill (x + 1.5, h.semis > 0 ? ym - hh / 2 - 3 : ym + hh / 2 + 2, 1, 1, onBlack (grey::t1, a));
        }
    }

    // ---- the axis (index.html:503-517): bar numbers, the beats 2 3 4 smaller, the tail on the right
    const auto tail = axisTail (S);
    const auto f10 = mono (10.0f), f9 = mono (9.0f);
    const float tailX = static_cast<float> (sg::TR) - juce::GlyphArrangement::getStringWidth (f10, tail) - 12.0f;
    g.setColour (juce::Colours::black);
    line (tailX + 4, LAST + 1, sg::TR - tailX, 22);   // the ruler stops where the text starts
    for (int b = 0; b < steps / 4; ++b)
    {
        const float x = static_cast<float> (sg::TL + b * 4 * sw + 4);
        if (x > tailX - 14)
            break;
        if (b % 4 == 0)
        {
            g.setColour (grey8 (0x8a));
            text (g, f10, juce::String (b / 4 + 1), x, static_cast<float> (sg::AXY));
        }
        else if (sw * 4 >= 34)
        {
            g.setColour (grey8 (0x3a));
            text (g, f9, "." + juce::String (b % 4 + 1), x, static_cast<float> (sg::AXY));
        }
    }
    g.setColour (grey::t3);
    text (g, f10, tail, static_cast<float> (sg::TR), static_cast<float> (sg::AXY), true);
    text (g, f10, "bar", 14, static_cast<float> (sg::AXY));
    if (snap.audition != nullptr)
    {
        g.setColour (accent::play);
        text (g, f10, "hearing a child", 14, 28);
    }
}

} // namespace tt::plugin::ui
