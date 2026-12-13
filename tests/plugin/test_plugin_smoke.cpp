// The smoke test of the plugin shell: the processor makes silence, the editor opens and closes.
#include <cmath>

#include <catch2/catch_test_macros.hpp>
#include <juce_audio_processors/juce_audio_processors.h>

#include "plugin/ui/Editor.h"
#include "tests/plugin/PluginTestSupport.h"

using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;

TEST_CASE_METHOD (PluginTestFixture, "plugin smoke: processBlock gives silence without NaN", "[plugin][smoke]")
{
    auto proc = makeProcessor (48000.0, 512, 2);
    REQUIRE (proc->getTotalNumInputChannels() == 0);
    REQUIRE (proc->getTotalNumOutputChannels() == 2);
    REQUIRE (proc->getParameters().isEmpty());

    juce::AudioBuffer<float> buffer (2, 512);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i)
            buffer.setSample (ch, i, 0.5f);   // garbage in the buffer must not leak out
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), 10);

    proc->processBlock (buffer, midi);

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i)
        {
            const float v = buffer.getSample (ch, i);
            REQUIRE (! std::isnan (v));
            REQUIRE (v == 0.0f);
        }
}

TEST_CASE_METHOD (PluginTestFixture, "plugin smoke: state has no data but is not empty bytes", "[plugin][smoke]")
{
    auto proc = makeProcessor();
    juce::MemoryBlock blob;
    proc->getStateInformation (blob);
    REQUIRE (blob.getSize() > 0);   // a CLAP host fails a load of zero bytes
    proc->setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
    proc->setStateInformation ("junk", 4);
    proc->setStateInformation (nullptr, 0);
    juce::MemoryBlock again;
    proc->getStateInformation (again);
    REQUIRE (again == blob);
}

TEST_CASE_METHOD (PluginTestFixture, "plugin smoke: the editor is created and destroyed", "[plugin][smoke]")
{
    auto proc = makeProcessor();
    REQUIRE (proc->hasEditor());
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
    REQUIRE (ed != nullptr);
    auto* editor = dynamic_cast<tt::plugin::ui::Editor*> (ed.get());
    REQUIRE (editor != nullptr);
    REQUIRE (editor->getWidth() == tt::plugin::ui::Editor::kDefaultW);
    REQUIRE (editor->getHeight() == tt::plugin::ui::Editor::kDefaultH);
    REQUIRE (editor->scale() > 0.0f);
    proc->editorBeingDeleted (ed.get());
    ed.reset();
}
