// The plugin shell of TupsTaps. It owns the engine (the session on its worker thread) and gives it to the editor; the
// state of the plugin is the project blob of the engine. No audio input, MIDI ignored, no automatable parameters,
// no latency. Must not use JucePlugin_* macros: the same sources are compiled into the plugin, into
// tupstaps_plugin_tests and into tupstaps_ui_tool.
//
// Sound: the engine gives its loop (mono, 48 kHz) to the LoopFeed, which makes it again at the rate of the host
// and hands it to the LoopPlayer; processBlock reads the position of the host and lets the player write the mono
// mix into both channels.
//  - The host plays: the loop plays, locked to the ppq position, whatever the play button says.
//  - The host is stopped or there is none (Standalone): the play button (PlayView::wantPlay) starts and stops the
//    free run of the player from phase 0. A host that starts playing takes the free run away, and the play button
//    goes off with it: when the host stops, the plugin is silent.
//  - The tempo of the host goes to the engine (cmd::SetHostTempo) from a timer of the message thread, after it has
//    rested for a moment; until the new loop is there the player plays the old one faster or slower.
#pragma once

#include <atomic>
#include <cstdint>

#include <juce_audio_processors/juce_audio_processors.h>

#include "core/rt/loop_player.h"
#include "plugin/audio/LoopFeed.h"
#include "plugin/audio/TempoWatch.h"
#include "plugin/engine/Engine.h"

namespace tt::plugin
{

class Processor final : public juce::AudioProcessor,
                        private juce::Timer
{
public:
    static constexpr const char* kName = "TupsTaps";

    Processor();
    ~Processor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return kName; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // The engine: commands in, snapshots out (plugin/engine/EngineApi.h). Lives as long as the processor.
    EngineApi& engine() noexcept { return engine_; }

    // One tick of the 30 ms timer of the message thread: the tempo of the host goes to the engine, the play button
    // goes off under a playing host, the player frees the buffers it is done with. Public for the tests, whose
    // runner has no message loop: they call it instead of the timer. Not on the audio thread.
    void pump();

    static constexpr int kPumpMs = 30;

private:
    void timerCallback() override { pump(); }

    tt::LoopPlayer player_;
    audio::LoopFeed feed_ { player_ };

    // The audio thread writes, pump() reads.
    std::atomic<double> seenBpm_ { audio::TempoWatch::kNotYet };
    std::atomic<bool> hostPlays_ { false };
    bool lastWantPlay_ = false;      // audio thread only

    // pump() only.
    audio::TempoWatch tempo_;
    uint64_t stopPostedAt_ = 0;      // the generation of the snapshot the last cmd::Play { false } was posted for

    // The last member: its thread calls the sinks, which use what is above.
    Engine engine_ { Engine::Mode::Threaded };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};

} // namespace tt::plugin
