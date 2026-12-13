#include "plugin/ui/DropOverlay.h"

#include <cmath>

#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

namespace
{
// box-shadow: inset 0 0 Bpx colour along one edge: the outside of the box blurred with sigma = B / 2, so the edge
// itself has half of the colour and it is gone 2.5 sigma inside. Four bands; where two meet in a corner they add up
// (the real shadow is a little weaker there).
void paintInsetGlow (juce::Graphics& g, juce::Rectangle<float> box, juce::Colour c, float blur)
{
    const float sigma = blur * 0.5f, depth = 2.5f * sigma;
    static constexpr float stops[][2] = { { 0.0f, 0.5f }, { 0.2f, 0.309f }, { 0.4f, 0.159f }, { 0.6f, 0.067f }, { 0.8f, 0.023f }, { 1.0f, 0.0f } };
    const auto band = [&] (juce::Rectangle<float> r, juce::Point<float> from, juce::Point<float> to)
    {
        juce::ColourGradient grad (c.withMultipliedAlpha (stops[0][1]), from, c.withMultipliedAlpha (0.0f), to, false);
        for (int i = 1; i < 5; ++i)
            grad.addColour (static_cast<double> (stops[i][0]), c.withMultipliedAlpha (stops[i][1]));
        g.setGradientFill (grad);
        g.fillRect (r);
    };
    band (box.withHeight (depth), { 0.0f, box.getY() }, { 0.0f, box.getY() + depth });
    band (box.withTop (box.getBottom() - depth), { 0.0f, box.getBottom() }, { 0.0f, box.getBottom() - depth });
    band (box.withWidth (depth), { box.getX(), 0.0f }, { box.getX() + depth, 0.0f });
    band (box.withLeft (box.getRight() - depth), { box.getRight(), 0.0f }, { box.getRight() - depth, 0.0f });
}
} // namespace

DropOverlay::DropOverlay (UiContext& c) : UiPart (c)
{
    setInterceptsMouseClicks (false, false);
    setVisible (false);
    ctx.animator.addOnFrame (this);
}

DropOverlay::~DropOverlay()
{
    ctx.animator.want (this, false);
    ctx.animator.removeOnFrame (this);
}

juce::String DropOverlay::hintText()
{
    return "drop a sound: wav, aiff, mp3, m4a, a voice memo";   // index.html:227
}

juce::String DropOverlay::emptyDropText()
{
    return juce::String::fromUTF8 ("nothing to read in that drop: try the \"load a file\xE2\x80\xA6\" button in source");   // index.html:1602
}

juce::String DropOverlay::refusedText (const juce::String& fileName)
{
    return "could not decode " + fileName + ": not a sound file. a .wav always works";   // after index.html:1579
}

bool DropOverlay::isAudioFile (const juce::File& f)
{
    if (f.isDirectory())
        return false;
    static const char* const kExt[] = { "wav", "wave", "bwf", "aif", "aiff", "aifc", "mp3", "m4a", "m4r", "m4b", "aac", "caf",
                                        "flac", "ogg", "mp4", "m4v", "mov", "3gp" };
    const juce::String ext = f.getFileExtension().trimCharactersAtStart (".").toLowerCase();
    for (const char* e : kExt)
        if (ext == e)
            return true;
    return false;
}

void DropOverlay::show (bool on)
{
    if (on == isVisible())
        return;
    setVisible (on);
    // The ring breathes only when motion is allowed (index.html:39); without it there is no ring at all, as on the page.
    const bool pulse = on && ! motionReduced();
    shownAtMs_ = ctx.animator.nowMs();
    pulse_ = 0.0f;
    ctx.animator.want (this, pulse);
}

void DropOverlay::dragEnter()
{
    show (true);
}

void DropOverlay::dragExit()
{
    show (false);
}

void DropOverlay::dropped (const juce::StringArray& paths)
{
    show (false);
    if (paths.isEmpty() || paths[0].isEmpty())
    {
        ctx.say (emptyDropText());
        return;
    }
    const juce::File file (paths[0]);
    if (! isAudioFile (file))
    {
        ctx.say (refusedText (file.getFileName()));
        return;
    }
    ctx.post (cmd::LoadFile { file.getFullPathName().toStdString() });
}

void DropOverlay::onFrame (double nowMs)
{
    if (! isVisible())
        return;
    const double t = std::fmod (std::max (0.0, nowMs - shownAtMs_), kPulseMs) / kPulseMs;   // 0..1 of one breath
    const float u = static_cast<float> (t < 0.5 ? t * 2.0 : 2.0 - t * 2.0);
    const float pulse = easeInOut (u);
    if (std::abs (pulse - pulse_) < 0.004f)
        return;
    pulse_ = pulse;
    repaint();
}

void DropOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.82f));

    if (! motionReduced())
    {
        // dpulse: inset 0 0 0 1px #00ffa2, inset 0 0 30px rgba(0,255,162,.25) <-> 70px, .45
        const auto box = getLocalBounds().toFloat();
        paintInsetGlow (g, box, accent::play.withAlpha (0.25f + 0.2f * pulse_), 30.0f + 40.0f * pulse_);
        g.setColour (accent::play);
        g.drawRect (box, 1.0f);
    }

    g.setColour (grey::t1);
    g.setFont (mono (14.0f).withExtraKerningFactor (0.04f));
    g.drawText (hintText(), getLocalBounds(), juce::Justification::centred, false);
}

} // namespace tt::plugin::ui
