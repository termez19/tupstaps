// DropOverlay: what the window shows while a file is dragged over it (#drop, proto/index.html:38-39, 168, 227,
// 1591-1603): the frame goes dark, a line of text in the middle, a green ring that breathes (not with reduced motion).
// A drop of a sound file sends cmd::LoadFile; anything else gets a message. The editor is the drop target of the
// window and passes the drag here. No mouse.
// Bounds (set once by Editor): the whole frame 1280x800, over everything.
#pragma once

#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class DropOverlay final : public UiPart, private Animator::Subscriber
{
public:
    static constexpr double kPulseMs = 1200.0;   // dpulse 1.2s ease-in-out infinite

    explicit DropOverlay (UiContext&);
    ~DropOverlay() override;

    // A drag of files came over the window / left it.
    void dragEnter();
    void dragExit();
    // The files were dropped. Like the page, only the first one is read.
    void dropped (const juce::StringArray& paths);

    bool shown() const noexcept { return isVisible(); }

    // A sound by its extension: what the page's text names (wav, aiff, mp3, m4a, a voice memo) and the other
    // containers the decoder may know. The engine decides by what is inside the file.
    static bool isAudioFile (const juce::File&);
    static juce::String hintText();
    static juce::String emptyDropText();
    static juce::String refusedText (const juce::String& fileName);

    void paint (juce::Graphics&) override;

private:
    void onFrame (double nowMs) override;
    void show (bool on);

    double shownAtMs_ = 0.0;
    float pulse_ = 0.0f;   // 0..1: the place between the two keyframes of dpulse

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DropOverlay)
};

} // namespace tt::plugin::ui
