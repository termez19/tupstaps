#include "plugin/PluginProcessor.h"

#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "plugin/ui/Editor.h"

namespace tt::plugin
{

Processor::Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    // Called on the engine's thread (and once right here, if a loop is there already).
    engine_.setLoopSink ([this] (LoopData d) { feed_.loop (std::move (d)); });
    engine_.setShotSink ([this] (ShotData s) { feed_.shot (std::move (s)); });
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        startTimer (kPumpMs);
}

Processor::~Processor()
{
    stopTimer();
    // After these two return, no sink runs and none will: the feed and the player may go.
    engine_.setLoopSink (nullptr);
    engine_.setShotSink (nullptr);
}

// The host does not run processBlock during this call. A new rate: the current loop is made again at it, here and
// now, so the first block already has it.
void Processor::prepareToPlay (double sampleRate, int)
{
    feed_.setRate (sampleRate);
    PlayView& view = engine_.playView();
    view.playing.store (false, std::memory_order_relaxed);
    view.phase.store (0.0f, std::memory_order_relaxed);
}

void Processor::releaseResources()
{
    engine_.playView().playing.store (false, std::memory_order_relaxed);
}

bool Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet().isDisabled()
           && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

// The audio thread: atomics and the player only, nothing here allocates, locks or waits.
void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();   // MIDI is taken and ignored

    // Where the host is. getPosition() gives its Optional by value: no allocation, no lock. A playhead without a
    // tempo (Standalone) is no host at all; one with a tempo and no ppq position gives the tempo only.
    // With the sync switch off the host is not heard at all: the plugin's own tempo and its play button.
    PlayView& view = engine_.playView();
    tt::Transport transport;
    double seenBpm = audio::TempoWatch::kNoHost;
    auto* playHead = view.hostSync.load (std::memory_order_relaxed) ? getPlayHead() : nullptr;
    if (playHead != nullptr)
        if (const auto pos = playHead->getPosition())
            if (const auto bpm = pos->getBpm(); bpm.hasValue() && std::isfinite (*bpm) && *bpm > 0.0)
            {
                seenBpm = *bpm;
                transport.bpm = *bpm;
                if (const auto ppq = pos->getPpqPosition(); ppq.hasValue() && std::isfinite (*ppq))
                {
                    transport.hasHost = true;
                    transport.playing = pos->getIsPlaying();
                    transport.ppq = *ppq;
                }
            }
    seenBpm_.store (seenBpm, std::memory_order_relaxed);
    hostPlays_.store (transport.hasHost && transport.playing, std::memory_order_relaxed);

    // The play button: its changes switch the free run. Not its state: a playing host switches the free run off
    // and it must stay off when the host stops.
    const bool wantPlay = view.wantPlay.load (std::memory_order_relaxed);
    if (wantPlay != lastWantPlay_)
    {
        lastWantPlay_ = wantPlay;
        player_.setFreeRun (wantPlay);
    }

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples > 0 && numChannels > 0)
    {
        player_.process (buffer.getWritePointer (0), numChannels > 1 ? buffer.getWritePointer (1) : nullptr,
                         numSamples, transport);
        for (int ch = 2; ch < numChannels; ++ch)
            buffer.clear (ch, 0, numSamples);
    }

    view.playing.store (player_.isPlaying(), std::memory_order_relaxed);
    view.phase.store (player_.phase(), std::memory_order_relaxed);
    view.loopGeneration.store (player_.generation(), std::memory_order_relaxed);
}

void Processor::pump()
{
    player_.collect();

    if (const auto send = tempo_.tick (seenBpm_.load (std::memory_order_relaxed)))
        engine_.post (cmd::SetHostTempo { *send });

    // The host plays and the play button is on: the host has taken the free run away, the button goes off too.
    // A held child keeps wantPlay on without the button: nothing to post then. One post for one snapshot.
    if (hostPlays_.load (std::memory_order_relaxed) && engine_.playView().wantPlay.load (std::memory_order_relaxed))
    {
        const auto snap = engine_.snapshot();
        if (snap->playWanted && snap->generation != stopPostedAt_)
        {
            stopPostedAt_ = snap->generation;
            engine_.post (cmd::Play { false });
        }
    }
}

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new ui::Editor (*this);
}

// The state is the project of the engine: the session and the source in one blob (core/project_blob.h). Saving waits
// for the engine's thread, so every command sent before is in the bytes. The state is never zero bytes: a CLAP host
// treats an empty state as a failed load.
void Processor::getStateInformation (juce::MemoryBlock& destData)
{
    destData.reset();
    const std::vector<uint8_t> bytes = engine_.saveState();
    if (! bytes.empty())
    {
        destData.append (bytes.data(), bytes.size());
        return;
    }
    static constexpr char kTag[4] = { 'T', 'T', 'S', 'T' };   // the project did not fit a blob: a tag that loads as nothing
    destData.append (kTag, sizeof (kTag));
    const juce::uint32 version = juce::ByteOrder::swapIfBigEndian (juce::uint32 { 1 });
    destData.append (&version, sizeof (version));
}

// Bytes that are not a project change nothing: the engine keeps its state and puts a message into its snapshot.
// The project itself is put in place on the engine's thread, this call does not wait for it.
void Processor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0) return;
    engine_.loadState ({ static_cast<const uint8_t*> (data), static_cast<std::size_t> (sizeInBytes) });
}

} // namespace tt::plugin

// The entry point the plugin wrappers (VST3, CLAP, Standalone) call.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new tt::plugin::Processor();
}
